//
// megadrive.cpp
//
// Controls (positional, see TInputButton): A B C are the left, bottom and
// right face buttons (keyboard A Z X), X Y Z the left shoulder, top face
// and right shoulder buttons (keyboard Q S W), Start and Mode are Start
// and Select.
//
#include "megadrive.h"
#include "md_pi.h"
#include "../video.h"
#include "../audio.h"
#include "../input.h"
#include <circle/logger.h>
#include <circle/util.h>
#include <fatfs/ff.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char FromMD[] = "md";

#define MD_PI_DEFAULT_ROM	"game.md"	// without a config file
#define MAX_ROM_SIZE		(8 << 20)	// the largest licensed games are 5 MB

// Checked every SAVE_CHECK_FRAMES; written after SAVE_STABLE_CHECKS checks
// without a change (about a second).
#define SAVE_CHECK_FRAMES	30
#define SAVE_STABLE_CHECKS	2

static CAudio *s_pAudio = nullptr;		// for md_pi_put_samples()

CMegaDrive::CMegaDrive (CVideo *pVideo, CAudio *pAudio, CInput *pInput)
:	m_pVideo (pVideo),
	m_pAudio (pAudio),
	m_pInput (pInput),
	m_SavePath {},
	m_nGameRate (60),
	m_nPace (0),
	m_nCatchUp (0),
	m_nFrames (0),
	m_pSRAM (nullptr),
	m_nSRAMSize (0),
	m_pShadow (nullptr),
	m_bDirty (FALSE),
	m_nStableChecks (0)
{
	s_pAudio = pAudio;
}

CMegaDrive::~CMegaDrive (void)
{
	delete [] m_pShadow;
}

// Strips leading and trailing blanks in place
static char *Trim (char *p)
{
	while (*p == ' ' || *p == '\t')
	{
		p++;
	}
	char *pEnd = p + strlen (p);
	while (pEnd > p && (pEnd[-1] == ' ' || pEnd[-1] == '\t' || pEnd[-1] == '\r' || pEnd[-1] == '\n'))
	{
		*--pEnd = '\0';
	}
	return p;
}

// The settings from MD_PI_CONFIG: the ROM ("rom = <file>", relative to
// MD_PI_DIR, or an absolute SD: path; MD_PI_DEFAULT_ROM without one) and the
// controller ("pad = 3" or "6")
static void ReadConfig (char *pPath, unsigned nSize, boolean *pSixButtons)
{
	*pSixButtons = TRUE;
	snprintf (pPath, nSize, MD_PI_DIR "/" MD_PI_DEFAULT_ROM);

	FILE *pFile = fopen (MD_PI_CONFIG, "r");
	if (pFile == nullptr)
	{
		return;
	}
	char Line[200];
	while (fgets (Line, sizeof Line, pFile) != nullptr)
	{
		char *p = Trim (Line);
		if (*p == '#' || *p == ';' || *p == '\0')
		{
			continue;
		}
		char *pEqual = strchr (p, '=');
		if (pEqual == nullptr)
		{
			CLogger::Get ()->Write (FromMD, LogWarning, MD_PI_CONFIG ": ignored \"%s\"", p);
			continue;
		}
		*pEqual = '\0';
		char *pKey = Trim (p);
		char *pValue = Trim (pEqual + 1);
		if (strcasecmp (pKey, "rom") == 0 && *pValue != '\0')
		{
			if (strncasecmp (pValue, "SD:", 3) == 0)
			{
				snprintf (pPath, nSize, "%s", pValue);
			}
			else
			{
				snprintf (pPath, nSize, MD_PI_DIR "/%s", pValue);
			}
		}
		else if (   strcasecmp (pKey, "pad") == 0
			 && (strcmp (pValue, "3") == 0 || strcmp (pValue, "6") == 0))
		{
			*pSixButtons = *pValue == '6';
		}
		else
		{
			CLogger::Get ()->Write (FromMD, LogWarning, MD_PI_CONFIG ": ignored \"%s = %s\"", pKey, pValue);
		}
	}
	fclose (pFile);
}

// The whole file in a new[] buffer, or nullptr
static u8 *ReadFile (const char *pPath, unsigned *pSize)
{
	FILE *pFile = fopen (pPath, "rb");
	if (pFile == nullptr)
	{
		return nullptr;
	}
	fseek (pFile, 0, SEEK_END);
	long nSize = ftell (pFile);
	fseek (pFile, 0, SEEK_SET);
	u8 *pData = nullptr;
	if (nSize > 0 && nSize <= MAX_ROM_SIZE)
	{
		pData = new u8[nSize];
		if (fread (pData, 1, nSize, pFile) != (size_t) nSize)
		{
			delete [] pData;
			pData = nullptr;
		}
	}
	fclose (pFile);
	*pSize = (unsigned) nSize;
	return pData;
}

