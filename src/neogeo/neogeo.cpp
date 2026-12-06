//
// neogeo.cpp
//
// Controls (positional, see TInputButton): Neo Geo A B C D are the bottom,
// right, left and top face buttons (keyboard Z X A S), Start is Start, Coin
// is Select (keyboard Backspace or Right Shift).
//
#include "neogeo.h"
#include "neo_pi.h"
#include "../video.h"
#include "../audio.h"
#include "../input.h"
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static const char FromNeoGeo[] = "neogeo";

// Checked every SAVE_CHECK_FRAMES; written after SAVE_STABLE_CHECKS checks
// without a change (about a second).
#define SAVE_CHECK_FRAMES	30
#define SAVE_STABLE_CHECKS	2

#define MAX_SAMPLES_PER_FRAME	(AUDIO_RATE_MAX / 60 + 1)

CNeoGeo::CNeoGeo (CVideo *pVideo, CAudio *pAudio, CInput *pInput)
:	m_pVideo (pVideo),
	m_pAudio (pAudio),
	m_pInput (pInput),
	m_nSampleRemainder (0),
	m_pSamples (nullptr),
	m_nCatchUp (0),
	m_nFrames (0),
	m_NVRAM {},
	m_MemCard {}
{
}

CNeoGeo::~CNeoGeo (void)
{
	delete [] m_pSamples;
	delete [] m_NVRAM.pShadow;
	delete [] m_MemCard.pShadow;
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

// The game's zip from NEO_PI_CONFIG ("game = <file>", relative to
// NEO_PI_DIR, or an absolute SD: path); NEO_PI_GAME_ZIP without one
static void GetGameZip (char *pPath, unsigned nSize)
{
	snprintf (pPath, nSize, NEO_PI_DIR "/" NEO_PI_GAME_ZIP);

	FILE *pFile = fopen (NEO_PI_CONFIG, "r");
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
			CLogger::Get ()->Write (FromNeoGeo, LogWarning, NEO_PI_CONFIG ": ignored \"%s\"", p);
			continue;
		}
		*pEqual = '\0';
		char *pKey = Trim (p);
		char *pValue = Trim (pEqual + 1);
		if (strcasecmp (pKey, "game") == 0 && *pValue != '\0')
		{
			if (strncasecmp (pValue, "SD:", 3) == 0)
			{
				snprintf (pPath, nSize, "%s", pValue);
			}
			else
			{
				snprintf (pPath, nSize, NEO_PI_DIR "/%s", pValue);
			}
		}
		else
		{
			CLogger::Get ()->Write (FromNeoGeo, LogWarning, NEO_PI_CONFIG ": unknown setting \"%s\"", pKey);
		}
	}
	fclose (pFile);
}

boolean CNeoGeo::Initialize (void)
{
	char GameZip[200];
	GetGameZip (GameZip, sizeof GameZip);
	CLogger::Get ()->Write (FromNeoGeo, LogNotice, "Loading %s", GameZip);

	char Error[300];
	const char *pName = neo_pi_init (m_pAudio->GetSampleRate (), GameZip, Error, sizeof Error);
	if (pName == nullptr)
	{
		CLogger::Get ()->Write (FromNeoGeo, LogError, "%s", Error);
		return FALSE;
	}
	CLogger::Get ()->Write (FromNeoGeo, LogNotice, "Running \"%s\"", pName);

	int nPitch;
	const u16 *pScreen = neo_pi_get_screen (&nPitch);
	m_pVideo->SetSource (pScreen, nPitch);

	m_pSamples = new s16[MAX_SAMPLES_PER_FRAME * 2];

	m_NVRAM.pData = neo_pi_get_nvram (&m_NVRAM.nSize);
	m_MemCard.pData = neo_pi_get_memcard (&m_MemCard.nSize);
	TSaveArea *Areas[] = {&m_NVRAM, &m_MemCard};
	for (TSaveArea *p : Areas)
	{
		p->pShadow = new u8[p->nSize];
		memcpy (p->pShadow, p->pData, p->nSize);
	}

	return TRUE;
}

