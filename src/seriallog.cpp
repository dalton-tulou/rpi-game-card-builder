//
// seriallog.cpp
//
#include "seriallog.h"
#include <assert.h>

CSerialLog *CSerialLog::s_pThis = nullptr;

CSerialLog::CSerialLog (CSerialDevice *pSerial)
:	m_pSerial (pSerial),
	m_bDefer (FALSE),
	m_nIn (0),
	m_nOut (0)
{
	assert (s_pThis == nullptr);
	s_pThis = this;
}

int CSerialLog::Write (const void *pBuffer, size_t nCount)
{
	if (!m_bDefer)
	{
		return m_pSerial->Write (pBuffer, nCount);
	}

	const char *p = (const char *) pBuffer;
	m_SpinLock.Acquire ();
	for (size_t i = 0; i < nCount; i++)
	{
		unsigned nNext = (m_nIn + 1) % BufferSize;
		if (nNext == m_nOut)
		{
			// Full: make room the slow way (rare, a burst of lines)
			Send (PollChars);
		}
		m_Buffer[m_nIn] = p[i];
		m_nIn = nNext;
	}
	m_SpinLock.Release ();

	return (int) nCount;
}

void CSerialLog::Poll (void)
{
	if (m_nIn == m_nOut)
	{
		return;
	}
	m_SpinLock.Acquire ();
	Send (PollChars);
	m_SpinLock.Release ();
}

void CSerialLog::Send (unsigned nMax)
{
	char Chunk[PollChars];
	unsigned n = 0;
	while (n < nMax && n < PollChars && m_nOut != m_nIn)
	{
		Chunk[n++] = m_Buffer[m_nOut];
		m_nOut = (m_nOut + 1) % BufferSize;
	}
	if (n > 0)
	{
		m_pSerial->Write (Chunk, n);
	}
}

void CSerialLog::PanicHandler (void)
{
	CSerialLog *pThis = s_pThis;
	if (pThis == nullptr)
	{
		return;
	}
	// The kernel halts next: no lock, no interrupts to wait for
	while (pThis->m_nOut != pThis->m_nIn)
	{
		pThis->Send (PollChars);
	}
}
