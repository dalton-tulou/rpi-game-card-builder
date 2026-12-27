//
// linefilter.cpp
//
// The game's pixels are steps in a continuous signal. Each pixel of the TV
// signal is that signal after a low-pass filter, at one point in time, so a
// weight is the filter's integral over the time that one pixel lasts.
//
#include "linefilter.h"
#include <math.h>

#define HALF_WIDTH	4		// of the low-pass filter, in pixels of the signal
#define STEPS		64		// of its integral, per pixel of the signal
#define SIGNAL_KHZ	13500

// Integral[i]: of the filter up to -HALF_WIDTH + i/STEPS
static float Integral[2 * HALF_WIDTH * STEPS + 1];
static const int nSteps = 2 * HALF_WIDTH * STEPS;

static void Integrate (unsigned nCutoff)
{
	const float fPi = 3.14159265f;
	Integral[0] = 0;
	for (int i = 0; i < nSteps; i++)
	{
		float t = (i + 0.5f) / STEPS - HALF_WIDTH;	// never 0
		float h;
		if (nCutoff == 0)
		{
			h = -0.5f < t && t < 0.5f ? 1 : 0;
		}
		else
		{
			h =   sinf (2 * fPi * t * nCutoff / SIGNAL_KHZ) / t
			    * (1 + cosf (fPi * t / HALF_WIDTH));	// Hann window
		}
		Integral[i + 1] = Integral[i] + h;
	}
}

// The part of the filter up to t: 0 to 1, or a little outside
static float UpTo (float t)
{
	float f = (t + HALF_WIDTH) * STEPS;
	if (f <= 0)
	{
		return 0;
	}
	if (f >= nSteps)
	{
		return 1;
	}
	int i = (int) f;
	return (Integral[i] + (Integral[i + 1] - Integral[i]) * (f - i)) / Integral[nSteps];
}

void CLineFilter::GetGPUFilter (unsigned nPixelTime, unsigned nCutoff, int *pFilter)
{
	Integrate (nCutoff);
	float fPixel = nPixelTime * (SIGNAL_KHZ / 1e7f);	// in pixels of the signal

	// Eight positions, with four pixels each: their weights are 8 apart
	for (unsigned nPosition = 0; nPosition < 8; nPosition++)
	{
		float Weight[4], fSum = 0;
		for (unsigned i = 0; i < 4; i++)
		{
			float fCentre = (nPosition + 0.5f) / 8 + i - 2;	// in pixels of the picture
			Weight[i] = UpTo ((fCentre + 0.5f) * fPixel) - UpTo ((fCentre - 0.5f) * fPixel);
			fSum += Weight[i];
		}
		// They have to add up to 256, or flat colours would get stripes
		int nRest = 256;
		unsigned nLargest = 0;
		for (unsigned i = 0; i < 4; i++)
		{
			int nWeight = (int) floorf (Weight[i] / fSum * 256 + 0.5f);
			pFilter[nPosition + 8 * i] = nWeight;
			nRest -= nWeight;
			if (Weight[i] > Weight[nLargest])
			{
				nLargest = i;
			}
		}
		int *pLargest = &pFilter[nPosition + 8 * nLargest];
		*pLargest += nRest;
		// 255 is the most that fits. The largest is one of the two in the
		// middle: its neighbours take the rest.
		int nOver = *pLargest - 255;
		if (nOver > 0)
		{
			*pLargest -= nOver;
			pLargest[-8] += nOver / 2;
			pLargest[8] += nOver - nOver / 2;
		}
	}
}

