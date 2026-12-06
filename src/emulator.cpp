//
// emulator.cpp - Game Boy (gambatte-speedrun's libgambatte) wrapper
//
#include "emulator.h"
#include "video.h"
#include "audio.h"
#include "input.h"
#include "gb/bootroms.h"
#include <circle/logger.h>
#include <circle/util.h>
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <assert.h>

static const char FromEmulator[] = "gb";

#define MAX_ROM_SIZE		(8 * 1024 * 1024)
#define CGB_FLAG_OFFSET		0x143

// Game Boy clock / 2: gambatte's sound output rate
#define CORE_SAMPLE_RATE	2097152
#define FRAME_SAMPLES		35112		// one video frame
#define SOUND_SLACK		2064		// runFor() may overshoot this much

// gambatte::InputGetter button bits
enum
{
	GBKeyA = 0x01, GBKeyB = 0x02, GBKeySelect = 0x04, GBKeyStart = 0x08,
	GBKeyRight = 0x10, GBKeyLeft = 0x20, GBKeyUp = 0x40, GBKeyDown = 0x80
};

CEmulator *CEmulator::s_pThis = nullptr;

CEmulator::CEmulator (CVideo *pVideo, CAudio *pAudio, CInput *pInput)
:	m_pVideo (pVideo),
	m_pAudio (pAudio),
	m_pInput (pInput),
	m_pROM (nullptr),
	m_nROMSize (0),
	m_nROMCRC (0),
	m_pSoundBuffer (nullptr),
	m_nOutRate (0),
	m_nPhase (0),
	m_nSumLeft (0),
	m_nSumRight (0),
	m_nSumCount (0),
	m_nBootKeys (0),
	m_bBooting (FALSE)
{
	m_Title[0] = '\0';
	s_pThis = this;
}

CEmulator::~CEmulator (void)
{
	free (m_pROM);
	delete [] m_pSoundBuffer;
	s_pThis = nullptr;
}

boolean CEmulator::Initialize (void)
{
	char Error[200];
	if (!m_Config.Load (Error, sizeof Error) || !LoadROM (Error, sizeof Error))
	{
		CLogger::Get ()->Write (FromEmulator, LogError, "%s", Error);
		return FALSE;
	}

	u8 uchCGBFlag = m_pROM[CGB_FLAG_OFFSET];
	boolean bCGBOnly    = uchCGBFlag == 0xC0;
	boolean bCGBCapable = (uchCGBFlag & 0x80) != 0;

	CGBConfig::TSystem System = m_Config.GetSystem ();
	if (System == CGBConfig::SystemAuto)
	{
		System = bCGBCapable ? CGBConfig::SystemCGB : CGBConfig::SystemDMG;
	}
	if (bCGBOnly && (System == CGBConfig::SystemDMG || System == CGBConfig::SystemSGB))
	{
		CLogger::Get ()->Write (FromEmulator, LogError,
					"This game needs a Game Boy Color: set system = cgb, gba or auto in "
					GB_CONFIG_FILE);
		return FALSE;
	}

	unsigned nFlags = 0;
	const u8 *pBoot;
	unsigned nBootSize;
	switch (System)
	{
	case CGBConfig::SystemCGB:
		nFlags = gambatte::GB::CGB_MODE;
		pBoot = g_CGBBootData;
		nBootSize = g_CGBBootSize;
		break;

	case CGBConfig::SystemGBA:
		nFlags = gambatte::GB::CGB_MODE | gambatte::GB::GBA_FLAG;
		pBoot = g_AGBBootData;
		nBootSize = g_AGBBootSize;
		break;

	case CGBConfig::SystemSGB:
		nFlags = gambatte::GB::SGB_MODE;
		pBoot = g_SGBBootData;
		nBootSize = g_SGBBootSize;
		break;

	default:
		pBoot = g_DMGBootData;
		nBootSize = g_DMGBootSize;
		break;
	}

	// The boot ROM first: loading the game resets into it
	m_GB.loadBios ((const char *) pBoot, nBootSize);
	gambatte::LoadRes Result = m_GB.load ((const char *) m_pROM, m_nROMSize, nFlags);
	if (Result != gambatte::LOADRES_OK)
	{
		CLogger::Get ()->Write (FromEmulator, LogError, "Cannot run %s: %s",
					m_Config.GetROMPath (), gambatte::to_string (Result).c_str ());
		return FALSE;
	}
	free (m_pROM);			// gambatte keeps its own copy
	m_pROM = nullptr;

	m_GB.setInputGetter (InputGetter, this);

	m_nOutRate = m_pAudio->GetSampleRate ();
	m_pSoundBuffer = new u32[FRAME_SAMPLES + SOUND_SLACK];

	// A DMG game on a CGB: optionally hold a button combo during the boot
	// animation to pick a colourisation palette, as on real hardware.
	boolean bColourised = (System == CGBConfig::SystemCGB || System == CGBConfig::SystemGBA)
			      && !bCGBCapable;
	if (bColourised)
	{
		m_nBootKeys = ParsePaletteCombo (m_Config.GetPalette ());
	}
	m_bBooting = TRUE;
	m_GB.setExecCallback (ExecCallback);

	CLogger::Get ()->Write (FromEmulator, LogNotice, "\"%s\": %u KiB, CGB flag 0x%02X, running as %s%s",
				m_Title, m_nROMSize / 1024, uchCGBFlag,
				CGBConfig::GetSystemName (System), bColourised ? " (DMG game, colourised)" : "");
	if (m_nBootKeys != 0)
	{
		CLogger::Get ()->Write (FromEmulator, LogNotice, "Boot palette combo: %s", m_Config.GetPalette ());
	}

	return TRUE;
}

