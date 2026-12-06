/*
 * zlib.h - stand-in for GnGeo on Circle. Zip members are inflated with
 * stb_zlib (HAVE_LIBZ is not defined); only uncompress() for .gno sprite
 * caches and the gzFile type for the (unused) save state code remain.
 */
#ifndef _GNGEO_PI_ZLIB_H
#define _GNGEO_PI_ZLIB_H

#include <stdio.h>

typedef unsigned long uLongf;
typedef unsigned long uLong;
typedef unsigned char Bytef;
typedef FILE *gzFile;

#define Z_OK		0
#define Z_DATA_ERROR	(-3)
#define MAX_WBITS	15

int uncompress (Bytef *dest, uLongf *destLen, const Bytef *source, uLong sourceLen);
static inline uLong compressBound (uLong n) { return n + (n >> 12) + (n >> 14) + (n >> 25) + 13; }

#define gzopen(path, mode)	fopen (path, mode)
#define gzclose(f)		fclose (f)
#define gzread(f, buf, len)	((int) fread (buf, 1, len, f))
#define gzwrite(f, buf, len)	((int) fwrite (buf, 1, len, f))
#define gzseek(f, off, wh)	fseek (f, off, wh)
#define gzsetparams(f, l, s)	0

#endif
