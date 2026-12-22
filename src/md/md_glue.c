/*
 * md_glue.c - PicoDrive set up for the Circle frontend
 *
 * Takes the place of the core's platform/libretro/libretro.c, for Mega
 * Drive cartridges only: no Mega-CD, 32X or Master System.
 */
#include "md_pi.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <pico/pico_int.h>

/* PicoDrive draws 224-line pictures from line 8 on, 240-line ones from 0 */
#define BUFFER_HEIGHT	240
#define FIRST_LINE	8

#define MAX_SAMPLE_RATE	48000

/* The largest cartridge RAM is 64 KB, on every other byte; more than this
 * comes from a bad header */
#define MAX_SRAM_SIZE	0x20000

static uint16_t s_Screen[MD_PI_SCREEN_WIDTH * BUFFER_HEIGHT] __attribute__ ((aligned (32)));
static short s_Samples[2 * (MAX_SAMPLE_RATE / 50 + 16)] __attribute__ ((aligned (4)));
static char s_Name[49];

static void write_sound (int bytes)
{
	md_pi_put_samples (PicoIn.sndOut, bytes / 4);
}

int md_pi_init (int sample_rate)
{
	PicoIn.opt = POPT_EN_STEREO | POPT_EN_FM | POPT_EN_PSG | POPT_EN_Z80
		   | POPT_ACC_SPRITES | POPT_DIS_32C_BORDER | POPT_EN_SOFTSCALE;
	PicoIn.filter = 1;		/* smooth 256 to 320 pixels */
	PicoIn.sndRate = sample_rate <= MAX_SAMPLE_RATE ? sample_rate : MAX_SAMPLE_RATE;
	PicoIn.autoRgnOrder = 0x184;	/* US, Europe, Japan */
	PicoInit ();
	return 1;
}

/* The header of a plain image is at 0x100; .smd files start with a 512-byte
 * header and hold odd and even bytes in separate 8 KB halves */
static void read_header (const uint8_t *data, unsigned size, char *header, unsigned len)
{
	unsigned i;
	memset (header, 0, len);
	if (size < 0x4200)
	{
		return;
	}
	if ((size & 0x3fff) == 0x200 && memcmp (data + 0x100, "SEGA", 4) != 0)
	{
		const uint8_t *block = data + 0x200;
		for (i = 0; i < len; i++)
		{
			unsigned a = 0x100 + i;
			header[i] = block[(a & 1 ? 0 : 0x2000) + a / 2];
		}
		return;
	}
	memcpy (header, data + 0x100, len);
}

/* The overseas name (0x150), else the domestic one (0x120), with its runs of
 * blanks made single */
static void set_name (const char *header)
{
	static const unsigned offsets[2] = {0x50, 0x20};
	unsigned i, k, n = 0;
	for (k = 0; k < 2 && n == 0; k++)
	{
		for (i = 0; i < 48; i++)
		{
			char c = header[offsets[k] + i];
			if (c > ' ' && c < 0x7f)
			{
				s_Name[n++] = c;
			}
			else if (n > 0 && s_Name[n - 1] != ' ')
			{
				s_Name[n++] = ' ';
			}
		}
		while (n > 0 && s_Name[n - 1] == ' ')
		{
			n--;
		}
	}
	s_Name[n] = '\0';
}

const char *md_pi_load (const uint8_t *data, unsigned size, int six_buttons)
{
	char header[0x100];
	read_header (data, size, header, sizeof header);
	if (memcmp (header, "SEGA 32X", 8) == 0)
	{
		return "a 32X game, which is not supported";
	}
	if (memcmp (header, "SEGA PICO", 9) == 0)
	{
		return "a Sega Pico game, which is not supported";
	}
	set_name (header);

	/* The name only helps PicoDrive with images that lack a header */
	if (PicoLoadMedia ("game.md", data, size, NULL, NULL, NULL, NULL) != PM_MD_CART)
	{
		return "not a Mega Drive game";
	}

	PicoLoopPrepare ();

	PicoIn.writeSound = write_sound;
	PicoIn.sndOut = s_Samples;
	PsndRerate (0);

	PicoDrawSetOutFormat (PDF_RGB555, 0);	/* RGB565, in fact */
	PicoDrawSetOutBuf (s_Screen, MD_PI_SCREEN_WIDTH * 2);

	PicoSetInputDevice (0, six_buttons ? PICO_INPUT_PAD_6BTN : PICO_INPUT_PAD_3BTN);
	PicoSetInputDevice (1, PICO_INPUT_NOTHING);
	return NULL;
}

const char *md_pi_get_name (void)
{
	return s_Name;
}

int md_pi_is_pal (void)
{
	return Pico.m.pal ? 1 : 0;
}

void md_pi_run_frame (unsigned pad, int draw)
{
	PicoIn.pad[0] = pad;
	PicoIn.skipFrame = draw ? 0 : 1;
	PicoFrame ();
}

const uint16_t *md_pi_get_screen (int *pitch_pixels)
{
	*pitch_pixels = MD_PI_SCREEN_WIDTH;
	return s_Screen + FIRST_LINE * MD_PI_SCREEN_WIDTH;
}

uint8_t *md_pi_get_sram (unsigned *size)
{
	*size = Pico.sv.data == NULL ? 0 : Pico.sv.size < MAX_SRAM_SIZE ? Pico.sv.size : MAX_SRAM_SIZE;
	return Pico.sv.data;
}

/* Called by the core */

void emu_video_mode_change (int start_line, int line_count, int start_col, int col_count)
{
	memset (s_Screen, 0, sizeof s_Screen);
}

void lprintf (const char *fmt, ...)
{
	char text[200];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (text, sizeof text, fmt, ap);
	va_end (ap);
	text[strcspn (text, "\r\n")] = '\0';
	md_pi_log (text);
}

void *plat_mmap (unsigned long addr, size_t size, int need_exec, int is_fixed)
{
	return calloc (1, size);
}

void *plat_mremap (void *ptr, size_t oldsize, size_t newsize)
{
	void *p = realloc (ptr, newsize);
	if (p != NULL && newsize > oldsize)
	{
		memset ((char *) p + oldsize, 0, newsize - oldsize);
	}
	return p;
}

void plat_munmap (void *ptr, size_t size)
{
	free (ptr);
}

/* Not reached without the 32X, the Mega-CD and the recompilers */
void emu_32x_startup (void) { }
void cache_flush_d_inval_i (void *start, void *end) { }
void drc_cmn_init (void) { }
void drc_cmn_cleanup (void) { }
int mp3_get_bitrate (void *f, int size) { return -1; }
void mp3_start_play (void *f, int pos) { }
void mp3_update (s32 *buffer, int length, int stereo) { }
int ogg_get_length (void *f) { return -1; }
void ogg_start_play (void *f, int sample_offset) { }
void ogg_stop_play (void) { }
void ogg_update (s32 *buffer, int length, int stereo) { }
