//
// video.cpp
//
#include "video.h"
#include <circle/bcmpropertytags.h>
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <assert.h>

static const char FromVideo[] = "video";

CVideo::CVideo (void)
:	m_pFrameBuffer (nullptr),
	m_bHDMI (FALSE),
	m_nWidth (SCREEN_WIDTH),
	m_nHeight (SCREEN_HEIGHT),
	m_nOffsetX (0),
	m_nOffsetY (0),
	m_nBackBuffer (1),
	m_bFrameReady (FALSE),
	m_pSource (nullptr),
	m_nSourcePitch (0),
	m_nLastVSync (0),
	m_nPeriod (CLOCKHZ / 60)
{
#if CONFIG_GB
	memset (m_Pixels, 0, sizeof m_Pixels);
	SetSource (m_Pixels, SCREEN_WIDTH);
#endif
}

CVideo::~CVideo (void)
{
	delete m_pFrameBuffer;
}

// Even, rounded to nearest
static unsigned RoundEven (unsigned nNum, unsigned nDenom)
{
	return (2 * nNum + nDenom) / (2 * nDenom) & ~1u;
}

boolean CVideo::Initialize (unsigned nBorder, boolean bInteger, unsigned nWidthPercent,
			     unsigned nPixelWidth)
{
	m_bHDMI = DetectHDMI ();

	CBcmPropertyTags Tags;
	TPropertyTagDisplayDimensions Dimensions;
	boolean bDimensions =    Tags.GetTag (PROPTAG_GET_DISPLAY_DIMENSIONS, &Dimensions, sizeof Dimensions)
			      && Dimensions.nWidth != 0 && Dimensions.nHeight != 0;

	unsigned nAspectW = 4, nAspectH = 3;	// composite: sdtv_aspect=1
	if (m_bHDMI)
	{
		if (bDimensions)
		{
			nAspectW = Dimensions.nWidth;
			nAspectH = Dimensions.nHeight;
		}
		else
		{
			nAspectW = 16;
			nAspectH = 9;
		}
	}
	// The picture plus the border makes 100 %
	if (m_bHDMI)
	{
		nBorder = 0;
		bInteger = FALSE;
	}
	if (bInteger)
	{
		nBorder = 0;		// the border is what is left over
	}
	boolean bExact = bInteger && nPixelWidth != 0;
	if (!bInteger || nWidthPercent < 50 || nWidthPercent > 200)
	{
		nWidthPercent = 100;
	}
	if (nBorder > 20)
	{
		nBorder = 20;
	}
	unsigned nPercent = 100 - 2 * nBorder;
	unsigned nLines = bDimensions ? Dimensions.nHeight : 480;	// NTSC
	// Integer scaling: one framebuffer row per line of a field. The usual
	// interlaced picture is two fields; the progressive modes have one.
	m_nHeight = bInteger ? (nLines > 300 ? nLines / 2 : nLines)
			     : RoundEven (SCREEN_HEIGHT * 100, nPercent);
	if (m_nHeight < SCREEN_HEIGHT)
	{
		m_nHeight = SCREEN_HEIGHT;
	}

	// The display's aspect ratio in the emulated screen's pixels; never
	// narrower than the picture and its border. A narrower framebuffer makes
	// the picture wider, as the GPU stretches it to the whole screen.
	m_nWidth = RoundEven (m_nHeight * nAspectW * SCREEN_PIXEL_H * 100,
			      nAspectH * SCREEN_PIXEL_W * nWidthPercent);
	unsigned nColumns = bDimensions ? Dimensions.nWidth : 720;
	if (bExact)
	{
		if (nPixelWidth > nColumns / SCREEN_WIDTH)
		{
			nPixelWidth = nColumns / SCREEN_WIDTH;
		}
		m_nWidth = nColumns / nPixelWidth;
	}
	unsigned nMinWidth = RoundEven (SCREEN_WIDTH * 100, nPercent);
	if (nMinWidth < SCREEN_WIDTH)
	{
		nMinWidth = SCREEN_WIDTH;
	}
	if (m_nWidth < nMinWidth)
	{
		m_nWidth = nMinWidth;
	}
	// Whole 16/32-byte lines: no padding in the pitch. To the nearest with
	// integer scaling, for the width asked for (SCREEN_WIDTH is a multiple).
	// Exact pixels need the exact width: 720, 360, 240 or 180.
	if (!bExact)
	{
		m_nWidth = (m_nWidth + (bInteger ? 4 : 7)) & ~7u;
	}
	m_nOffsetX = (m_nWidth - SCREEN_WIDTH) / 2;
	m_nOffsetY = (m_nHeight - SCREEN_HEIGHT) / 2;

	// Two pages stacked vertically: page 0 at y=0, page 1 at y=m_nHeight.
	m_pFrameBuffer = new CBcmFrameBuffer (m_nWidth, m_nHeight, SCREEN_DEPTH, m_nWidth, m_nHeight * 2);
	if (!m_pFrameBuffer->Initialize ())
	{
		CLogger::Get ()->Write (FromVideo, LogError, "Cannot initialise framebuffer");
		return FALSE;
	}

	ClearBuffer (0);
	ClearBuffer (1);
	m_pFrameBuffer->SetVirtualOffset (0, 0);
	m_nBackBuffer = 1;

	CLogger::Get ()->Write (FromVideo, LogNotice, "%s out, framebuffer %ux%u, pitch %u, border %u%%",
				m_bHDMI ? "HDMI" : "Composite", m_pFrameBuffer->GetWidth (), m_pFrameBuffer->GetHeight (),
				m_pFrameBuffer->GetPitch (), nBorder);
	if (bInteger)
	{
		CLogger::Get ()->Write (FromVideo, nLines % m_nHeight == 0 ? LogNotice : LogWarning,
					"Integer scaling: %u TV lines / %u rows, width %u%%",
					nLines, m_nHeight, nWidthPercent);
	}
	if (bExact)
	{
		CLogger::Get ()->Write (FromVideo, nColumns % m_nWidth == 0 ? LogNotice : LogWarning,
					"Exact pixels: %u TV pixels / %u", nColumns, m_nWidth);
	}
	return TRUE;
}

