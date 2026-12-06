/* Minimal SDL 1.2 type shim for GnGeo on Circle */
#ifndef _SDL_types_h
#define _SDL_types_h
#include <stdint.h>
typedef uint8_t  Uint8;
typedef int8_t   Sint8;
typedef uint16_t Uint16;
typedef int16_t  Sint16;
typedef unsigned int Uint32;	/* GnGeo expects unsigned int, not long */
typedef int Sint32;
typedef uint64_t Uint64;
typedef int64_t  Sint64;
#endif
