/*
 * SDL.h - the small part of SDL 1.2 that GnGeo's emulation core uses
 * (software surfaces, rectangles, ticks), implemented in sdl_shim.c.
 * Audio, events, joysticks and windows are handled by the Circle frontend.
 */
#ifndef _SDL_h
#define _SDL_h

#include <stdio.h>
#include "SDL_types.h"
#include "SDL_endian.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SDL_SWSURFACE	0
#define SDL_HWSURFACE	1
#define SDL_INIT_AUDIO	0x10

typedef struct SDL_Rect {
	Sint16 x, y;
	Uint16 w, h;
} SDL_Rect;

typedef struct SDL_PixelFormat {
	Uint8 BitsPerPixel;
	Uint8 BytesPerPixel;
	Uint32 Rmask, Gmask, Bmask, Amask;
} SDL_PixelFormat;

typedef struct SDL_Surface {
	Uint32 flags;
	SDL_PixelFormat *format;
	int w, h;
	Uint16 pitch;
	void *pixels;
	SDL_Rect clip_rect;
	int owns_pixels;
	SDL_PixelFormat fmt;
} SDL_Surface;

typedef struct SDL_RWops SDL_RWops;
typedef struct _SDL_Joystick SDL_Joystick;

typedef struct SDL_AudioSpec {
	int freq;
	Uint16 format;
	Uint8 channels;
	Uint16 samples;
	void (*callback) (void *userdata, Uint8 *stream, int len);
	void *userdata;
} SDL_AudioSpec;
#define AUDIO_S16	0x8010
#define AUDIO_S16LSB	0x8010
#define AUDIO_S16MSB	0x9010

/* Only used to size GnGeo's key[] table */
enum { SDLK_LAST = 323 };

SDL_Surface *SDL_CreateRGBSurface (Uint32 flags, int width, int height, int depth,
				   Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
SDL_Surface *SDL_CreateRGBSurfaceFrom (void *pixels, int width, int height, int depth, int pitch,
				       Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
void SDL_FreeSurface (SDL_Surface *surface);
int SDL_FillRect (SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color);
int SDL_BlitSurface (SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
int SDL_SetClipRect (SDL_Surface *surface, const SDL_Rect *rect);
static inline int SDL_LockSurface (SDL_Surface *s) { (void) s; return 0; }
static inline void SDL_UnlockSurface (SDL_Surface *s) { (void) s; }

Uint32 SDL_GetTicks (void);
void SDL_Delay (Uint32 ms);
static inline const char *SDL_GetError (void) { return "unsupported"; }

/* No-ops: sound is pulled by the frontend (YM2610Update_stream) */
static inline void SDL_LockAudio (void) {}
static inline void SDL_UnlockAudio (void) {}

#ifdef __cplusplus
}
#endif

#endif