void CNeoGeo::RunFrame (void)
{
	unsigned nKeys = m_pInput->GetKeys ();
	unsigned nP1 = 0;
	if (nKeys & InputUp)	nP1 |= NEO_PI_UP;
	if (nKeys & InputDown)	nP1 |= NEO_PI_DOWN;
	if (nKeys & InputLeft)	nP1 |= NEO_PI_LEFT;
	if (nKeys & InputRight)	nP1 |= NEO_PI_RIGHT;
	if (nKeys & InputSouth)	nP1 |= NEO_PI_A;
	if (nKeys & InputEast)	nP1 |= NEO_PI_B;
	if (nKeys & InputWest)	nP1 |= NEO_PI_C;
	if (nKeys & InputNorth)	nP1 |= NEO_PI_D;
	// Opposite directions at once confuse some games
	if ((nP1 & (NEO_PI_UP | NEO_PI_DOWN)) == (NEO_PI_UP | NEO_PI_DOWN))
		nP1 &= ~(NEO_PI_UP | NEO_PI_DOWN);
	if ((nP1 & (NEO_PI_LEFT | NEO_PI_RIGHT)) == (NEO_PI_LEFT | NEO_PI_RIGHT))
		nP1 &= ~(NEO_PI_LEFT | NEO_PI_RIGHT);
	neo_pi_set_input (nP1, nKeys & InputStart ? NEO_PI_START_P1 : 0,
			  nKeys & InputSelect ? NEO_PI_COIN_P1 : 0);

	// The frames the display went without, not drawn: about half the work
	for (; m_nCatchUp > 0; m_nCatchUp--)
	{
		neo_pi_run_frame (0);
		RenderAudio ();
	}

	neo_pi_run_frame (1);
	m_pVideo->FrameReady ();
	RenderAudio ();
}

void CNeoGeo::CatchUp (unsigned nMissed)
{
	m_nCatchUp = nMissed < MaxCatchUp ? nMissed : MaxCatchUp;
}

void CNeoGeo::RenderAudio (void)
{
	// The display runs at 60 Hz
	m_nSampleRemainder += m_pAudio->GetSampleRate ();
	unsigned nFrames = m_nSampleRemainder / 60;
	m_nSampleRemainder %= 60;
	neo_pi_render_audio (m_pSamples, nFrames);
	m_pAudio->PutSamples (m_pSamples, nFrames);
}

void CNeoGeo::Tick (void)
{
	if (++m_nFrames % SAVE_CHECK_FRAMES != 0 || m_NVRAM.pShadow == nullptr)
	{
		return;
	}

	if (CheckSaveArea (&m_NVRAM))
	{
		neo_pi_save_nvram ();
		CLogger::Get ()->Write (FromNeoGeo, LogNotice, "Saved NVRAM");
	}
	if (CheckSaveArea (&m_MemCard))
	{
		neo_pi_save_memcard ();
		CLogger::Get ()->Write (FromNeoGeo, LogNotice, "Saved memory card");
	}
}

// TRUE when the area should be written now
boolean CNeoGeo::CheckSaveArea (TSaveArea *pArea)
{
	if (memcmp (pArea->pShadow, pArea->pData, pArea->nSize) != 0)
	{
		memcpy (pArea->pShadow, pArea->pData, pArea->nSize);
		pArea->bDirty = TRUE;
		pArea->nStableChecks = 0;
		return FALSE;
	}

	if (pArea->bDirty && ++pArea->nStableChecks >= SAVE_STABLE_CHECKS)
	{
		pArea->bDirty = FALSE;
		return TRUE;
	}
	return FALSE;
}

// Time services for GnGeo's SDL shim
unsigned neo_pi_get_ticks_ms (void)
{
	return CTimer::GetClockTicks () / (CLOCKHZ / 1000);
}

void neo_pi_delay_us (unsigned us)
{
	CTimer::SimpleusDelay (us);
}

void neo_pi_log (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	CLogger::Get ()->WriteV (FromNeoGeo, LogNotice, pFormat, Args);
	va_end (Args);
}