boolean CEmulator::LoadROM (char *pError, unsigned nErrorSize)
{
	const char *pPath = m_Config.GetROMPath ();
	FILE *pFile = fopen (pPath, "rb");
	if (pFile == nullptr)
	{
		snprintf (pError, nErrorSize, "Cannot open %s (rom in " GB_CONFIG_FILE ")", pPath);
		return FALSE;
	}
	setvbuf (pFile, nullptr, _IONBF, 0);	// one read straight into the buffer

	fseek (pFile, 0, SEEK_END);
	long nSize = ftell (pFile);
	fseek (pFile, 0, SEEK_SET);
	if (nSize < 0x150 || nSize > MAX_ROM_SIZE)
	{
		snprintf (pError, nErrorSize, "%s is not a Game Boy ROM (%ld bytes)", pPath, nSize);
		fclose (pFile);
		return FALSE;
	}

	m_pROM = (u8 *) malloc (nSize);
	if (m_pROM == nullptr || fread (m_pROM, 1, nSize, pFile) != (size_t) nSize)
	{
		snprintf (pError, nErrorSize, "Cannot read %s", pPath);
		fclose (pFile);
		return FALSE;
	}
	fclose (pFile);
	m_nROMSize = nSize;
	m_nROMCRC = crc32 (0, m_pROM, m_nROMSize);

	// Title: header 0x134, up to 16 characters (11 on newer games, but
	// the rest is then a code and flags; stop at the first non-text byte)
	unsigned i;
	for (i = 0; i < 16; i++)
	{
		u8 c = m_pROM[0x134 + i];
		if (c < 0x20 || c >= 0x7F)
		{
			break;
		}
		m_Title[i] = c;
	}
	m_Title[i] = '\0';
	while (i > 0 && m_Title[i - 1] == ' ')
	{
		m_Title[--i] = '\0';
	}

	return TRUE;
}

