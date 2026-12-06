//
// snes.h - Snes9x 2002 core wrapper (SYSTEM=snes), the counterpart of
// CNeoGeo
//
#ifndef _snes_h
#define _snes_h

#include <circle/types.h>

class CVideo;
class CAudio;
class CInput;

class CSnes
{
public:
	CSnes (CVideo *pVideo, CAudio *pAudio, CInput *pInput);
	~CSnes (void);

	// Loads the ROM named in SD:/snes/config.txt and its save (the SD card
	// must be mounted). Returns FALSE (and logs why) if the game cannot run.
	boolean Initialize (void);

	// Applies input, emulates one frame, hands over picture and sound.
	void RunFrame (void);

	// nMissed display refreshes passed without a frame (CVideo::Present()):
	// the next RunFrame() first emulates up to MaxCatchUp frames without
	// drawing them, so the game keeps its speed and the sound its flow.
	void CatchUp (unsigned nMissed);

	// Call once per frame. Writes the cartridge RAM to SD:/snes/save/
	// once it changed and then stayed unchanged for about a second.
	void Tick (void);

private:
	boolean LoadSave (void);
	boolean WriteSave (void);

	// One display frame of sound
	void RenderAudio (void);

private:
	CVideo *m_pVideo;
	CAudio *m_pAudio;
	CInput *m_pInput;

	char m_SavePath[200];

	unsigned m_nSampleRemainder;	// sample rate / 60 carry
	s16 *m_pSamples;

	// Frames still to catch up; CAudio holds 3 frames of sound
	unsigned m_nCatchUp;
	static const unsigned MaxCatchUp = 2;

	// Cartridge RAM and its contents as of the last save
	unsigned m_nFrames;
	u8 *m_pSRAM;
	unsigned m_nSRAMSize;
	u8 *m_pShadow;
	boolean m_bDirty;
	unsigned m_nStableChecks;
};

#endif