void CLineFilter::Initialize (unsigned nColumns, unsigned nPixelTime, unsigned nCutoff)
{
	m_nColumns = nColumns < MaxColumns ? nColumns : MaxColumns;
	Integrate (nCutoff);
	auto Weight = [] (float t) -> int			// up to t, of One
	{
		return (int) floorf (UpTo (t) * One + 0.5f);
	};

	float fPixel = nPixelTime * (SIGNAL_KHZ / 1e7f);	// in pixels of the signal
	float fLeft = (nColumns - fPixel * SCREEN_WIDTH) / 2;
	for (unsigned x = 0; x < m_nColumns; x++)
	{
		TColumn &rColumn = m_Columns[x];
		float fCentre = x + 0.5f;
		int nFirst = (int) floorf ((fCentre - HALF_WIDTH - fLeft) / fPixel);
		int nLast = (int) floorf ((fCentre + HALF_WIDTH - fLeft) / fPixel);
		if (nFirst < 0)
		{
			nFirst = 0;
		}
		if (nLast > SCREEN_WIDTH - 1)
		{
			nLast = SCREEN_WIDTH - 1;
		}

		rColumn.nFirst = 0;
		rColumn.nTaps = 0;
		rColumn.nSum = 0;
		for (int i = nFirst; i <= nLast && rColumn.nTaps < (int) MaxTaps; i++)
		{
			// Differences of the rounded integral, so that they add up
			int nWeight =   Weight (fLeft + (i + 1) * fPixel - fCentre)
				      - Weight (fLeft + i * fPixel - fCentre);
			if (nWeight == 0 && rColumn.nTaps == 0)
			{
				continue;
			}
			if (rColumn.nTaps == 0)
			{
				rColumn.nFirst = i;
			}
			rColumn.Weight[rColumn.nTaps++] = nWeight;
			rColumn.nSum += nWeight;
		}
		while (rColumn.nTaps > 0 && rColumn.Weight[rColumn.nTaps - 1] == 0)
		{
			rColumn.nTaps--;
		}
	}
}

// Two of the colours share a word, 16 bits each. The bias keeps both sums
// from going below 0 (the filter's weights can), and rounds.
#define BIAS		(12288 + 64)
#define BIAS_BOTH	((unsigned) BIAS << 16 | BIAS)

static inline unsigned Level (unsigned nSum, unsigned nMax)
{
	int nLevel = ((int) (nSum & 0xFFFF) - 12288) >> 7;	// of One
	return nLevel < 0 ? 0 : (unsigned) nLevel > nMax ? nMax : nLevel;
}

void CLineFilter::Line (const TScreenPixel *pIn, TScreenPixel *pOut)
{
	m_Run[SCREEN_WIDTH - 1] = 1;
	for (int i = SCREEN_WIDTH - 2; i >= 0; i--)
	{
		m_Run[i] = pIn[i] == pIn[i + 1] ? m_Run[i + 1] + 1 : 1;
	}

	for (unsigned x = 0; x < m_nColumns; x++)
	{
		const TColumn &rColumn = m_Columns[x];
		const TScreenPixel *p = pIn + rColumn.nFirst;
		int nTaps = rColumn.nTaps;
		if (rColumn.nSum == One && m_Run[rColumn.nFirst] >= nTaps)
		{
			pOut[x] = *p;			// all the same
			continue;
		}

		unsigned nRB = BIAS_BOTH, nG = BIAS;
		for (int i = 0; i < nTaps; i++)
		{
			unsigned nPixel = p[i];
			unsigned nWeight = (unsigned) (int) rColumn.Weight[i];	// wraps as it should
#if SCREEN_DEPTH == 16
			nRB += ((nPixel & 0xF800) << 5 | (nPixel & 0x1F)) * nWeight;
			nG += (nPixel >> 5 & 0x3F) * nWeight;
#else
			nRB += (nPixel & 0xFF00FF) * nWeight;
			nG += (nPixel >> 8 & 0xFF) * nWeight;
#endif
		}
#if SCREEN_DEPTH == 16
		pOut[x] = Level (nRB >> 16, 31) << 11 | Level (nG, 63) << 5 | Level (nRB, 31);
#else
		pOut[x] = 0xFF000000u | Level (nRB >> 16, 255) << 16 | Level (nG, 255) << 8 | Level (nRB, 255);
#endif
	}
}
