//
// kernel.cpp
//
#include "kernel.h"
#include <circle/startup.h>
#include <circle/util.h>
#include <stdio.h>

static const char FromKernel[] = "kernel";

CKernel::CKernel (void)
:
#if CONFIG_PROFILE
	m_SerialLog (&m_Serial),
#endif
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),	// TRUE: plug and play
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_bFileSystemMounted (FALSE),
	m_nStage (StageStart),
	m_Audio (&m_Interrupt),
	m_KeyMapMenu (&m_Video, &m_Input),
	m_Emulator (&m_Video, &m_Audio, &m_Input)
#if CONFIG_PROFILE
	, m_Profiler (&m_Interrupt)
#endif
{
}

CKernel::~CKernel (void)
{
}

// "186.2ns" with the unit "ns" gives 1862; 0 if it is anything else
static unsigned ParseTenths (const char *pString, const char *pUnit)
{
	unsigned nValue = 0;
	unsigned nDigits = 0;
	for (; '0' <= *pString && *pString <= '9' && nDigits < 4; pString++, nDigits++)
	{
		nValue = nValue * 10 + (*pString - '0');
	}
	nValue *= 10;
	if (nDigits != 0 && pString[0] == '.' && '0' <= pString[1] && pString[1] <= '9')
	{
		nValue += pString[1] - '0';
		pString += 2;
	}
	return nDigits != 0 && strcmp (pString, pUnit) == 0 ? nValue : 0;
}

boolean CKernel::Initialize (void)
{
	// Three blinks of the ACT LED: the kernel was loaded and is running.
	m_ActLED.Blink (3);

	m_nStage = StageInterrupt;
	if (!m_Interrupt.Initialize ())
	{
		return FALSE;
	}

	// Profiling builds log to the serial port (115200 8N1 on GPIO 14/15)
	// unless cmdline.txt names another device: the screen belongs to the
	// game. The others only keep the log in memory, for SaveLog().
	CDevice *pLogTarget = nullptr;
#if CONFIG_PROFILE
	m_nStage = StageSerial;
	if (!m_Serial.Initialize (115200))
	{
		return FALSE;
	}
	pLogTarget = m_DeviceNameService.GetDevice (m_Options.GetLogDevice (), FALSE);
	if (pLogTarget == nullptr || pLogTarget == &m_Serial)
	{
		pLogTarget = &m_SerialLog;	// does not hold up frames, see seriallog.h
	}
#endif
	m_nStage = StageLogger;
	if (!m_Logger.Initialize (pLogTarget))
	{
		return FALSE;
	}
#if CONFIG_PROFILE
	m_Logger.RegisterPanicHandler (CSerialLog::PanicHandler);
#endif

	m_nStage = StageTimer;
	if (!m_Timer.Initialize ())
	{
		return FALSE;
	}

#if CONFIG_NEOGEO
	m_Logger.Write (FromKernel, LogNotice, "Raspberry Pi Game Card Builder (Neo Geo, GnGeo), built " __DATE__ " " __TIME__);
#elif CONFIG_SNES
	m_Logger.Write (FromKernel, LogNotice, "Raspberry Pi Game Card Builder (SNES, Snes9x 2002), built " __DATE__ " " __TIME__);
#elif CONFIG_MD
	m_Logger.Write (FromKernel, LogNotice, "Raspberry Pi Game Card Builder (Mega Drive, PicoDrive), built " __DATE__ " " __TIME__);
#else
	m_Logger.Write (FromKernel, LogNotice, "Raspberry Pi Game Card Builder (Game Boy, gambatte-speedrun), built " __DATE__ " " __TIME__);
#endif

	m_nStage = StageVideo;
	// cmdline.txt: border=<percent> (composite only, default 6)
	// integer=1: one TV line per row of the picture instead (composite only),
	// picwidth=<percent> of the right width then (default 100), or
	// picwidth=<N>x for pixels exactly N (1 to 9) of the signal's 720 wide.
	// picwidth=<T>ns for pixels that last T ns of the TV line, with up to one
	// decimal (186.2ns), with a low-pass filter over them, or with sharp=1 only averaged
	// where they meet.
	// Not "width": Circle takes that and other names itself (koptions.cpp)
	const char *pWidth = m_Options.GetAppOptionString ("picwidth", "");
	unsigned nPixelWidth = 0;
	if ('1' <= pWidth[0] && pWidth[0] <= '9' && strcmp (pWidth + 1, "x") == 0)
	{
		nPixelWidth = pWidth[0] - '0';
	}
	if (!m_Video.Initialize (m_Options.GetAppOptionDecimal ("border", 6),
				 m_Options.GetAppOptionDecimal ("integer", 0) == 1,
				 m_Options.GetAppOptionDecimal ("picwidth", 100), nPixelWidth,
				 ParseTenths (pWidth, "ns"),
				 m_Options.GetAppOptionDecimal ("sharp", 0) == 1))
	{
		return FALSE;
	}

	// Audio and storage failures are not fatal: the game still runs.
	if (!m_Audio.Initialize (m_Video.IsHDMI ()))
	{
		m_Logger.Write (FromKernel, LogWarning, "Continuing without sound");
	}

	if (m_EMMC.Initialize () && f_mount (&m_FileSystem, "SD:", 1) == FR_OK)
	{
		m_bFileSystemMounted = TRUE;
	}
	else
	{
		m_Logger.Write (FromKernel, LogWarning, "Cannot mount SD card, saves are disabled");
	}

	if (!m_USBHCI.Initialize ())
	{
		m_Logger.Write (FromKernel, LogWarning, "USB initialisation failed, no input");
	}

	m_nStage = StageEmulator;
	if (!m_Emulator.Initialize ())
	{
		SaveLog ();		// the reason, for those without a serial cable
		return FALSE;
	}

#if CONFIG_GB
	if (m_bFileSystemMounted)
	{
		m_SRAM.Initialize (&m_Emulator);
	}
#endif

	m_nStage = StageRunning;
	return TRUE;
}

