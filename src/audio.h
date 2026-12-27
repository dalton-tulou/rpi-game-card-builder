//
// audio.h - feeds the emulator's samples to the headphone jack (PWM) and HDMI
//
#ifndef _audio_h
#define _audio_h

#include <circle/interrupt.h>
#include <circle/sound/soundbasedevice.h>
#include <circle/types.h>

#include "system.h"

// CONFIG_AUDIO (AUDIO= in the Makefile)
#define AUDIO_AUTO		0	// headphone jack, plus HDMI with an HDMI display
#define AUDIO_HDMI		1	// HDMI only
#define AUDIO_PWM		2	// headphone jack only
#define AUDIO_NONE		3	// e.g. for QEMU, which has neither
#ifndef CONFIG_AUDIO
#define CONFIG_AUDIO		AUDIO_AUTO
#endif

// Sample rates. With HDMI in use, both outputs run at the HDMI rate.
// Game Boy: HDMI at 48 kHz. The headphone jack alone at 32 kHz: it cannot
// reproduce more, and fewer output samples are cheaper to make.
// Neo Geo: the YM2610 is rendered at the output rate, so it is kept low:
// 32 kHz (the lowest rate every HDMI sink takes), 22.05 kHz on the jack alone.
#if CONFIG_NEOGEO
#define AUDIO_RATE_HDMI		32000
#define AUDIO_RATE_PWM		22050
#elif CONFIG_SNES	// mixed at the output rate: the SNES's own 32 kHz
#define AUDIO_RATE_HDMI		32000
#define AUDIO_RATE_PWM		32000
#elif CONFIG_MD		// the YM2612 is rendered at the output rate: lower is faster
#define AUDIO_RATE_HDMI		48000
#define AUDIO_RATE_PWM		32000
#else
#define AUDIO_RATE_HDMI		48000
#define AUDIO_RATE_PWM		32000
#endif
#define AUDIO_RATE_MAX		48000
#define AUDIO_QUEUE_MSECS	100

class CAudio
{
public:
	CAudio (CInterruptSystem *pInterrupt);
	~CAudio (void);

	// bHDMI: the display is on HDMI (CVideo::IsHDMI()). Picks the outputs
	// and the sample rate; call before the emulator asks for the rate.
	boolean Initialize (boolean bHDMI);

	unsigned GetSampleRate (void) const	{ return m_nSampleRate; }

	// Called by the emulator for every output sample.
	void PutSample (s16 nLeft, s16 nRight)
	{
		if (m_nBufferFrames < BufferFrames)
		{
			m_Buffer[m_nBufferFrames * 2]     = nLeft;
			m_Buffer[m_nBufferFrames * 2 + 1] = nRight;
			m_nBufferFrames++;
		}
	}

	// Same for a block of interleaved stereo samples.
	void PutSamples (const s16 *pSamples, unsigned nFrames)
	{
		for (unsigned i = 0; i < nFrames; i++)
		{
			PutSample (pSamples[2 * i], pSamples[2 * i + 1]);
		}
	}

	// Hands the samples of the last frame to each sound device. If a queue
	// is full (emulation slightly faster than the display) the rest is
	// dropped; if it runs empty (slowdown) the device plays silence.
	void Flush (void);

private:
	CSoundBaseDevice *Start (CSoundBaseDevice *pDevice, const char *pName);

private:
	CInterruptSystem *m_pInterrupt;
	CSoundBaseDevice *m_pPWM;
	CSoundBaseDevice *m_pHDMI;
	unsigned m_nSampleRate;

	// Enough for one frame even at low frame rates
	static const unsigned BufferFrames = AUDIO_RATE_MAX / 16;
	s16 m_Buffer[BufferFrames * 2];
	unsigned m_nBufferFrames;
};

#endif
