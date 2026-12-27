//
// video.cpp
//
#include "video.h"
#include "linefilter.h"
#if CONFIG_SCALETEST
#include <circle/chargenerator.h>
#include <circle/font.h>
#include <stdlib.h>
#endif
#include <circle/bcmpropertytags.h>
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char FromVideo[] = "video";

CVideo::CVideo (void)
:	m_pFrameBuffer (nullptr),
	m_bHDMI (FALSE),
	m_nWidth (SCREEN_WIDTH),
	m_nHeight (SCREEN_HEIGHT),
	m_nRepeat (1),
	m_nFixedRepeat (0),
	m_bDoubleRows (FALSE),
	m_nRowRepeat (1),
	m_nCropX (0),
	m_nCopyWidth (SCREEN_WIDTH),
	m_nOffsetX (0),
	m_nOffsetY (0),
	m_nBackBuffer (1),
	m_bFrameReady (FALSE),
	m_pSource (nullptr),
	m_nSourcePitch (0),
	m_nLastVSync (0),
	m_nPeriod (CLOCKHZ / 60),
	m_nCopyTicks (0)
#if CONFIG_SCALETEST
	, m_nScaling (0),
	m_nTestTime (0),
	m_nTestPercent (100),
	m_nDisplayWidth (0),
	m_nDisplayHeight (0),
	m_pFilter (nullptr),
	m_bFilter (FALSE),
	m_pGPUFilter (m_SharpFilter),
	m_bFilterFailed (FALSE),
	m_nLabelFrames (0),
	m_nSettle (0),
	m_nMissed (0)
#endif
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

unsigned CVideo::ClampPixelTime (unsigned nPixelTime)
{
	return nPixelTime < MinPixelTime ? MinPixelTime : nPixelTime > MaxPixelTime ? MaxPixelTime : nPixelTime;
}

#if !CONFIG_SCALETEST
boolean CVideo::Initialize (unsigned nBorder, boolean bInteger, unsigned nWidthPercent,
			     unsigned nPixelWidth, unsigned nPixelTime, boolean bSharp)
{
	if (bInteger && nPixelTime != 0 && !DetectHDMI ())
	{
		nPixelTime = ClampPixelTime (nPixelTime);
		int Filter[GPUFilterSize];
		// The firmware counts 576 lines for PAL
		CBcmPropertyTags Tags;
		TPropertyTagDisplayDimensions Dimensions;
		boolean bPAL =    Tags.GetTag (PROPTAG_GET_DISPLAY_DIMENSIONS, &Dimensions, sizeof Dimensions)
			       && Dimensions.nHeight == 576;
		CLineFilter::GetGPUFilter (nPixelTime, bSharp ? 0 : bPAL ? FilterCutoffPAL : FilterCutoff, Filter);
		if (SetGPUFilter (Filter))
		{
			m_nFixedRepeat = 1;
			m_bDoubleRows = TRUE;
		}
		else
		{
			CLogger::Get ()->Write (FromVideo, LogWarning, "Filter not set, the GPU averages instead");
		}
	}
	return SetUp (nBorder, bInteger, nWidthPercent, nPixelWidth, nPixelTime);
}
#endif

