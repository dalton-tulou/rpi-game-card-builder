/*
 * sdl_shim.c - the parts of SDL 1.2 and of GnGeo's own frontend (menus,
 * progress bar, screen, .gno files) that its emulation core links against.
 * Rendering goes to a plain 16-bit software surface that the Circle frontend
 * copies to the framebuffer; everything interactive is a no-op.
 */
#include "SDL.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "stb_zlib.h"
#include "zlib.h"

/* Provided by the C++ frontend (neogeo.cpp) */
extern unsigned neo_pi_get_ticks_ms (void);
extern void neo_pi_delay_us (unsigned us);

/* ------------------------------------------------------------------------
 * Surfaces (16 bpp only; that is all GnGeo's core uses)
 * ------------------------------------------------------------------------ */

static SDL_Surface *new_surface (void *pixels, int w, int h, int depth, int pitch,
				 Uint32 rm, Uint32 gm, Uint32 bm, Uint32 am)
{
	SDL_Surface *s = calloc (1, sizeof *s);
	if (s == NULL)
	{
		return NULL;
	}
	s->format = &s->fmt;
	s->fmt.BitsPerPixel = depth;
	s->fmt.BytesPerPixel = (depth + 7) / 8;
	s->fmt.Rmask = rm;
	s->fmt.Gmask = gm;
	s->fmt.Bmask = bm;
	s->fmt.Amask = am;
	s->w = w;
	s->h = h;
	s->pitch = pitch;
	s->clip_rect.w = w;
	s->clip_rect.h = h;
	if (pixels == NULL)
	{
		pixels = calloc (1, (size_t) pitch * h);
		if (pixels == NULL)
		{
			free (s);
			return NULL;
		}
		s->owns_pixels = 1;
	}
	s->pixels = pixels;
	return s;
}

SDL_Surface *SDL_CreateRGBSurface (Uint32 flags, int width, int height, int depth,
				   Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	int bpp = (depth + 7) / 8;
	return new_surface (NULL, width, height, depth, (width * bpp + 3) & ~3,
			    Rmask, Gmask, Bmask, Amask);
}

