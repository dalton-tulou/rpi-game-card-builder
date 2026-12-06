//
// crc32.c - zlib-compatible CRC-32 for libgambatte (see include/zlib.h)
//
#include "zlib.h"

unsigned long crc32 (unsigned long crc, const unsigned char *buf, unsigned len)
{
	static unsigned long Table[256];
	if (Table[1] == 0)
	{
		for (unsigned n = 0; n < 256; n++)
		{
			unsigned long c = n;
			for (int k = 0; k < 8; k++)
			{
				c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
			}
			Table[n] = c;
		}
	}

	if (buf == 0)
	{
		return 0;
	}
	crc = ~crc & 0xFFFFFFFFUL;
	while (len--)
	{
		crc = Table[(crc ^ *buf++) & 0xFF] ^ (crc >> 8);
	}
	return ~crc & 0xFFFFFFFFUL;
}
