//
// seriallog.h - the log's way to the serial port, without holding up frames
//
// CSerialDevice without interrupts waits for every character: at 115200
// baud a log line of 100 characters takes about 9 ms, which on top of a
// frame's work misses the display's vertical sync. Once Defer() is called
// (the game is running), text waits in a buffer instead and Poll(), once a
// frame, sends a few characters, no more than the UART's FIFO takes at once.
// A panic sends the rest before the kernel halts.
//
#ifndef _seriallog_h
#define _seriallog_h

#include <circle/device.h>
#include <circle/serial.h>
#include <circle/spinlock.h>
#include <circle/types.h>

class CSerialLog : public CDevice
{
public:
	CSerialLog (CSerialDevice *pSerial);

	int Write (const void *pBuffer, size_t nCount) override;

	// From now on Write() buffers and Poll() sends
	void Defer (void)	{ m_bDefer = TRUE; }

	// Call once a frame: sends up to PollChars characters
	void Poll (void);

	// For CLogger::RegisterPanicHandler(): sends everything buffered
	static void PanicHandler (void);

private:
	// Sends up to nMax characters from the buffer (spin lock held)
	void Send (unsigned nMax);

private:
	CSerialDevice *m_pSerial;
	volatile boolean m_bDefer;
	CSpinLock m_SpinLock;		// Write() may come from an interrupt

	// 16-byte FIFO; a line feed goes out as CR LF
	static const unsigned PollChars = 12;
	static const unsigned BufferSize = 4096;
	char m_Buffer[BufferSize];
	unsigned m_nIn;
	unsigned m_nOut;

	static CSerialLog *s_pThis;
};

#endif
