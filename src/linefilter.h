//
// linefilter.h - the low-pass filter for the lines of the TV signal: as
// weights for the GPU's scaler, or (only used with SCALETEST=1) on the ARM
//
#ifndef _linefilter_h
#define _linefilter_h

#include <circle/types.h>

#include "video.h"

class CLineFilter
{
public:
	// nColumns: the signal's pixels per line (13.5 MHz), at most MaxColumns
	// nPixelTime: how long each pixel of the picture lasts, in 0.1 ns
	// nCutoff: 0 averages what each pixel of the signal covers; else a
	// low-pass filter that halves the signal's level at this many kHz
	void Initialize (unsigned nColumns, unsigned nPixelTime, unsigned nCutoff);

	// One line of the picture, SCREEN_WIDTH pixels, to nColumns pixels;
	// black outside the picture
	void Line (const TScreenPixel *pIn, TScreenPixel *pOut);

	static const unsigned MaxColumns = 720;

	// The same filter as weights for the GPU's scaler (four
	// source pixels in eight positions, the weights of one position 8 apart), for a framebuffer with one pixel per
	// pixel of the picture
	static const unsigned GPUFilterSize = 32;
	static void GetGPUFilter (unsigned nPixelTime, unsigned nCutoff, int *pFilter);

private:
	static const unsigned MaxTaps = 16;
	static const int One = 128;		// the sum of a column's weights

	struct TColumn
	{
		short nFirst;			// first pixel of the picture used
		short nTaps;
		int nSum;			// of the weights: less than One at the picture's ends
		short Weight[MaxTaps];
	};

	unsigned m_nColumns;
	TColumn m_Columns[MaxColumns];
	unsigned short m_Run[SCREEN_WIDTH];	// equal pixels from this one on
};

#endif
