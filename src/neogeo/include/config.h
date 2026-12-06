/*
 * config.h - GnGeo build configuration for bare-metal Raspberry Pi 1 (Circle)
 * Replaces the autoconf-generated header.
 */
#ifndef _GNGEO_PI_CONFIG_H
#define _GNGEO_PI_CONFIG_H

#define PACKAGE		"gngeo"
#define VERSION		"0.8.5-pi"

#define EMBEDDED_FS	1
#define ROOTPATH	"SD:/neogeo/"
#define DATA_DIRECTORY	ROOTPATH

#define PROCESSOR_ARM	1
#define USE_CYCLONE	1
#define USE_DRZ80	1

#define HAVE_STDINT_H	1
#define HAVE_STDLIB_H	1
#define HAVE_STRING_H	1
#define HAVE_STRINGS_H	1
#define HAVE_MEMSET	1
#define HAVE_STRCHR	1
#define HAVE_STRSTR	1
#define HAVE_STRTOUL	1
#define HAVE_FLOOR	1
#define HAVE_POW	1
/* no HAVE_LIBZ / HAVE_MMAP: zip members are inflated with stb_zlib */

#endif
