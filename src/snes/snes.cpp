//
// snes.cpp
//
// Controls (positional, see TInputButton): SNES B A Y X are the bottom,
// right, left and top face buttons (keyboard Z X A S), L and R the
// shoulder buttons (keyboard Q W), Start and Select as named.
//
#include "snes.h"
#include "snes_pi.h"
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

static const char FromSnes[] = "snes";

#define SNES_PI_DEFAULT_ROM	"game.sfc"	// without a config file
#define MAX_ROM_SIZE		(8 << 20)	// the largest SNES games are 6 MB

// Checked every SAVE_CHECK_FRAMES; written after SAVE_STABLE_CHECKS checks
// without a change (about a second).
#define SAVE_CHECK_FRAMES	30
#define SAVE_STABLE_CHECKS	2

#define MAX_SAMPLES_PER_FRAME	(AUDIO_RATE_MAX / 50 + 1)

CSnes::CSnes (CVideo *pVideo, CAudio *pAudio, CInput *pInput)
:	m_pVideo (pVideo),
	m_pAudio (pAudio),
	m_pInput (pInput),
	m_SavePath {},
	m_nGameRate (60),
	m_nPace (0),
	m_nSampleRemainder (0),
	m_pSamples (nullptr),
	m_nCatchUp (0),
	m_nFrames (0),
	m_pSRAM (nullptr),
	m_nSRAMSize (0),
	m_pShadow (nullptr),
	m_bDirty (FALSE),
	m_nStableChecks (0)
{
}

CSnes::~CSnes (void)
{
	delete [] m_pSamples;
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

// The ROM from SNES_PI_CONFIG ("rom = <file>", relative to SNES_PI_DIR, or
// an absolute SD: path); SNES_PI_DEFAULT_ROM without one
static void GetRomPath (char *pPath, unsigned nSize)
{
	snprintf (pPath, nSize, SNES_PI_DIR "/" SNES_PI_DEFAULT_ROM);

	FILE *pFile = fopen (SNES_PI_CONFIG, "r");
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
			CLogger::Get ()->Write (FromSnes, LogWarning, SNES_PI_CONFIG ": ignored \"%s\"", p);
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
				snprintf (pPath, nSize, SNES_PI_DIR "/%s", pValue);
			}
		}
		else
		{
			CLogger::Get ()->Write (FromSnes, LogWarning, SNES_PI_CONFIG ": unknown setting \"%s\"", pKey);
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

boolean CSnes::Initialize (void)
{
	char RomPath[200];
	GetRomPath (RomPath, sizeof RomPath);
	CLogger::Get ()->Write (FromSnes, LogNotice, "Loading %s", RomPath);

	if (!snes_pi_init (m_pAudio->GetSampleRate ()))
	{
		CLogger::Get ()->Write (FromSnes, LogError, "Not enough memory for the emulator");
		return FALSE;
	}

	unsigned nSize = 0;
	u8 *pRom = ReadFile (RomPath, &nSize);
	if (pRom == nullptr)
	{
		CLogger::Get ()->Write (FromSnes, LogError, nSize > MAX_ROM_SIZE ? "%s: too large for a SNES game"
										  : "Cannot read %s", RomPath);
		return FALSE;
	}
	boolean bLoaded = snes_pi_load (pRom, nSize);
	delete [] pRom;
	if (!bLoaded)
	{
		CLogger::Get ()->Write (FromSnes, LogError, "%s is not a SNES game", RomPath);
		return FALSE;
	}
	m_nGameRate = snes_pi_is_pal () ? 50 : 60;
	CLogger::Get ()->Write (FromSnes, LogNotice, "Running \"%s\" (%s, %u Hz)", snes_pi_get_name (),
				snes_pi_is_pal () ? "PAL" : "NTSC", m_nGameRate);

	int nPitch;
	m_pVideo->SetSource (snes_pi_get_screen (&nPitch), nPitch);

	m_pSamples = new s16[MAX_SAMPLES_PER_FRAME * 2];

	// SD:/snes/save/<ROM file name without its extension>.srm
	const char *pName = strrchr (RomPath, '/');
	pName = pName != nullptr ? pName + 1 : RomPath + 3;
	snprintf (m_SavePath, sizeof m_SavePath, SNES_PI_SAVE_DIR "/%s", pName);
	char *pDot = strrchr (m_SavePath, '.');
	if (pDot != nullptr && pDot > strrchr (m_SavePath, '/'))
	{
		*pDot = '\0';
	}
	strncat (m_SavePath, ".srm", sizeof m_SavePath - strlen (m_SavePath) - 1);

	m_pSRAM = snes_pi_get_sram (&m_nSRAMSize);
	if (m_nSRAMSize > 0)
	{
		LoadSave ();
		m_pShadow = new u8[m_nSRAMSize];
		memcpy (m_pShadow, m_pSRAM, m_nSRAMSize);
	}

	return TRUE;
}

boolean CSnes::LoadSave (void)
{
	FILE *pFile = fopen (m_SavePath, "rb");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromSnes, LogNotice, "No save yet (%s, %u bytes)", m_SavePath, m_nSRAMSize);
		return FALSE;
	}
	size_t nRead = fread (m_pSRAM, 1, m_nSRAMSize, pFile);
	fclose (pFile);
	CLogger::Get ()->Write (FromSnes, LogNotice, "Loaded %s (%u bytes)", m_SavePath, (unsigned) nRead);
	return nRead > 0;
}

