//
// video.h - the emulated screen on a GPU-scaled framebuffer
//
#ifndef _video_h
#define _video_h

#include <circle/bcmframebuffer.h>
#include <circle/timer.h>
#include <circle/types.h>
#include <stdint.h>

#include "system.h"

// The emulated screen is centred in a framebuffer with the display's aspect
// ratio, which the GPU scales to the whole screen. The firmware drives HDMI
// if a display answers there at power-on, else the composite (analog) out;
// Initialize() finds out which and sizes the framebuffer to match:
//   HDMI: the display's own aspect ratio, e.g. 16:9 at 1280x720 gives
//         256x144 for the Game Boy (exactly 5x), 398x224 for the Neo Geo
//         352x224 for the SNES and 440x224 for the Mega Drive
//   composite: 4:3 (sdtv_aspect=1), never narrower than the emulated
//         screen, plus a black border of nBorder percent of the picture
//         size on each side, so a CRT's bezel does not hide the edges.
//         With integer scaling the framebuffer is as high as the TV's
//         field instead, 240 lines, so every row of the picture is one line
// The SNES draws pixels 8:7 as wide as tall (SCREEN_PIXEL_W:H), so its
// framebuffer is narrower by that and the GPU stretches it to the width
// a SNES picture has on a TV. The Mega Drive's are 32:35, narrower than tall.
#if CONFIG_NEOGEO
#define SCREEN_WIDTH		304
#define SCREEN_HEIGHT		224
#define SCREEN_DEPTH		16	// RGB565, as GnGeo draws
typedef uint16_t TScreenPixel;
#elif CONFIG_SNES
#define SCREEN_WIDTH		256
#define SCREEN_HEIGHT		224
#define SCREEN_PIXEL_W		8
#define SCREEN_PIXEL_H		7
#define SCREEN_DEPTH		16	// RGB565, as Snes9x draws
typedef uint16_t TScreenPixel;
#elif CONFIG_MD
#define SCREEN_WIDTH		320
#define SCREEN_HEIGHT		224
#define SCREEN_PIXEL_W		32
#define SCREEN_PIXEL_H		35
#define SCREEN_DEPTH		16	// RGB565, as PicoDrive draws
typedef uint16_t TScreenPixel;
#else
#define SCREEN_WIDTH		160
#define SCREEN_HEIGHT		144
#define SCREEN_DEPTH		32
typedef uint32_t TScreenPixel;	// gambatte's pixel type (RGB32)
#endif
#ifndef SCREEN_PIXEL_W
#define SCREEN_PIXEL_W		1	// square pixels
#define SCREEN_PIXEL_H		1
#endif

class CVideo
{
public:
	CVideo (void);
	~CVideo (void);

	// nBorder: border on composite out, percent of the picture on each
	// side (0 to 20); HDMI shows the whole picture
	// bInteger: on composite out, draw every row of the picture as exactly
	// one TV line. The border is what is left over, so nBorder is ignored
	// nWidthPercent: with bInteger, the picture's width in percent of the
	// one with the right proportions (50 to 200), at most the whole screen
	// nPixelWidth: with bInteger, draw every pixel of the picture as exactly
	// this many of the signal's 720 per line instead, at most as many as
	// fit; 0 to use nWidthPercent
	boolean Initialize (unsigned nBorder, boolean bInteger, unsigned nWidthPercent, unsigned nPixelWidth);

	// TRUE if the firmware drives an HDMI display (FALSE: composite out).
	// Valid after Initialize().
	boolean IsHDMI (void) const	{ return m_bHDMI; }

	// The display's refresh rate as Present() measured it: 50 or 60 (Hz)
	unsigned GetRefreshRate (void) const	{ return m_nPeriod > CLOCKHZ / 55 ? 50 : 60; }

#if CONFIG_GB
	// gambatte renders into this buffer (SCREEN_WIDTH x SCREEN_HEIGHT)
	uint32_t *GetPixelBuffer (void)	{ return m_Pixels; }
#endif

	// Where Present() copies the picture from (pitch in pixels)
	void SetSource (const TScreenPixel *pSource, unsigned nPitch)
	{
		m_pSource = pSource;
		m_nSourcePitch = nPitch;
	}

	const TScreenPixel *GetSource (unsigned *pPitch) const
	{
		*pPitch = m_nSourcePitch;
		return m_pSource;
	}

	// A complete frame is in the source buffer.
	void FrameReady (void)		{ m_bFrameReady = TRUE; }

	// Copies the latest frame into the back buffer, flips and waits for
	// the display's vertical sync (paces the main loop at the display's
	// rate). Returns how many vsyncs passed since the last call's without
	// a frame: 0 when the frame was ready in time, more when the work took
	// longer than a refresh (none after a pause of over MaxMissed).
	unsigned Present (void);

private:
	static boolean DetectHDMI (void);

private:
	void ClearBuffer (unsigned nBuffer);
	TScreenPixel *GetBufferLine (unsigned nBuffer, unsigned nLine);

private:
	CBcmFrameBuffer *m_pFrameBuffer;
	boolean m_bHDMI;
	unsigned m_nWidth;		// framebuffer size
	unsigned m_nHeight;
	unsigned m_nOffsetX;		// picture position in the framebuffer
	unsigned m_nOffsetY;
	unsigned m_nBackBuffer;
	volatile boolean m_bFrameReady;

	const TScreenPixel *m_pSource;
	unsigned m_nSourcePitch;

	// Vsync timing: when the last one passed, and the refresh period as
	// measured (system timer ticks, microseconds)
	unsigned m_nLastVSync;
	unsigned m_nPeriod;
	static const unsigned MaxMissed = 8;

#if CONFIG_GB
	uint32_t m_Pixels[SCREEN_WIDTH * SCREEN_HEIGHT];
#endif
};

#endif
