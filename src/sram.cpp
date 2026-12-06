//
// sram.cpp
//
#include "sram.h"
#include "emulator.h"
#include <circle/logger.h>
#include <circle/util.h>
#include <fatfs/ff.h>
#include <stdlib.h>
#include <stdio.h>

static const char FromSRAM[] = "sram";

#define SAVE_DIR		"SD:/saves"
#define SLOT_MAGIC		0x53504253	// "SBPS"
#define CHECK_INTERVAL		30		// frames between change checks
#define STABLE_CHECKS		2		// unchanged checks before writing

struct TSlotHeader
{
	u32 nMagic;
	u32 nSeq;
	u32 nSize;
	u32 nCRC;
};

CSRAM::CSRAM (void)
:	m_pGB (nullptr),
	m_bEnabled (FALSE),
	m_nBatterySize (0),
	m_nSlotSize (0),
	m_pBuffer (nullptr),
	m_pShadow (nullptr),
	m_nCartRAMSize (0),
	m_nSeq (0),
	m_nNextSlot (0),
	m_nFrames (0),
	m_bDirty (FALSE),
	m_nStableChecks (0)
{
	m_FileName[0] = '\0';
}

CSRAM::~CSRAM (void)
{
	free (m_pBuffer);
	free (m_pShadow);
}

// Cartridge RAM, for change detection (gambatte memory area 3)
static u8 *GetCartRAM (gambatte::GB *pGB, size_t *pSize)
{
	unsigned char *pData = nullptr;
	int nLength = 0;
	if (!pGB->getMemoryArea (3, &pData, &nLength) || nLength < 0)
	{
		nLength = 0;
	}
	*pSize = nLength;
	return pData;
}

boolean CSRAM::Initialize (CEmulator *pEmulator)
{
	m_pGB = pEmulator->GetCore ();

	int nSize = m_pGB->saveSavedataLength (false);
	if (nSize <= 0)
	{
		CLogger::Get ()->Write (FromSRAM, LogNotice, "Cartridge has no battery-backed RAM");
		return TRUE;
	}
	m_nBatterySize = nSize;
	m_nSlotSize = (sizeof (TSlotHeader) + m_nBatterySize + 511) & ~511u;

	u8 *pCartRAM = GetCartRAM (m_pGB, &m_nCartRAMSize);
	m_pBuffer = (u8 *) calloc (1, m_nSlotSize);
	m_pShadow = (u8 *) malloc (m_nCartRAMSize > 0 ? m_nCartRAMSize : 1);
	if (m_pBuffer == nullptr || m_pShadow == nullptr)
	{
		CLogger::Get ()->Write (FromSRAM, LogError, "Out of memory");
		return FALSE;
	}

	// File name: sanitised header title + ROM CRC, so different games (or
	// revisions) never share a save.
	char Title[17];
	strcpy (Title, pEmulator->GetTitle ());
	for (char *p = Title; *p != '\0'; p++)
	{
		char c = *p;
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
		{
			*p = '_';
		}
	}
	snprintf (m_FileName, sizeof m_FileName, SAVE_DIR "/%s-%08lX.sav",
		  Title[0] != '\0' ? Title : "game", (unsigned long) pEmulator->GetROMCRC ());

	FRESULT Result = f_mkdir (SAVE_DIR);
	if (Result != FR_OK && Result != FR_EXIST)
	{
		CLogger::Get ()->Write (FromSRAM, LogError, "Cannot create %s (%d)", SAVE_DIR, Result);
		return FALSE;
	}

	m_bEnabled = TRUE;

	if (!Load ())
	{
		CLogger::Get ()->Write (FromSRAM, LogNotice, "No save in %s, starting fresh", m_FileName);
	}

	memcpy (m_pShadow, pCartRAM, m_nCartRAMSize);

	return TRUE;
}

void CSRAM::Tick (void)
{
	if (!m_bEnabled || ++m_nFrames < CHECK_INTERVAL)
	{
		return;
	}
	m_nFrames = 0;

	size_t nSize;
	u8 *pCartRAM = GetCartRAM (m_pGB, &nSize);
	if (nSize != m_nCartRAMSize)
	{
		return;
	}

	if (memcmp (pCartRAM, m_pShadow, nSize) != 0)
	{
		memcpy (m_pShadow, pCartRAM, nSize);
		m_bDirty = TRUE;
		m_nStableChecks = 0;
		return;
	}

	if (m_bDirty && ++m_nStableChecks >= STABLE_CHECKS)
	{
		if (Save ())
		{
			m_bDirty = FALSE;
		}
		m_nStableChecks = 0;
	}
}