boolean CVideo::SetUp (unsigned nBorder, boolean bInteger, unsigned nWidthPercent,
		       unsigned nPixelWidth, unsigned nPixelTime)
{
	m_bHDMI = DetectHDMI ();

	CBcmPropertyTags Tags;
	TPropertyTagDisplayDimensions Dimensions;
	boolean bDimensions =    Tags.GetTag (PROPTAG_GET_DISPLAY_DIMENSIONS, &Dimensions, sizeof Dimensions)
			      && Dimensions.nWidth != 0 && Dimensions.nHeight != 0;
#if CONFIG_SCALETEST
	// Once there is a framebuffer, the firmware gives its size instead
	if (m_nDisplayWidth != 0)
	{
		Dimensions.nWidth = m_nDisplayWidth;
		Dimensions.nHeight = m_nDisplayHeight;
		bDimensions = TRUE;
	}
#endif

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
	boolean bTimed = bInteger && nPixelTime != 0;
	boolean bExact = bInteger && !bTimed && nPixelWidth != 0;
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

	// The display's aspect ratio in the emulated screen's pixels. A narrower
	// framebuffer makes the picture wider, as the GPU stretches it to the
	// whole screen; with integer scaling it can be narrower than the picture,
	// whose sides are then cut off.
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
	if (bTimed)
	{
		// The signal's pixels last 1/13.5 MHz = 20000/27 tenths of a ns
		unsigned nLineTime = nColumns * 20000 / 27;
		nPixelTime = ClampPixelTime (nPixelTime);
		if (m_nFixedRepeat != 0)
		{
			// The GPU's filter blends the pixels
			m_nRepeat = m_nFixedRepeat;
			m_nWidth = RoundEven (m_nRepeat * nLineTime, nPixelTime);
		}
		else
		{
			// Every pixel is drawn several times over, so that the GPU has
			// to shrink the lines to less than 2/3. Its scaler should then
			// average all it shrinks into a pixel of the signal (TPZ in
			// Linux's vc4_plane.c), which puts the edges between two of those.
			do
			{
				m_nRepeat++;
				m_nWidth = RoundEven (m_nRepeat * nLineTime, nPixelTime);
			}
			while (   2 * m_nWidth <= 3 * nColumns
			       && (m_nRepeat + 1) * SCREEN_WIDTH <= MaxRepeatWidth);
		}
	}
#if CONFIG_SCALETEST
	if (m_bFilter)
	{
		m_nWidth = nColumns;
	}
	const boolean bFilter = m_bFilter;
#else
	const boolean bFilter = FALSE;
#endif
	unsigned nMinWidth = RoundEven (SCREEN_WIDTH * 100, nPercent);
	if (nMinWidth < SCREEN_WIDTH)
	{
		nMinWidth = SCREEN_WIDTH;
	}
	if (!bInteger && m_nWidth < nMinWidth)
	{
		m_nWidth = nMinWidth;
	}
	// Whole 16/32-byte lines: no padding in the pitch. To the nearest with
	// integer scaling, for the width asked for (SCREEN_WIDTH is a multiple).
	// Exact pixels need the exact width: 720, 360, 240 or 180. So do timed ones.
	if (!bExact && !bTimed && !bFilter)
	{
		m_nWidth = (m_nWidth + (bInteger ? 4 : 7)) & ~7u;
	}
	m_nCopyWidth = bFilter ? m_nWidth : SCREEN_WIDTH * m_nRepeat;
	m_nCropX = 0;
	if (m_nCopyWidth > m_nWidth)
	{
		m_nCropX = (m_nCopyWidth - m_nWidth) / 2;	// as much on each side
		m_nCopyWidth = m_nWidth;
	}
	m_nOffsetX = (m_nWidth - m_nCopyWidth) / 2;
	m_nOffsetY = (m_nHeight - SCREEN_HEIGHT) / 2;
	// The firmware says 480 lines even for 240p, so it scales 240 rows to
	// twice as many, with the same filter: that blurs them. As many rows as
	// lines leave nothing to scale.
	m_nRowRepeat = bTimed && m_bDoubleRows && nLines > 300 ? 2 : 1;
	m_nHeight *= m_nRowRepeat;
	m_nOffsetY *= m_nRowRepeat;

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
	if (m_nCropX != 0)
	{
		CLogger::Get ()->Write (FromVideo, LogNotice, "Wider than the screen: %u of %u columns cut off on each side",
					m_nCropX / m_nRepeat, SCREEN_WIDTH);
	}
	if (bExact)
	{
		CLogger::Get ()->Write (FromVideo, nColumns % m_nWidth == 0 ? LogNotice : LogWarning,
					"Exact pixels: %u TV pixels / %u", nColumns, m_nWidth);
	}
	if (bTimed)
	{
		CLogger::Get ()->Write (FromVideo, LogNotice, "Timed pixels: %u.%u ns, drawn %u times",
					nPixelTime / 10, nPixelTime % 10, m_nRepeat);
	}
	return TRUE;
}

