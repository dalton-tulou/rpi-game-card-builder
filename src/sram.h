//
// sram.h - battery-backed cartridge RAM persisted on the SD card
//
// The save file holds two slots, each with a sequence number and CRC32.
// Writes alternate between the slots, so losing power in the middle of a
// write leaves the previous save intact. The file is pre-sized on creation,
// so later writes never change the FAT allocation.
//
#ifndef _sram_h
#define _sram_h

#include <circle/types.h>
class CEmulator;
namespace gambatte { class GB; }

class CSRAM
{
public:
	CSRAM (void);
	~CSRAM (void);

	// Loads the newest valid save into the core, if any.
	boolean Initialize (CEmulator *pEmulator);

	// Call once per frame. Detects SRAM changes and writes them out once the
	// game has stopped writing for about a second.
	void Tick (void);

private:
	boolean Load (void);
	boolean Save (void);
	boolean ReadSlot (void *pFile, unsigned nSlot, u32 *pSeq);

	static u32 CRC32 (const u8 *pData, size_t nLength);

private:
	gambatte::GB *m_pGB;
	boolean m_bEnabled;

	char m_FileName[64];
	size_t m_nBatterySize;		// battery RAM and clock, as gambatte saves them
	size_t m_nSlotSize;		// header + data, rounded up to 512

	u8 *m_pBuffer;			// slot image (header + battery data)
	u8 *m_pShadow;			// cart RAM as of the last check
	size_t m_nCartRAMSize;

	u32 m_nSeq;			// sequence number of the newest slot
	unsigned m_nNextSlot;

	unsigned m_nFrames;
	boolean m_bDirty;
	unsigned m_nStableChecks;
};

#endif
