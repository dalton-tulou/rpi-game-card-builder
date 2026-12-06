//
// profiler.cpp
//
// Compiled with -mgeneral-regs-only (see Makefile): the FIQ stub does not
// save the VFP registers on a Raspberry Pi 1, so the handler must not use them.
//
#include "profiler.h"
#include <circle/bcm2835.h>
#include <circle/bcm2835int.h>
#include <circle/memio.h>
#include <circle/memorymap.h>
#include <circle/synchronize.h>
#include <circle/logger.h>
#include <circle/util.h>
#include <stdio.h>

extern "C" char _etext[];	// end of code, from circle.ld

static const char FromProfiler[] = "profile";

// System timer channel 1 is free: the GPU uses 0 and 2, CTimer uses 3.
#define PROFILE_TIMER_MATCH	(1 << 1)

CProfiler::CProfiler (CInterruptSystem *pInterrupt)
:	m_pInterrupt (pInterrupt),
	m_pCounts (nullptr),
	m_nTextStart (MEM_KERNEL_START),
	m_nTextEnd ((uintptr) _etext),
	m_nInterval (0),
	m_nSamples (0),
	m_nOutside (0),
	m_bRunning (FALSE)
{
}

CProfiler::~CProfiler (void)
{
	Stop ();
	delete [] m_pCounts;
}

boolean CProfiler::Start (unsigned nRateHz)
{
	unsigned nWords = (m_nTextEnd - m_nTextStart) / 4;
	m_pCounts = new u32[nWords];
	if (m_pCounts == nullptr)
	{
		return FALSE;
	}
	memset (m_pCounts, 0, nWords * sizeof (u32));

	m_nInterval = 1000000 / nRateHz;
	m_bRunning = TRUE;

	m_pInterrupt->ConnectFIQ (ARM_FIQ_TIMER1, FIQHandler, this);
	write32 (ARM_SYSTIMER_C1, read32 (ARM_SYSTIMER_CLO) + m_nInterval);
	write32 (ARM_SYSTIMER_CS, PROFILE_TIMER_MATCH);
	EnableFIQs ();

	CLogger::Get ()->Write (FromProfiler, LogNotice, "Sampling at %u Hz, code 0x%X-0x%X",
				nRateHz, m_nTextStart, m_nTextEnd);
	return TRUE;
}

void CProfiler::Stop (void)
{
	if (!m_bRunning)
	{
		return;
	}

	m_bRunning = FALSE;
	m_pInterrupt->DisconnectFIQ ();
	write32 (ARM_SYSTIMER_CS, PROFILE_TIMER_MATCH);
}

void CProfiler::FIQHandler (void *pParam)
{
	CProfiler *pThis = (CProfiler *) pParam;

	// FIQStub pushes {r0-r3, r12, lr} first thing on the FIQ stack, and lr
	// is the interrupted PC: it sits in the top word of the stack.
	uintptr nPC = *(volatile u32 *) (MEM_FIQ_STACK - 4);

	if (nPC >= pThis->m_nTextStart && nPC < pThis->m_nTextEnd)
	{
		pThis->m_pCounts[(nPC - pThis->m_nTextStart) / 4]++;
	}
	else
	{
		pThis->m_nOutside++;
	}
	pThis->m_nSamples++;

	write32 (ARM_SYSTIMER_C1, read32 (ARM_SYSTIMER_CLO) + pThis->m_nInterval);
	write32 (ARM_SYSTIMER_CS, PROFILE_TIMER_MATCH);

	// The write above is posted: without this read the FIQ line is still
	// high when the handler returns, and every sample was taken twice.
	read32 (ARM_SYSTIMER_CS);
}

boolean CProfiler::Write (const char *pFileName, const char *pHeader)
{
	FIL File;
	if (f_open (&File, pFileName, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
	{
		CLogger::Get ()->Write (FromProfiler, LogError, "Cannot create %s", pFileName);
		return FALSE;
	}

	static char Buffer[4096];
	unsigned nLength = snprintf (Buffer, sizeof Buffer,
				     "%s# samples %u\n# outside %u\n# interval_us %u\n# text 0x%x 0x%x\n",
				     pHeader, m_nSamples, m_nOutside, m_nInterval,
				     (unsigned) m_nTextStart, (unsigned) m_nTextEnd);

	boolean bOK = TRUE;
	unsigned nWords = (m_nTextEnd - m_nTextStart) / 4;
	for (unsigned i = 0; i <= nWords && bOK; i++)
	{
		if (i == nWords || nLength > sizeof Buffer - 32)
		{
			UINT nWritten;
			bOK = f_write (&File, Buffer, nLength, &nWritten) == FR_OK && nWritten == nLength;
			nLength = 0;
		}
		if (i < nWords && m_pCounts[i] != 0)
		{
			nLength += snprintf (Buffer + nLength, sizeof Buffer - nLength, "%x %u\n",
					     (unsigned) (m_nTextStart + i * 4), (unsigned) m_pCounts[i]);
		}
	}

	if (f_close (&File) != FR_OK)
	{
		bOK = FALSE;
	}

	CLogger::Get ()->Write (FromProfiler, bOK ? LogNotice : LogError, "%s %s (%u samples)",
				bOK ? "Wrote" : "Failed to write", pFileName, m_nSamples);
	return bOK;
}