void CKernel::BlinkFailedStage (void)
{
	// No serial cable needed: N blinks, pause, repeat, where N is the stage
	// that failed (see TStage in kernel.h).
	while (TRUE)
	{
		m_ActLED.Blink (m_nStage, 300, 300);
		CTimer::SimpleMsDelay (2000);
	}
}

void CKernel::SaveLog (void)
{
	// Each write to the card takes long enough to miss a display refresh
	if (!m_bFileSystemMounted)
	{
		return;
	}

	static char Buffer[LOGGER_BUFSIZE];
	int nLength = m_Logger.Read (Buffer, sizeof Buffer, TRUE);
	if (nLength <= 0 && m_bLogCreated)
	{
		return;
	}

	FIL File;
	BYTE uchMode = m_bLogCreated ? FA_WRITE | FA_OPEN_APPEND : FA_WRITE | FA_CREATE_ALWAYS;
	if (f_open (&File, "SD:/log.txt", uchMode) != FR_OK)
	{
		return;
	}
	m_bLogCreated = TRUE;

	UINT nWritten;
	if (nLength > 0)
	{
		f_write (&File, Buffer, nLength, &nWritten);
	}
	f_close (&File);
}

#if CONFIG_PROFILE
// Where the main loop spends its time, in system timer ticks (microseconds).
struct TLoopTimes
{
	unsigned nFrames;
	unsigned nMissed;	// display refreshes without a new frame
	u64 nUSB, nEmulator, nAudio, nVideo, nCopy, nSRAM;

	void Format (char *pBuffer, size_t nSize, const char *pPrefix, unsigned nWallTicks) const
	{
		unsigned nCentiFPS = (unsigned) ((u64) nFrames * 100 * CLOCKHZ / nWallTicks);
		unsigned n = nFrames ? nFrames : 1;
		// Per-frame averages in microseconds; "video" includes the vsync wait,
		// "copy" is the part of it before that.
		snprintf (pBuffer, nSize,
			  "%s%u.%02u fps, missed vsyncs %u, per frame (us): emulator %u, video %u, audio %u, sram %u, usb %u, copy %u\n",
			  pPrefix, nCentiFPS / 100, nCentiFPS % 100, nMissed,
			  (unsigned) (nEmulator / n), (unsigned) (nVideo / n), (unsigned) (nAudio / n),
			  (unsigned) (nSRAM / n), (unsigned) (nUSB / n), (unsigned) (nCopy / n));
	}
};

// Sample from 30 s after boot for 60 s: only gameplay matters, so be in the
// game (past title screen and menus) by then.
#define PROFILE_START_SECS	30
#define PROFILE_SECS		60
#define PROFILE_RATE_HZ		10000
#define PROFILE_FILE		"SD:/profile.txt"
#endif

