//
// neogeo.h - GnGeo core wrapper (SYSTEM=neogeo), the counterpart of
// CEmulator and CSRAM for the Game Boy
//
#ifndef _neogeo_h
#define _neogeo_h

#include <circle/types.h>

class CVideo;
class CAudio;
class CInput;

class CNeoGeo
{
public:
	CNeoGeo (CVideo *pVideo, CAudio *pAudio, CInput *pInput);
	~CNeoGeo (void);

	// Loads the game zip named in SD:/neogeo/config.txt and neogeo.zip
	// (the SD card must be mounted). Returns FALSE (and logs why) if the game cannot run.
	boolean Initialize (void);

	// Applies input, emulates one frame, hands over picture and sound.
	void RunFrame (void);

	// nMissed display refreshes passed without a frame (CVideo::Present()):
	// the next RunFrame() first emulates up to MaxCatchUp frames without
	// drawing them, so the game keeps its speed and the sound its flow.
	void CatchUp (unsigned nMissed);

	// Call once per frame. Writes NVRAM and the memory card to
	// SD:/neogeo/save/ once they changed and then stayed unchanged for
	// about a second.
	void Tick (void);

private:
	struct TSaveArea
	{
		const u8 *pData;
		unsigned nSize;
		u8 *pShadow;		// contents as of the last save
		boolean bDirty;
		unsigned nStableChecks;
	};

	boolean CheckSaveArea (TSaveArea *pArea);

	// One display frame of sound
	void RenderAudio (void);

private:
	CVideo *m_pVideo;
	CAudio *m_pAudio;
	CInput *m_pInput;

	unsigned m_nSampleRemainder;	// sample rate / 60 carry
	s16 *m_pSamples;

	// Frames still to catch up; CAudio holds 3 frames of sound
	unsigned m_nCatchUp;
	static const unsigned MaxCatchUp = 2;

	unsigned m_nFrames;
	TSaveArea m_NVRAM;
	TSaveArea m_MemCard;
};

#endif