SDL_Surface *SDL_CreateRGBSurfaceFrom (void *pixels, int width, int height, int depth, int pitch,
				       Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{
	return new_surface (pixels, width, height, depth, pitch, Rmask, Gmask, Bmask, Amask);
}

void SDL_FreeSurface (SDL_Surface *s)
{
	if (s == NULL)
	{
		return;
	}
	if (s->owns_pixels)
	{
		free (s->pixels);
	}
	free (s);
}

/* Intersects *r with the surface's clip rectangle; FALSE if empty */
static int clip (const SDL_Surface *s, const SDL_Rect *in, int *x0, int *y0, int *x1, int *y1)
{
	int cx0 = s->clip_rect.x, cy0 = s->clip_rect.y;
	int cx1 = cx0 + s->clip_rect.w, cy1 = cy0 + s->clip_rect.h;
	int rx0 = in ? in->x : 0, ry0 = in ? in->y : 0;
	int rx1 = in ? rx0 + in->w : s->w, ry1 = in ? ry0 + in->h : s->h;

	*x0 = rx0 > cx0 ? rx0 : cx0;
	*y0 = ry0 > cy0 ? ry0 : cy0;
	*x1 = rx1 < cx1 ? rx1 : cx1;
	*y1 = ry1 < cy1 ? ry1 : cy1;
	return *x0 < *x1 && *y0 < *y1;
}

int SDL_FillRect (SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color)
{
	int x0, y0, x1, y1;
	if (dst == NULL || dst->fmt.BytesPerPixel != 2 || !clip (dst, dstrect, &x0, &y0, &x1, &y1))
	{
		return 0;
	}

	Uint32 c2 = (color & 0xFFFF) | (color << 16);
	for (int y = y0; y < y1; y++)
	{
		Uint16 *p = (Uint16 *) ((Uint8 *) dst->pixels + y * dst->pitch) + x0;
		int n = x1 - x0;
		if (((uintptr_t) p & 2) && n > 0)
		{
			*p++ = (Uint16) color;
			n--;
		}
		Uint32 *p32 = (Uint32 *) p;
		for (; n >= 2; n -= 2)
		{
			*p32++ = c2;
		}
		if (n)
		{
			*(Uint16 *) p32 = (Uint16) color;
		}
	}
	return 0;
}

int SDL_BlitSurface (SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect)
{
	if (src == NULL || dst == NULL || src->fmt.BytesPerPixel != 2 || dst->fmt.BytesPerPixel != 2)
	{
		return -1;
	}
	int sx = srcrect ? srcrect->x : 0, sy = srcrect ? srcrect->y : 0;
	int w = srcrect ? srcrect->w : src->w, h = srcrect ? srcrect->h : src->h;
	int dx = dstrect ? dstrect->x : 0, dy = dstrect ? dstrect->y : 0;
	if (dx + w > dst->w) w = dst->w - dx;
	if (dy + h > dst->h) h = dst->h - dy;
	for (int y = 0; y < h; y++)
	{
		memcpy ((Uint8 *) dst->pixels + (dy + y) * dst->pitch + dx * 2,
			(Uint8 *) src->pixels + (sy + y) * src->pitch + sx * 2, w * 2);
	}
	return 0;
}

int SDL_SetClipRect (SDL_Surface *s, const SDL_Rect *rect)
{
	if (s == NULL)
	{
		return 0;
	}
	if (rect == NULL)
	{
		s->clip_rect.x = s->clip_rect.y = 0;
		s->clip_rect.w = s->w;
		s->clip_rect.h = s->h;
	}
	else
	{
		s->clip_rect = *rect;
	}
	return 1;
}

/* Text overlays (messages, FPS counter) are not drawn */
void SDL_textout (SDL_Surface *dest, int x, int y, const char *string) {}

/* Skin images from gngeo_data.zip are only used by the menus */
SDL_RWops *SDL_RWFromMem (void *mem, int size) { return NULL; }
SDL_Surface *SDL_LoadBMP_RW (SDL_RWops *src, int freesrc) { return NULL; }
void SDL_FreeRW (SDL_RWops *area) {}
unsigned char *stbi_load_from_memory (const unsigned char *buffer, int len, int *x, int *y,
				      int *comp, int req_comp) { return NULL; }

/* ------------------------------------------------------------------------
 * Time
 * ------------------------------------------------------------------------ */

Uint32 SDL_GetTicks (void)
{
	return neo_pi_get_ticks_ms ();
}

void SDL_Delay (Uint32 ms)
{
	neo_pi_delay_us (ms * 1000);
}

int usleep (unsigned us)
{
	neo_pi_delay_us (us);
	return 0;
}

/* ------------------------------------------------------------------------
 * C library bits newlib does not have here
 * ------------------------------------------------------------------------ */

char *basename (const char *path)
{
	const char *p = strrchr (path, '/');
	return (char *) (p ? p + 1 : path);
}

/* zlib-format buffer (2-byte header, raw deflate), as used by .gno files */
int uncompress (Bytef *dest, uLongf *destLen, const Bytef *source, uLong sourceLen)
{
	if (sourceLen < 2)
	{
		return Z_DATA_ERROR;
	}
	zbuf *z = stbi_zlib_create_zbuf ((const char *) source + 2, NULL, sourceLen - 2);
	if (z == NULL)
	{
		return Z_DATA_ERROR;
	}
	int n = stbi_zlib_decode_noheader_stream (z, (char *) dest, *destLen);
	free (z->cbuf);
	free (z);
	if (n < 0)
	{
		return Z_DATA_ERROR;
	}
	*destLen = n;
	return Z_OK;
}

/* ------------------------------------------------------------------------
 * GnGeo frontend functions referenced by the core
 * ------------------------------------------------------------------------ */

/* Load timing for the log: GnGeo reports progress while it reads the ROMs */
static Uint32 pbar_start, pbar_pos;
void gn_init_pbar (char *desc, int size) { pbar_start = SDL_GetTicks (); pbar_pos = 0; }
void gn_update_pbar (int pos) { pbar_pos = pos; }
void gn_terminate_pbar (void)
{
	Uint32 ms = SDL_GetTicks () - pbar_start;
	neo_pi_log ("Read %u KB of ROMs in %u ms (%u KB/s)", (unsigned) (pbar_pos >> 10), (unsigned) ms,
		    ms ? (unsigned) ((Uint64) pbar_pos * 1000 / 1024 / ms) : 0);
}
void gn_popup_error (char *name, char *fmt, ...) {}

int screen_reinit (void) { return 1; }
void screen_update (void) {}
void sdl_set_title (char *name) {}

/* Only .zip sets are supported */
int dr_open_gno (char *filename) { return 0; }
char *dr_gno_romname (char *filename) { return NULL; }
