//
// profiler.h - statistical PC sampler (build with PROFILE=1)
//
// A system timer channel raises an FIQ at a fixed rate. The handler reads the
// interrupted PC and counts it in a histogram over the kernel's code. FIQs
// preempt IRQ handlers, so time spent in USB, sound and timer interrupts is
// sampled too. The histogram is written to the SD card as text and turned
// into a per-function report on the host by tools/profile-report.ts.
//
#ifndef _profiler_h
#define _profiler_h

#include <circle/interrupt.h>
#include <circle/types.h>
#include <fatfs/ff.h>

class CProfiler
{
public:
	CProfiler (CInterruptSystem *pInterrupt);
	~CProfiler (void);

	boolean Start (unsigned nRateHz);
	void Stop (void);

	boolean IsRunning (void) const	{ return m_bRunning; }
	unsigned GetSamples (void) const { return m_nSamples; }

	// Writes "# ..." header lines from pHeader, then "<hex address> <count>"
	// for every sampled instruction.
	boolean Write (const char *pFileName, const char *pHeader);

private:
	static void FIQHandler (void *pParam);

private:
	CInterruptSystem *m_pInterrupt;
	u32 *m_pCounts;			// one counter per 4-byte instruction
	uintptr m_nTextStart;
	uintptr m_nTextEnd;
	unsigned m_nInterval;		// in system timer ticks (1 MHz)
	volatile unsigned m_nSamples;
	volatile unsigned m_nOutside;	// PC outside the kernel's code
	volatile boolean m_bRunning;
};

#endif