boolean CMegaDrive::Initialize (void)
{
	char RomPath[200];
	boolean bSixButtons;
	ReadConfig (RomPath, sizeof RomPath, &bSixButtons);
	CLogger::Get ()->Write (FromMD, LogNotice, "Loading %s", RomPath);

	if (!md_pi_init (m_pAudio->GetSampleRate ()))
	{
		CLogger::Get ()->Write (FromMD, LogError, "Not enough memory for the emulator");
		return FALSE;
	}

	unsigned nSize = 0;
	u8 *pRom = ReadFile (RomPath, &nSize);
	if (pRom == nullptr)
	{
		CLogger::Get ()->Write (FromMD, LogError, nSize > MAX_ROM_SIZE ? "%s: too large for a Mega Drive game"
										: "Cannot read %s", RomPath);
		return FALSE;
	}
	const char *pError = md_pi_load (pRom, nSize, bSixButtons);
	delete [] pRom;
	if (pError != nullptr)
	{
		CLogger::Get ()->Write (FromMD, LogError, "%s is %s", RomPath, pError);
		return FALSE;
	}
	m_nGameRate = md_pi_is_pal () ? 50 : 60;
	CLogger::Get ()->Write (FromMD, LogNotice, "Running \"%s\" (%s, %u Hz), %s-button pad", md_pi_get_name (),
				md_pi_is_pal () ? "PAL" : "NTSC", m_nGameRate, bSixButtons ? "6" : "3");

	int nPitch;
	const uint16_t *pScreen = md_pi_get_screen (&nPitch);
	m_pVideo->SetSource (pScreen, nPitch);

	// SD:/md/save/<ROM file name without its extension>.srm
	const char *pName = strrchr (RomPath, '/');
	pName = pName != nullptr ? pName + 1 : RomPath + 3;
	snprintf (m_SavePath, sizeof m_SavePath, MD_PI_SAVE_DIR "/%s", pName);
	char *pDot = strrchr (m_SavePath, '.');
	if (pDot != nullptr && pDot > strrchr (m_SavePath, '/'))
	{
		*pDot = '\0';
	}
	strncat (m_SavePath, ".srm", sizeof m_SavePath - strlen (m_SavePath) - 1);

	m_pSRAM = md_pi_get_sram (&m_nSRAMSize);
	if (m_nSRAMSize > 0)
	{
		LoadSave ();
		m_pShadow = new u8[m_nSRAMSize];
		memcpy (m_pShadow, m_pSRAM, m_nSRAMSize);
	}

	return TRUE;
}

boolean CMegaDrive::LoadSave (void)
{
	FILE *pFile = fopen (m_SavePath, "rb");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromMD, LogNotice, "No save yet (%s, %u bytes)", m_SavePath, m_nSRAMSize);
		return FALSE;
	}
	size_t nRead = fread (m_pSRAM, 1, m_nSRAMSize, pFile);
	fclose (pFile);
	CLogger::Get ()->Write (FromMD, LogNotice, "Loaded %s (%u bytes)", m_SavePath, (unsigned) nRead);
	return nRead > 0;
}

boolean CMegaDrive::WriteSave (void)
{
	f_mkdir (MD_PI_DIR);
	f_mkdir (MD_PI_SAVE_DIR);

	FILE *pFile = fopen (m_SavePath, "wb");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromMD, LogWarning, "Cannot write %s", m_SavePath);
		return FALSE;
	}
	boolean bOK = fwrite (m_pShadow, 1, m_nSRAMSize, pFile) == m_nSRAMSize;
	bOK = fclose (pFile) == 0 && bOK;
	CLogger::Get ()->Write (FromMD, bOK ? LogNotice : LogWarning, bOK ? "Saved %s" : "Cannot write %s", m_SavePath);
	return bOK;
}

void CMegaDrive::RunFrame (void)
{
	static const struct {unsigned nKey, nPad;} Map[] =
	{
		{InputUp, MD_PI_UP}, {InputDown, MD_PI_DOWN}, {InputLeft, MD_PI_LEFT}, {InputRight, MD_PI_RIGHT},
		{InputWest, MD_PI_A}, {InputSouth, MD_PI_B}, {InputEast, MD_PI_C},
		{InputL, MD_PI_X}, {InputNorth, MD_PI_Y}, {InputR, MD_PI_Z},
		{InputStart, MD_PI_START}, {InputSelect, MD_PI_MODE},
	};
	unsigned nKeys = m_pInput->GetKeys ();
	unsigned nPad = 0;
	for (const auto &rEntry : Map)
	{
		if (nKeys & rEntry.nKey)
		{
			nPad |= rEntry.nPad;
		}
	}

	unsigned nDisplayRate = m_pVideo->GetRefreshRate ();
	m_nPace += m_nGameRate * (1 + m_nCatchUp);
	m_nCatchUp = 0;
	unsigned nFrames = m_nPace / nDisplayRate;
	m_nPace %= nDisplayRate;

	for (; nFrames > 0; nFrames--)
	{
		md_pi_run_frame (nPad, nFrames == 1);
		if (nFrames == 1)
		{
			m_pVideo->FrameReady ();
		}
	}
}

void CMegaDrive::CatchUp (unsigned nMissed)
{
	m_nCatchUp = nMissed < MaxCatchUp ? nMissed : MaxCatchUp;
}

// Called by the core at the end of each frame
void md_pi_put_samples (const int16_t *pSamples, int nFrames)
{
	s_pAudio->PutSamples (pSamples, nFrames);
}

void md_pi_log (const char *pText)
{
	CLogger::Get ()->Write (FromMD, LogDebug, "%s", pText);
}

void CMegaDrive::Tick (void)
{
	if (++m_nFrames % SAVE_CHECK_FRAMES != 0 || m_pShadow == nullptr)
	{
		return;
	}

	if (memcmp (m_pShadow, m_pSRAM, m_nSRAMSize) != 0)
	{
		memcpy (m_pShadow, m_pSRAM, m_nSRAMSize);
		m_bDirty = TRUE;
		m_nStableChecks = 0;
	}
	else if (m_bDirty && ++m_nStableChecks >= SAVE_STABLE_CHECKS)
	{
		m_bDirty = FALSE;
		WriteSave ();
	}
}
