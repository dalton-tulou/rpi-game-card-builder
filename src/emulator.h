//
// emulator.h - Game Boy (gambatte-speedrun's libgambatte) wrapper
//
// The game is read from the SD card as SD:/gb/config.txt says (see
// gb/config.h); the boot ROMs are built in.
//
#ifndef _emulator_h
#define _emulator_h

#include <circle/types.h>
#include <stdint.h>
#include <gambatte.h>
#include "gb/config.h"

class CVideo;
class CAudio;
class CInput;

class CEmulator
{
public:
	CEmulator (CVideo *pVideo, CAudio *pAudio, CInput *pInput);
	~CEmulator (void);

	// Reads the settings file and the ROM, starts the boot ROM.
	// Returns FALSE (and logs why) if the game cannot run.
	boolean Initialize (void);

	// Applies input, runs the core for one frame.
	void RunFrame (void);

	gambatte::GB *GetCore (void)	{ return &m_GB; }
	const char *GetTitle (void) const { return m_Title; }	// from the ROM header
	u32 GetROMCRC (void) const	{ return m_nROMCRC; }

private:
	boolean LoadROM (char *pError, unsigned nErrorSize);
	void Resample (const u32 *pSamples, unsigned nSamples);

	static unsigned InputGetter (void *pParam);
	static void ExecCallback (int32_t nAddress, int64_t nCycleOffset);
	static unsigned ParsePaletteCombo (const char *pCombo);

private:
	CVideo *m_pVideo;
	CAudio *m_pAudio;
	CInput *m_pInput;

	CGBConfig m_Config;
	gambatte::GB m_GB;

	u8 *m_pROM;
	unsigned m_nROMSize;
	u32 m_nROMCRC;
	char m_Title[17];

	u32 *m_pSoundBuffer;		// gambatte's output, 2 MiHz stereo
	unsigned m_nOutRate;
	unsigned m_nPhase;		// resampler: output rate per input sample
	int m_nSumLeft, m_nSumRight;
	unsigned m_nSumCount;

	unsigned m_nBootKeys;		// gambatte button bits held during the boot ROM
	volatile boolean m_bBooting;

	static CEmulator *s_pThis;
};

#endif