boolean CSRAM::Load (void)
{
	FIL File;
	if (f_open (&File, m_FileName, FA_READ) != FR_OK)
	{
		return FALSE;
	}

	// Pick the valid slot with the highest sequence number.
	int nBestSlot = -1;
	u32 nBestSeq = 0;
	for (unsigned nSlot = 0; nSlot < 2; nSlot++)
	{
		u32 nSeq;
		if (ReadSlot (&File, nSlot, &nSeq) && (nBestSlot < 0 || (s32) (nSeq - nBestSeq) > 0))
		{
			nBestSlot = nSlot;
			nBestSeq = nSeq;
		}
	}

	boolean bLoaded = FALSE;
	if (nBestSlot >= 0 && ReadSlot (&File, nBestSlot, &nBestSeq))
	{
		m_pGB->loadSavedata ((const char *) m_pBuffer + sizeof (TSlotHeader), false);
		m_nSeq = nBestSeq;
		m_nNextSlot = nBestSlot ^ 1;
		bLoaded = TRUE;

		CLogger::Get ()->Write (FromSRAM, LogNotice, "Loaded %s (slot %d, #%u)",
					m_FileName, nBestSlot, nBestSeq);
	}
	else
	{
		CLogger::Get ()->Write (FromSRAM, LogWarning, "%s has no valid slot", m_FileName);
	}

	f_close (&File);
	return bLoaded;
}

boolean CSRAM::ReadSlot (void *pFile, unsigned nSlot, u32 *pSeq)
{
	FIL *pFIL = (FIL *) pFile;
	UINT nRead;
	if (   f_lseek (pFIL, nSlot * m_nSlotSize) != FR_OK
	    || f_read (pFIL, m_pBuffer, m_nSlotSize, &nRead) != FR_OK
	    || nRead < sizeof (TSlotHeader) + m_nBatterySize)
	{
		return FALSE;
	}

	const TSlotHeader *pHeader = (const TSlotHeader *) m_pBuffer;
	if (   pHeader->nMagic != SLOT_MAGIC
	    || pHeader->nSize != m_nBatterySize
	    || pHeader->nCRC != CRC32 (m_pBuffer + sizeof (TSlotHeader), m_nBatterySize))
	{
		return FALSE;
	}

	*pSeq = pHeader->nSeq;
	return TRUE;
}

boolean CSRAM::Save (void)
{
	memset (m_pBuffer, 0, m_nSlotSize);
	u8 *pData = m_pBuffer + sizeof (TSlotHeader);
	m_pGB->saveSavedata ((char *) pData, false);

	TSlotHeader *pHeader = (TSlotHeader *) m_pBuffer;
	pHeader->nMagic = SLOT_MAGIC;
	pHeader->nSeq = m_nSeq + 1;
	pHeader->nSize = m_nBatterySize;
	pHeader->nCRC = CRC32 (pData, m_nBatterySize);

	FIL File;
	FRESULT Result = f_open (&File, m_FileName, FA_WRITE | FA_OPEN_ALWAYS);
	if (Result != FR_OK)
	{
		CLogger::Get ()->Write (FromSRAM, LogError, "Cannot open %s (%d)", m_FileName, Result);
		return FALSE;
	}

	// Pre-size the file to both slots on first use.
	if (f_size (&File) < 2 * m_nSlotSize)
	{
		Result = f_lseek (&File, 2 * m_nSlotSize);
		if (Result != FR_OK || f_tell (&File) != 2 * m_nSlotSize)
		{
			CLogger::Get ()->Write (FromSRAM, LogError, "Cannot allocate %s (%d)", m_FileName, Result);
			f_close (&File);
			return FALSE;
		}
	}

	UINT nWritten = 0;
	Result = f_lseek (&File, m_nNextSlot * m_nSlotSize);
	if (Result == FR_OK)
	{
		Result = f_write (&File, m_pBuffer, m_nSlotSize, &nWritten);
	}
	if (Result == FR_OK)
	{
		Result = f_sync (&File);
	}
	f_close (&File);

	if (Result != FR_OK || nWritten != m_nSlotSize)
	{
		CLogger::Get ()->Write (FromSRAM, LogError, "Write to %s failed (%d)", m_FileName, Result);
		return FALSE;
	}

	CLogger::Get ()->Write (FromSRAM, LogNotice, "Saved slot %u (#%u)", m_nNextSlot, m_nSeq + 1);
	m_nSeq++;
	m_nNextSlot ^= 1;
	return TRUE;
}

u32 CSRAM::CRC32 (const u8 *pData, size_t nLength)
{
	u32 nCRC = 0xFFFFFFFF;
	while (nLength--)
	{
		nCRC ^= *pData++;
		for (unsigned i = 0; i < 8; i++)
		{
			nCRC = (nCRC >> 1) ^ (0xEDB88320 & -(nCRC & 1));
		}
	}
	return ~nCRC;
}
