//
// zlib.h - stands in for zlib in libgambatte, which only needs crc32()
// (zip support, its other use, is not built)
//
#ifndef _gb_zlib_h
#define _gb_zlib_h

#ifdef __cplusplus
extern "C" {
#endif

unsigned long crc32 (unsigned long crc, const unsigned char *buf, unsigned len);

#ifdef __cplusplus
}
#endif

#endif