void CKernel::Run (void)
{
#if CONFIG_PROFILE
	TLoopTimes Report = {}, Profile = {};
	unsigned nBoot = m_Timer.GetClockTicks ();
	unsigned nLastReport = nBoot;
	boolean bPadLogPending = FALSE;		// raw gamepad lines not yet in log.txt
	unsigned nLastPadSave = nBoot;
	enum {ProfileWaiting, ProfileRunning, ProfileDone} ProfileState = ProfileWaiting;
	unsigned nProfileStart = 0;
#endif

	SaveLog ();		// start-up log, in every build
#if CONFIG_PROFILE
	m_SerialLog.Defer ();	// from now on a log line must not cost a frame
#endif

	while (TRUE)
	{
#if CONFIG_PROFILE
		m_SerialLog.Poll ();
#endif

		// The times are for the reports of profiling builds
		[[maybe_unused]] unsigned t0 = m_Timer.GetClockTicks ();
		if (m_USBHCI.UpdatePlugAndPlay ())
		{
			m_Input.UpdateDevices ();
			SaveLog ();	// USB devices found or rejected: rare, cheap enough
		}

		// Button setup for a gamepad without a keymap file: the game
		// waits meanwhile
		if (!m_KeyMapMenu.IsActive () && m_Input.NeedsKeyMap ())
		{
			m_KeyMapMenu.Start ();
		}
		if (m_KeyMapMenu.IsActive ())
		{
			m_KeyMapMenu.Step ();
			m_Video.Present ();
			if (!m_KeyMapMenu.IsActive ())
			{
				SaveLog ();
			}
#if CONFIG_PROFILE
			nLastReport = m_Timer.GetClockTicks ();
			Report = {};
#endif
			continue;
		}

#if CONFIG_SCALETEST
		int nStep = m_Input.PollScalingStep ();
		if (nStep != 0)
		{
			m_Video.ChangeScaling (nStep);
		}
#endif

		[[maybe_unused]] unsigned t1 = m_Timer.GetClockTicks ();
		m_Emulator.RunFrame ();
		[[maybe_unused]] unsigned t2 = m_Timer.GetClockTicks ();
		m_Audio.Flush ();
		[[maybe_unused]] unsigned t3 = m_Timer.GetClockTicks ();
		[[maybe_unused]] unsigned nMissed = m_Video.Present ();	// waits for vertical sync
		[[maybe_unused]] unsigned t4 = m_Timer.GetClockTicks ();
#if !CONFIG_GB
		m_Emulator.CatchUp (nMissed);	// in the next RunFrame()
		m_Emulator.Tick ();
#else
		m_SRAM.Tick ();
#endif

#if CONFIG_PROFILE
		unsigned t5 = m_Timer.GetClockTicks ();

		// Gamepad diagnostics, the first presses only (see CInput): on the
		// serial port, and in log.txt, written at most once a second
		if (m_Input.LogRawChanges ())
		{
			bPadLogPending = TRUE;
		}
		if (bPadLogPending && t5 - nLastPadSave >= CLOCKHZ)
		{
			SaveLog ();
			bPadLogPending = FALSE;
			nLastPadSave = t5;
		}

		TLoopTimes *Totals[] = {&Report, &Profile};
		for (TLoopTimes *p : Totals)
		{
			p->nFrames++;
			p->nMissed += nMissed;
			p->nUSB += t1 - t0;
			p->nEmulator += t2 - t1;
			p->nAudio += t3 - t2;
			p->nVideo += t4 - t3;
			p->nCopy += m_Video.GetCopyTicks ();
			p->nSRAM += t5 - t4;
		}

		// Report the emulation speed every 5 seconds (serial log and
		// log.txt).
		if (t5 - nLastReport >= 5 * CLOCKHZ)
		{
			char Line[200];
			Report.Format (Line, sizeof Line, "", t5 - nLastReport);
			Line[strlen (Line) - 1] = '\0';
			m_Logger.Write (FromKernel, LogNotice, "%s", Line);
			Report = {};
			nLastReport = t5;
			SaveLog ();
		}

		if (ProfileState == ProfileWaiting && t5 - nBoot >= PROFILE_START_SECS * CLOCKHZ)
		{
			if (m_bFileSystemMounted && m_Profiler.Start (PROFILE_RATE_HZ))
			{
				ProfileState = ProfileRunning;
				nProfileStart = t5;
				Profile = {};
			}
			else
			{
				m_Logger.Write (FromKernel, LogWarning, "Profiling needs the SD card");
				ProfileState = ProfileDone;
			}
		}
		else if (ProfileState == ProfileRunning && t5 - nProfileStart >= PROFILE_SECS * CLOCKHZ)
		{
			m_Profiler.Stop ();
			ProfileState = ProfileDone;

			char Header[300];
			Profile.Format (Header, sizeof Header, "# loop ", t5 - nProfileStart);
			if (m_Profiler.Write (PROFILE_FILE, Header))
			{
				m_ActLED.Blink (10, 100, 100);	// done: safe to switch off
			}
			SaveLog ();
		}
#endif
	}
}