unsigned CVideo::Present (void)
{
	assert (m_pFrameBuffer != nullptr);

	if (m_bFrameReady && m_pSource != nullptr)
	{
		m_bFrameReady = FALSE;

		for (unsigned y = 0; y < SCREEN_HEIGHT; y++)
		{
			memcpy (GetBufferLine (m_nBackBuffer, m_nOffsetY + y) + m_nOffsetX,
				m_pSource + y * m_nSourcePitch,
				SCREEN_WIDTH * sizeof (TScreenPixel));
		}

		m_pFrameBuffer->SetVirtualOffset (0, m_nBackBuffer * m_nHeight);
		m_nBackBuffer ^= 1;
	}

	m_pFrameBuffer->WaitForVerticalSync ();

	unsigned nNow = CTimer::GetClockTicks ();
	unsigned nInterval = nNow - m_nLastVSync;
	m_nLastVSync = nNow;

	// Intervals of about one refresh tune the period (60 Hz, 59.94 Hz or
	// 50 Hz); longer ones are refreshes the frame missed.
	if (2 * nInterval < 3 * m_nPeriod)
	{
		if (2 * nInterval > m_nPeriod)
		{
			m_nPeriod += ((int) nInterval - (int) m_nPeriod) / 16;
		}
		return 0;
	}
	unsigned nMissed = (nInterval + m_nPeriod / 2) / m_nPeriod - 1;
	return nMissed <= MaxMissed ? nMissed : 0;
}

// The firmware reads the display's EDID over HDMI only when it drives HDMI.
boolean CVideo::DetectHDMI (void)
{
	CBcmPropertyTags Tags;
	TPropertyTagEDIDBlock EDID;
	EDID.nBlockNumber = EDID_FIRST_BLOCK;
	return    Tags.GetTag (PROPTAG_GET_EDID_BLOCK, &EDID, sizeof EDID, 4)
	       && EDID.nStatus == EDID_STATUS_SUCCESS;
}

void CVideo::ClearBuffer (unsigned nBuffer)
{
	for (unsigned y = 0; y < m_nHeight; y++)
	{
		memset (GetBufferLine (nBuffer, y), 0, m_nWidth * sizeof (TScreenPixel));
	}
}

TScreenPixel *CVideo::GetBufferLine (unsigned nBuffer, unsigned nLine)
{
	uintptr nBase = m_pFrameBuffer->GetBuffer ();
	unsigned nPitch = m_pFrameBuffer->GetPitch ();
	return (TScreenPixel *) (nBase + (nBuffer * m_nHeight + nLine) * nPitch);
}
