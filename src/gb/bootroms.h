//
// bootroms.h - boot ROMs linked into the kernel by bootroms.S
//
#ifndef _gb_bootroms_h
#define _gb_bootroms_h

#include <stdint.h>

extern "C"
{
	extern const uint8_t  g_DMGBootData[];
	extern const uint32_t g_DMGBootSize;
	extern const uint8_t  g_CGBBootData[];
	extern const uint32_t g_CGBBootSize;
	extern const uint8_t  g_SGBBootData[];
	extern const uint32_t g_SGBBootSize;
	extern const uint8_t  g_AGBBootData[];
	extern const uint32_t g_AGBBootSize;
}

#endif
