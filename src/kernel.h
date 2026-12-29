//
// kernel.h - Circle kernel: owns the hardware drivers and runs the main loop
//
#ifndef _kernel_h
#define _kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/nulldevice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/usb/usbhcidevice.h>
#include <SDCard/emmc.h>
#include <fatfs/ff.h>

#include "video.h"
#include "audio.h"
#include "input.h"
#include "keymapmenu.h"
#if CONFIG_NEOGEO
#include "neogeo/neogeo.h"
#elif CONFIG_SNES
#include "snes/snes.h"
#elif CONFIG_MD
#include "md/megadrive.h"
#else
#include "emulator.h"
#include "sram.h"
#endif
#if CONFIG_PROFILE
#include <circle/serial.h>
#include "seriallog.h"
#include "profiler.h"
#endif

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);
	void Run (void);

	// After a failed Initialize(): blinks the ACT LED forever, once per
	// stage number, so the failing step is visible without a serial cable.
	void BlinkFailedStage (void);

private:
	// Copies new log text to SD:/log.txt (replaced at every boot), so the log
	// can be read without a serial cable: at start-up, on USB changes and
	// on start-up errors, and every 5 s in PROFILE=1 builds.
	void SaveLog (void);
	boolean m_bLogCreated = FALSE;

public:

	enum TStage
	{
		StageStart,
		StageInterrupt,		// 1 blink
		StageSerial,		// 2 (PROFILE=1 only)
		StageLogger,		// 3
		StageTimer,		// 4
		StageVideo,		// 5
		StageEmulator,		// 6
		StageRunning
	};

private:
	// Circle base services (order matters: constructed top to bottom)
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CNullDevice		m_NullDevice;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
#if CONFIG_PROFILE
	CSerialDevice		m_Serial;
	CSerialLog		m_SerialLog;	// the log's way to m_Serial
#endif
	CTimer			m_Timer;
	CLogger			m_Logger;
	CUSBHCIDevice		m_USBHCI;
	CEMMCDevice		m_EMMC;
	FATFS			m_FileSystem;
	boolean			m_bFileSystemMounted;
	unsigned		m_nStage;

	// Frontend
	CVideo			m_Video;
	CAudio			m_Audio;
	CInput			m_Input;
	CKeyMapMenu		m_KeyMapMenu;	// button setup for a new gamepad
#if CONFIG_NEOGEO
	CNeoGeo			m_Emulator;	// saves NVRAM and memory card itself
#elif CONFIG_SNES
	CSnes			m_Emulator;	// saves the cartridge RAM itself
#elif CONFIG_MD
	CMegaDrive		m_Emulator;	// saves the cartridge RAM itself
#else
	CEmulator		m_Emulator;
	CSRAM			m_SRAM;
#endif
#if CONFIG_PROFILE
	CProfiler		m_Profiler;
#endif
};

#endif