unsigned CVideo::Present (void)
{
	assert (m_pFrameBuffer != nullptr);
	unsigned nStart = CTimer::GetClockTicks ();

	if (m_bFrameReady && m_pSource != nullptr)
	{
		m_bFrameReady = FALSE;

		const TScreenPixel *pSource = m_pSource;
		unsigned nSourcePitch = m_nSourcePitch;
#if CONFIG_SCALETEST
		pSource = DrawLabel (pSource, &nSourcePitch);
#endif
		for (unsigned y = 0; y < SCREEN_HEIGHT; y++)
		{
			const TScreenPixel *pLine = pSource + y * nSourcePitch;
#if CONFIG_SCALETEST
			if (m_bFilter)
			{
				// Often the same as the line above
				if (y == 0 || memcmp (pLine, pLine - nSourcePitch, SCREEN_WIDTH * sizeof (TScreenPixel)) != 0)
				{
					m_pFilter->Line (pLine, m_RepeatLine);
				}
				pLine = m_RepeatLine;
			}
			else
#endif
			if (m_nRepeat > 1)
			{
				TScreenPixel *pOut = m_RepeatLine;
				for (unsigned x = 0; x < SCREEN_WIDTH; x++)
				{
					TScreenPixel Pixel = pLine[x];
					for (unsigned n = 0; n < m_nRepeat; n++)
					{
						*pOut++ = Pixel;
					}
				}
				pLine = m_RepeatLine;
			}
			for (unsigned nRow = 0; nRow < m_nRowRepeat; nRow++)
			{
				memcpy (GetBufferLine (m_nBackBuffer, m_nOffsetY + y * m_nRowRepeat + nRow) + m_nOffsetX,
					pLine + m_nCropX, m_nCopyWidth * sizeof (TScreenPixel));
			}
		}

		m_pFrameBuffer->SetVirtualOffset (0, m_nBackBuffer * m_nHeight);
		m_nBackBuffer ^= 1;
	}

	m_nCopyTicks = CTimer::GetClockTicks () - nStart;
	m_pFrameBuffer->WaitForVerticalSync ();
#if CONFIG_SCALETEST
	if (m_nSettle > 0)
	{
		m_nSettle--;
	}
#endif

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
#if CONFIG_SCALETEST
	if (m_nSettle == 0 && nMissed <= MaxMissed)
	{
		m_nMissed += nMissed;
	}
#endif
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

// A command as vcgencmd sends it. pText is the command, then the answer.
struct TPropertyTagGenCmd
{
	TPropertyTag Tag;
	u32 nError;
	char Text[1024];
}
PACKED;

static boolean GenCmd (TPropertyTagGenCmd *pCmd)
{
	pCmd->Tag.nTagId = 0x00030080;		// GET_GENCMD_RESULT
	pCmd->Tag.nValueBufSize = sizeof *pCmd - sizeof (TPropertyTag);
	pCmd->Tag.nValueLength = 0;
	pCmd->nError = 0;
	static char Command[sizeof pCmd->Text];
	memcpy (Command, pCmd->Text, sizeof Command);

	CBcmPropertyTags Tags;
	if (   !Tags.GetTags (pCmd, sizeof *pCmd) || !(pCmd->Tag.nValueLength & VALUE_LENGTH_RESPONSE)
	    || strcmp (pCmd->Text, Command) == 0)		// left as it was
	{
		CLogger::Get ()->Write (FromVideo, LogWarning, "The firmware does not know the command");
		return FALSE;
	}
	pCmd->Text[sizeof pCmd->Text - 1] = '\0';
	CLogger::Get ()->Write (FromVideo, LogNotice, "Firmware: %u, \"%s\"", pCmd->nError, pCmd->Text);
	return pCmd->nError == 0 && strstr (pCmd->Text, "error") == nullptr;
}

boolean CVideo::SetGPUFilter (const int *pFilter)
{
	static TPropertyTagGenCmd Cmd;
	memset (&Cmd, 0, sizeof Cmd);
	unsigned nLength = snprintf (Cmd.Text, sizeof Cmd.Text, "scaling_kernel");
	for (unsigned i = 0; i < GPUFilterSize; i++)
	{
		nLength += snprintf (Cmd.Text + nLength, sizeof Cmd.Text - nLength, " %d", pFilter[i]);
	}
	return GenCmd (&Cmd);
}

#if CONFIG_SCALETEST

// The methods that ChangeScaling() goes through
enum TScaling {ScalingSharp, ScalingGPU, ScalingCPU, ScalingFilter, ScalingSoft, ScalingExact,
	       ScalingPPF, ScalingPPFRepeat, ScalingGPUFilter, ScalingGPUSoft,
	       ScalingGPUFilterRows, ScalingGPUSoftRows, ScalingPPFRows, ScalingPPFRepeatRows,
	       ScalingAverageRows, NumScalings};
static const char *const ScalingNames[NumScalings] =
{
	"1 NEAREST (GPU)", "2 SHRINK (GPU)", "3 AVERAGE (CPU)", "4 FILTER 5 MHZ", "5 FILTER 3.5 MHZ", "6 EXACT PIXELS",
	"7 PPF (GPU)", "8 PPF REPEAT (GPU)", "9 5 MHZ (GPU)", "10 3.5 MHZ (GPU)",
	"11 5 MHZ ROWS X2", "12 3.5 MHZ ROWS X2",
	"13 PPF ROWS X2", "14 PPF REP ROWS X2",
	"15 AVERAGE ROWS X2",
};

// The filter of the GPU's scaler (PPF in Linux's vc4_plane.c): four source
// pixels are weighed, in eight positions between two of them. The weights of
// one position are 8 apart. scaling_kernel= in config.txt picks a filter, and
// the firmware command of the same name takes the weights themselves.
// This is Mitchell and Netravali's bicubic one, as Linux uses.
static const int BicubicFilter[] =
{
	0, -2, -6, -8, -10, -8, -3, 2, 18, 50, 82, 119, 155, 187, 213, 227,
	227, 213, 187, 155, 119, 82, 50, 18, 2, -3, -8, -10, -8, -6, -2, 0,
};
// All of the nearest pixel, if the firmware's own cannot be read
static const int NearestFilter[] =
{
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 255, 255,
	255, 255, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
#define LABEL_FRAMES	240		// the label is shown this long
#define SETTLE_FRAMES	30		// after a change, before missed refreshes count

boolean CVideo::Initialize (unsigned nBorder, boolean bInteger, unsigned nWidthPercent,
			     unsigned nPixelWidth, unsigned nPixelTime, boolean bSharp)
{
	m_bHDMI = DetectHDMI ();
	if (m_bHDMI)
	{
		m_nLabelFrames = LABEL_FRAMES;
		return SetUp (nBorder, bInteger, nWidthPercent, nPixelWidth, nPixelTime);
	}

	CBcmPropertyTags Tags;
	TPropertyTagDisplayDimensions Dimensions;
	if (   !Tags.GetTag (PROPTAG_GET_DISPLAY_DIMENSIONS, &Dimensions, sizeof Dimensions)
	    || Dimensions.nWidth == 0 || Dimensions.nHeight == 0)
	{
		Dimensions.nWidth = 720;
		Dimensions.nHeight = 480;
	}
	m_nDisplayWidth = Dimensions.nWidth;
	m_nDisplayHeight = Dimensions.nHeight;

	// The width that was asked for as a pixel time, for every method
	unsigned nLineTime = m_nDisplayWidth * 20000 / 27;
	unsigned nLines = m_nDisplayHeight > 300 ? m_nDisplayHeight / 2 : m_nDisplayHeight;
	u64 nRight = (u64) nLineTime * 3 * SCREEN_PIXEL_W;	// of the right width: over nShape
	unsigned nShape = nLines * 4 * SCREEN_PIXEL_H;
	if (nWidthPercent < 50 || nWidthPercent > 200)
	{
		nWidthPercent = 100;
	}
	m_nScaling = ScalingSharp;
	if (nPixelTime != 0)
	{
		m_nScaling = bSharp ? ScalingAverageRows : ScalingGPUSoftRows;	// as without SCALETEST
		m_nTestTime = nPixelTime;
	}
	else if (nPixelWidth != 0)
	{
		m_nScaling = ScalingExact;
		m_nTestTime = nPixelWidth * 20000 / 27;
	}
	else
	{
		m_nTestTime = (unsigned) (nRight * nWidthPercent / (100 * nShape));
	}
	m_nTestTime = ClampPixelTime (m_nTestTime);
	m_nTestPercent = (unsigned) (((u64) m_nTestTime * nShape * 100 + nRight / 2) / nRight);

	m_pFilter = new CLineFilter;
	ReadGPUFilter ();
	CLineFilter::GetGPUFilter (m_nTestTime, 5000, m_LowPassFilter[0]);
	CLineFilter::GetGPUFilter (m_nTestTime, FilterCutoff, m_LowPassFilter[1]);
	CLineFilter::GetGPUFilter (m_nTestTime, 0, m_LowPassFilter[2]);
	return SetUpScaling ();
}

void CVideo::ChangeScaling (int nStep)
{
	m_nLabelFrames = LABEL_FRAMES;
	if (m_bHDMI)
	{
		return;
	}
	m_nScaling = (m_nScaling + NumScalings + nStep) % NumScalings;
	delete m_pFrameBuffer;
	m_pFrameBuffer = nullptr;
	if (!SetUpScaling ())
	{
		// Nothing can be shown without a framebuffer: back to the first
		CLogger::Get ()->Write (FromVideo, LogError, "%s failed", ScalingNames[m_nScaling]);
		m_nScaling = ScalingSharp;
		delete m_pFrameBuffer;
		m_pFrameBuffer = nullptr;
		if (!SetUpScaling ())
		{
			CLogger::Get ()->Write (FromVideo, LogPanic, "No framebuffer");
		}
	}
}

boolean CVideo::SetUpScaling (void)
{
	m_nLabelFrames = LABEL_FRAMES;
	m_nSettle = SETTLE_FRAMES;
	m_nMissed = 0;
	m_nRepeat = 1;
	m_bFilter = FALSE;
	m_nFixedRepeat = 0;
	m_bDoubleRows = m_nScaling >= ScalingGPUFilterRows;
	const int *pGPUFilter = m_SharpFilter;
	switch (m_nScaling)
	{
	case ScalingPPF:
	case ScalingPPFRows:
	case ScalingPPFRepeatRows:
	case ScalingPPFRepeat:	pGPUFilter = BicubicFilter;		break;
	case ScalingGPUFilterRows:
	case ScalingGPUFilter:	pGPUFilter = m_LowPassFilter[0];	break;
	case ScalingGPUSoftRows:
	case ScalingGPUSoft:	pGPUFilter = m_LowPassFilter[1];	break;
	case ScalingAverageRows: pGPUFilter = m_LowPassFilter[2];	break;
	default:							break;
	}
	m_bFilterFailed = pGPUFilter != m_pGPUFilter && !SetGPUFilter (pGPUFilter);
	if (!m_bFilterFailed)
	{
		m_pGPUFilter = pGPUFilter;	// else the GPU still has the old one
	}
	CLogger::Get ()->Write (FromVideo, LogNotice, "Scaling %s, %u.%u ns", ScalingNames[m_nScaling],
				m_nTestTime / 10, m_nTestTime % 10);

	unsigned nCutoff = 0;		// kHz
	switch (m_nScaling)
	{
	case ScalingSharp:
		return SetUp (0, TRUE, m_nTestPercent, 0, 0);

	case ScalingGPU:
		return SetUp (0, TRUE, 100, 0, m_nTestTime);

	case ScalingExact:
	{
		unsigned nPixelWidth = (m_nTestTime * 27 + 10000) / 20000;
		return SetUp (0, TRUE, 100, nPixelWidth, 0);
	}

	case ScalingGPUFilterRows:
	case ScalingGPUSoftRows:
	case ScalingAverageRows:
	case ScalingPPFRows:
	case ScalingPPF:
	case ScalingGPUFilter:
	case ScalingGPUSoft:
		m_nFixedRepeat = 1;
		return SetUp (0, TRUE, 100, 0, m_nTestTime);

	case ScalingPPFRepeat:
	case ScalingPPFRepeatRows:
	{
		// As often as the GPU does not start to average (see SetUp)
		unsigned nLineTime = m_nDisplayWidth * 20000 / 27;
		m_nFixedRepeat = 1;
		while (   2 * RoundEven ((m_nFixedRepeat + 1) * nLineTime, m_nTestTime) <= 3 * m_nDisplayWidth
		       && (m_nFixedRepeat + 1) * SCREEN_WIDTH <= MaxRepeatWidth)
		{
			m_nFixedRepeat++;
		}
		return SetUp (0, TRUE, 100, 0, m_nTestTime);
	}

	case ScalingFilter:
		nCutoff = 5000;
		break;

	case ScalingSoft:
		nCutoff = 3500;
		break;

	default:
		break;
	}
	m_bFilter = TRUE;
	m_pFilter->Initialize (m_nDisplayWidth, m_nTestTime, nCutoff);
	return SetUp (0, TRUE, 100, 0, 0);
}

// The filter that config.txt picked, to go back to
void CVideo::ReadGPUFilter (void)
{
	static TPropertyTagGenCmd Cmd;
	memset (&Cmd, 0, sizeof Cmd);
	strcpy (Cmd.Text, "scaling_kernel");
	unsigned nFound = 0;
	if (GenCmd (&Cmd))
	{
		const char *p = strchr (Cmd.Text, '=');
		p = p != nullptr ? p + 1 : Cmd.Text;
		while (*p != '\0' && nFound < GPUFilterSize)
		{
			char *pEnd;
			long nWeight = strtol (p, &pEnd, 0);
			if (pEnd == p)
			{
				p++;
				continue;
			}
			m_SharpFilter[nFound++] = (int) nWeight;
			p = pEnd;
		}
	}
	if (nFound != GPUFilterSize)
	{
		CLogger::Get ()->Write (FromVideo, LogWarning, "Cannot read the GPU's filter (%u weights)", nFound);
		memcpy (m_SharpFilter, NearestFilter, sizeof m_SharpFilter);
	}
}

// The picture with the method's name on it, while that is to be shown
const TScreenPixel *CVideo::DrawLabel (const TScreenPixel *pSource, unsigned *pPitch)
{
	if (m_nLabelFrames == 0)
	{
		return pSource;
	}
	m_nLabelFrames--;

	for (unsigned y = 0; y < SCREEN_HEIGHT; y++)
	{
		memcpy (m_LabelScreen + y * SCREEN_WIDTH, pSource + y * *pPitch, SCREEN_WIDTH * sizeof (TScreenPixel));
	}
	*pPitch = SCREEN_WIDTH;

	char Lines[2][20];
	snprintf (Lines[0], sizeof Lines[0], "%s", m_bHDMI ? "ANALOG VIDEO ONLY" : ScalingNames[m_nScaling]);
	snprintf (Lines[1], sizeof Lines[1], m_bFilterFailed ? "FILTER NOT SET" : "MISSED %u", m_nMissed);

	static const CCharGenerator Font (Font8x8);
	const unsigned nSize = 8;
	const unsigned nCols = 18;		// fits when the Game Boy's sides are cut off too
	const unsigned nLeft = (SCREEN_WIDTH - nCols * nSize) / 2;
	for (unsigned nLine = 0; nLine < 2; nLine++)
	{
		const char *p = Lines[nLine];
		for (unsigned nCol = 0; nCol < nCols; nCol++)
		{
			char c = *p != '\0' ? *p++ : ' ';
			for (unsigned y = 0; y < nSize; y++)
			{
				CCharGenerator::TPixelLine Bits = Font.GetPixelLine (c, y);
				TScreenPixel *pPixel =   m_LabelScreen + (16 + nLine * nSize + y) * SCREEN_WIDTH
						       + nLeft + nCol * nSize;
				for (unsigned x = 0; x < nSize; x++)
				{
					pPixel[x] = Font.GetPixel (x, Bits) ? (TScreenPixel) ~0u : 0;
				}
			}
		}
	}
	return m_LabelScreen;
}

#endif