void CEmulator::RunFrame (void)
{
	gambatte::uint_least32_t *pPixels = (gambatte::uint_least32_t *) m_pVideo->GetPixelBuffer ();

	// Up to one frame of sound: less when the frame ends sooner
	unsigned nTotal = 0;
	boolean bFrame = FALSE;
	while (nTotal < FRAME_SAMPLES && !bFrame)
	{
		std::size_t nSamples = FRAME_SAMPLES - nTotal;
		std::ptrdiff_t nFrameAt = m_GB.runFor (pPixels, SCREEN_WIDTH,
						       (gambatte::uint_least32_t *) m_pSoundBuffer, nSamples);
		Resample (m_pSoundBuffer, nSamples);
		nTotal += nSamples;
		bFrame = nFrameAt >= 0;
	}

	if (bFrame)
	{
		// gambatte writes 0x00RRGGBB; the framebuffer wants opaque alpha
		uint32_t *p = m_pVideo->GetPixelBuffer ();
		for (unsigned i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
		{
			p[i] |= 0xFF000000u;
		}
		m_pVideo->FrameReady ();
	}
}

// 2 MiHz to the output rate: the average of the input samples that fall
// into each output sample (a box filter, cheap enough for the ARM11)
void CEmulator::Resample (const u32 *pSamples, unsigned nSamples)
{
	unsigned nPhase = m_nPhase;
	int nSumLeft = m_nSumLeft, nSumRight = m_nSumRight;
	unsigned nCount = m_nSumCount;

	for (unsigned i = 0; i < nSamples; i++)
	{
		u32 nSample = pSamples[i];
		nSumLeft += (s16) (nSample >> 16);
		nSumRight += (s16) nSample;
		nCount++;

		nPhase += m_nOutRate;
		if (nPhase >= CORE_SAMPLE_RATE)
		{
			nPhase -= CORE_SAMPLE_RATE;
			m_pAudio->PutSample ((s16) (nSumLeft / (int) nCount), (s16) (nSumRight / (int) nCount));
			nSumLeft = nSumRight = 0;
			nCount = 0;
		}
	}

	m_nPhase = nPhase;
	m_nSumLeft = nSumLeft;
	m_nSumRight = nSumRight;
	m_nSumCount = nCount;
}

unsigned CEmulator::InputGetter (void *pParam)
{
	CEmulator *pThis = (CEmulator *) pParam;

	// B/A are the left/right face buttons of a pad: the bottom or left one
	// is B, the right or top one is A.
	unsigned nInput = pThis->m_pInput->GetKeys ();
	unsigned nKeys = 0;
	if (nInput & InputRight)		nKeys |= GBKeyRight;
	if (nInput & InputLeft)			nKeys |= GBKeyLeft;
	if (nInput & InputUp)			nKeys |= GBKeyUp;
	if (nInput & InputDown)			nKeys |= GBKeyDown;
	if (nInput & (InputEast | InputNorth))	nKeys |= GBKeyA;
	if (nInput & (InputSouth | InputWest))	nKeys |= GBKeyB;
	if (nInput & InputSelect)		nKeys |= GBKeySelect;
	if (nInput & InputStart)		nKeys |= GBKeyStart;
	if (pThis->m_bBooting)
	{
		nKeys |= pThis->m_nBootKeys;
	}

	return nKeys;
}

void CEmulator::ExecCallback (int32_t nAddress, int64_t nCycleOffset)
{
	// The boot ROM hands over to the cartridge at 0x0100.
	if (nAddress == 0x0100 && s_pThis != nullptr)
	{
		s_pThis->m_bBooting = FALSE;
		s_pThis->m_GB.setExecCallback (nullptr);
	}
}

unsigned CEmulator::ParsePaletteCombo (const char *pCombo)
{
	if (strcasecmp (pCombo, "auto") == 0 || strcasecmp (pCombo, "none") == 0 || *pCombo == '\0')
	{
		return 0;
	}

	static const struct
	{
		const char *pName;
		unsigned    nKey;
	}
	Names[] =
	{
		{"right", GBKeyRight},
		{"left",  GBKeyLeft},
		{"up",    GBKeyUp},
		{"down",  GBKeyDown},
		{"a",     GBKeyA},
		{"b",     GBKeyB},
	};

	unsigned nKeys = 0;
	const char *p = pCombo;
	while (*p != '\0')
	{
		const char *pEnd = p;
		while (*pEnd != '\0' && *pEnd != '+')
		{
			pEnd++;
		}

		size_t nLength = pEnd - p;
		boolean bFound = FALSE;
		for (const auto &Name : Names)
		{
			if (strlen (Name.pName) == nLength && strncasecmp (Name.pName, p, nLength) == 0)
			{
				nKeys |= Name.nKey;
				bFound = TRUE;
			}
		}
		if (!bFound)
		{
			CLogger::Get ()->Write (FromEmulator, LogWarning,
						"Ignoring unknown palette combo key in \"%s\"", pCombo);
		}

		p = *pEnd == '+' ? pEnd + 1 : pEnd;
	}

	return nKeys;
}