boolean CSnes::WriteSave (void)
{
	f_mkdir (SNES_PI_DIR);
	f_mkdir (SNES_PI_SAVE_DIR);

	FILE *pFile = fopen (m_SavePath, "wb");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromSnes, LogWarning, "Cannot write %s", m_SavePath);
		return FALSE;
	}
	boolean bOK = fwrite (m_pShadow, 1, m_nSRAMSize, pFile) == m_nSRAMSize;
	bOK = fclose (pFile) == 0 && bOK;
	CLogger::Get ()->Write (FromSnes, bOK ? LogNotice : LogWarning, bOK ? "Saved %s" : "Cannot write %s", m_SavePath);
	return bOK;
}

void CSnes::RunFrame (void)
{
	unsigned nKeys = m_pInput->GetKeys ();
	unsigned nPad = 0;
	if (nKeys & InputUp)		nPad |= SNES_PI_UP;
	if (nKeys & InputDown)		nPad |= SNES_PI_DOWN;
	if (nKeys & InputLeft)		nPad |= SNES_PI_LEFT;
	if (nKeys & InputRight)		nPad |= SNES_PI_RIGHT;
	if (nKeys & InputSouth)		nPad |= SNES_PI_B;
	if (nKeys & InputEast)		nPad |= SNES_PI_A;
	if (nKeys & InputWest)		nPad |= SNES_PI_Y;
	if (nKeys & InputNorth)		nPad |= SNES_PI_X;
	if (nKeys & InputL)		nPad |= SNES_PI_L;
	if (nKeys & InputR)		nPad |= SNES_PI_R;
	if (nKeys & InputStart)		nPad |= SNES_PI_START;
	if (nKeys & InputSelect)	nPad |= SNES_PI_SELECT;

	unsigned nDisplayRate = m_pVideo->GetRefreshRate ();
	m_nPace += m_nGameRate * (1 + m_nCatchUp);
	m_nCatchUp = 0;
	unsigned nFrames = m_nPace / nDisplayRate;
	m_nPace %= nDisplayRate;

	for (; nFrames > 0; nFrames--)
	{
		snes_pi_run_frame (nPad, nFrames == 1);
		if (nFrames == 1)
		{
			int nPitch;
			m_pVideo->SetSource (snes_pi_get_screen (&nPitch), nPitch);
			m_pVideo->FrameReady ();
		}
		RenderAudio ();
	}
}

void CSnes::CatchUp (unsigned nMissed)
{
	m_nCatchUp = nMissed < MaxCatchUp ? nMissed : MaxCatchUp;
}

void CSnes::RenderAudio (void)
{
	m_nSampleRemainder += m_pAudio->GetSampleRate ();
	unsigned nFrames = m_nSampleRemainder / m_nGameRate;
	m_nSampleRemainder %= m_nGameRate;
	snes_pi_render_audio (m_pSamples, nFrames);
	m_pAudio->PutSamples (m_pSamples, nFrames);
}

void CSnes::Tick (void)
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
