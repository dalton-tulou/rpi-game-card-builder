/*
 * neo_glue.c - runs GnGeo's core one frame at a time for the Circle frontend
 *
 * Replaces GnGeo's emu.c (main loop, SDL events, menus) and main.c. The
 * frame, reset and patch code below is adapted from emu.c, GnGeo 0.8.5
 * (C) 2001 Peponas Mathieu, GPL v2 or later.
 *
 * File layout on the SD card (see neo_pi.h):
 *   SD:/neogeo/config.txt      "game = <file>"; without it, game.zip
 *   SD:/neogeo/<game>.zip      the game, a non-merged MAME-style set
 *   SD:/neogeo/neogeo.zip      the BIOS
 *   SD:/neogeo/gngeo_data.zip  GnGeo's driver database
 *   SD:/neogeo/save/           NVRAM and memory card (created on demand)
 */
#include <config.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "emu.h"
#include "memory.h"
#include "conf.h"
#include "roms.h"
#include "resfile.h"
#include "unzip.h"
#include "pd4990a.h"
#include "timer.h"
#include "video.h"
#include "screen.h"
#include "state.h"
#include "frame_skip.h"
#include "ym2610/2610intf.h"
#include "ym2610/ym2610.h"
#include "stb_zlib.h"
#include "gnutil.h"

#include "neo_pi.h"

void cf_cache_conf (void);
void save_nvram (char *name);
void save_memcard (char *name);

/* Globals that lived in emu.c and sound.c */
int frame;
int nb_interlace = 256;
int current_line;
Uint16 play_buffer[16384];

static int fc;
static int last_line;
static char game_name[32];

/* ------------------------------------------------------------------------
 * From emu.c
 * ------------------------------------------------------------------------ */

void setup_misc_patch (char *name)
{
	if (!strcmp (name, "ssideki"))
	{
		WRITE_WORD_ROM (&memory.rom.cpu_m68k.p[0x2240], 0x4e71);
	}

	if (!strcmp (name, "mslugx"))
	{
		/* patch out protection checks */
		int i;
		Uint8 *RAM = memory.rom.cpu_m68k.p;
		for (i = 0; i < memory.rom.cpu_m68k.size; i += 2)
		{
			if ((READ_WORD_ROM (&RAM[i + 0]) == 0x0243)
			    && (READ_WORD_ROM (&RAM[i + 2]) == 0x0001)	/* andi.w  #$1, D3 */
			    && (READ_WORD_ROM (&RAM[i + 4]) == 0x6600))	/* bne xxxx */
			{
				WRITE_WORD_ROM (&RAM[i + 4], 0x4e71);
				WRITE_WORD_ROM (&RAM[i + 6], 0x4e71);
			}
		}

		WRITE_WORD_ROM (&RAM[0x3bdc], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3bde], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3be0], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3c0c], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3c0e], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3c10], 0x4e71);

		WRITE_WORD_ROM (&RAM[0x3c36], 0x4e71);
		WRITE_WORD_ROM (&RAM[0x3c38], 0x4e71);
	}
}

void neogeo_reset (void)
{
	sram_lock = 0;
	sound_code = 0;
	pending_command = 0;
	result_code = 0;
	if (memory.rom.cpu_m68k.size > 0x100000)
		cpu_68k_bankswitch (0x100000);
	else
		cpu_68k_bankswitch (0);
	cpu_68k_reset ();
}

void init_neo (void)
{
	neogeo_init_save_state ();
	cpu_68k_init ();
	pd4990a_init ();

	/* The sound CPU and YM2610 always run: games wait for the Z80. */
	cpu_z80_init ();
	YM2610_sh_start ();

	neogeo_reset ();
}

static void frame_counter (void)
{
	pd4990a_addretrace ();
	if (!(memory.vid.irq2control & 0x8))
	{
		if (fc >= neogeo_frame_counter_speed)
		{
			fc = 0;
			neogeo_frame_counter++;
		}
		fc++;
	}
}

static void update_screen (int draw)
{
	if (memory.vid.irq2control & 0x40)
		memory.vid.irq2start = (memory.vid.irq2pos + 3) / 0x180; /* ridhero gives 0x17d */
	else
		memory.vid.irq2start = 1000;

	if (draw)
	{
		if (last_line < 21)
		{
			/* no IRQ2 while the beam was in the visible area:
			 * no need for scanline rendering */
			draw_screen ();
		}
		else
		{
			draw_screen_scanline (last_line - 21, 262, 1);
		}
	}

	last_line = 0;
	frame_counter ();
}

static int update_scanline (int draw)
{
	memory.vid.irq2taken = 0;

	if (memory.vid.irq2control & 0x10)
	{
		if (current_line == memory.vid.irq2start)
		{
			if (memory.vid.irq2control & 0x80)
				memory.vid.irq2start += (memory.vid.irq2pos + 3) / 0x180;
			memory.vid.irq2taken = 1;
		}
	}

	if (memory.vid.irq2taken)
	{
		if (draw)
		{
			if (last_line < 21)
				last_line = 21;
			if (current_line < 20)
				current_line = 20;
			draw_screen_scanline (last_line - 21, current_line - 20, 0);
		}
		last_line = current_line;
	}
	current_line++;
	return memory.vid.irq2taken;
}

void neo_pi_run_frame (int draw)
{
	static const Uint32 cpu_68k_timeslice = 200000;		/* 12 MHz / 60 */
	static const Uint32 cpu_68k_timeslice_scanline = 200000 / 264;
	static const Uint32 cpu_z80_timeslice = 73333;		/* 4.4 MHz / 60 */
	static Uint32 tm_cycle;
	int i;

	Uint32 z80_slice = cpu_z80_timeslice / nb_interlace;
	for (i = 0; i < nb_interlace; i++)
	{
		cpu_z80_run (z80_slice);
		my_timer ();
	}

	if (conf.raster)
	{
		current_line = 0;
		for (i = 0; i < 264; i++)
		{
			tm_cycle = cpu_68k_run (cpu_68k_timeslice_scanline - tm_cycle);
			if (update_scanline (draw))
				cpu_68k_interrupt (2);
		}
		tm_cycle = cpu_68k_run (cpu_68k_timeslice_scanline - tm_cycle);
		update_screen (draw);
	}
	else
	{
		tm_cycle = cpu_68k_run (cpu_68k_timeslice - tm_cycle);
		frame_counter ();
		if (draw)
			draw_screen ();
	}

	/* Watchdog reset after ~0.13 s (7.8 frames) */
	memory.watchdog++;
	if (memory.watchdog > 7)
	{
		printf ("Watchdog reset\n");
		cpu_68k_reset ();
	}

	cpu_68k_interrupt (1);
	frame++;
}

void neo_pi_render_audio (Sint16 *samples, int frames)
{
	YM2610Update_stream (frames);
	memcpy (samples, play_buffer, frames * 2 * sizeof (Sint16));
}

/* ------------------------------------------------------------------------
 * Fixed zip names (called from the patched roms.c)
 * ------------------------------------------------------------------------ */

static char game_zip[256];	/* the game's zip, full path */

PKZIP *neo_pi_open_rom_zip (const char *rom_path, const char *name)
{
	char path[256];

	/* The game itself always comes from the configured zip */
	if (strcmp (name, game_name) == 0)
	{
		return gn_open_zip (game_zip);
	}

	/* A parent set (e.g. mslug.zip for a clone), if there is one. A
	 * non-merged clone set has all its files in the game's zip, which
	 * then stands in for the parent. */
	snprintf (path, sizeof path, "%s/%s.zip", rom_path, name);
	PKZIP *pz = gn_open_zip (path);
	if (pz == NULL)
	{
		pz = gn_open_zip (game_zip);
	}
	return pz;
}

/* ------------------------------------------------------------------------
 * Driver detection: which entry of gngeo_data.zip is the game's zip?
 * ------------------------------------------------------------------------ */

static Uint32 le16 (const Uint8 *p) { return p[0] | (p[1] << 8); }
static Uint32 le32 (const Uint8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((Uint32) p[3] << 24); }

static Uint8 *read_file (const char *path, size_t *size)
{
	FILE *f = fopen (path, "rb");
	if (f == NULL)
	{
		return NULL;
	}
	setvbuf (f, NULL, _IONBF, 0);	/* one read straight into p, not 1 KB at a time */
	fseek (f, 0, SEEK_END);
	long n = ftell (f);
	fseek (f, 0, SEEK_SET);
	Uint8 *p = n > 0 ? malloc (n) : NULL;
	if (p != NULL && fread (p, 1, n, f) != (size_t) n)
	{
		free (p);
		p = NULL;
	}
	fclose (f);
	*size = n;
	return p;
}

/* Reads a zip's central directory into memory. Returns its entry count. */
static int read_central_dir (FILE *f, Uint8 **dir, size_t *dir_size)
{
	Uint8 tail[22 + 0x10000];
	if (fseek (f, 0, SEEK_END) != 0)
	{
		return -1;
	}
	long size = ftell (f);
	long n = size < (long) sizeof tail ? size : (long) sizeof tail;
	fseek (f, size - n, SEEK_SET);
	if (fread (tail, 1, n, f) != (size_t) n)
	{
		return -1;
	}

	for (long i = n - 22; i >= 0; i--)
	{
		if (le32 (tail + i) == 0x06054b50)	/* end of central directory */
		{
			int entries = le16 (tail + i + 10);
			*dir_size = le32 (tail + i + 12);
			Uint32 offset = le32 (tail + i + 16);
			*dir = malloc (*dir_size);
			if (*dir == NULL)
			{
				return -1;
			}
			fseek (f, offset, SEEK_SET);
			if (fread (*dir, 1, *dir_size, f) != *dir_size)
			{
				free (*dir);
				return -1;
			}
			return entries;
		}
	}
	return -1;
}

static int has_crc (const Uint32 *crcs, int n, Uint32 crc)
{
	for (int i = 0; i < n; i++)
	{
		if (crcs[i] == crc)
		{
			return 1;
		}
	}
	return 0;
}

/* Parses a .drv file (see res_load_drv() in resfile.c) */
static int parse_drv (const Uint8 *p, size_t size, ROM_DEF *drv)
{
	size_t pos = 0;
#define NEED(n) if (pos + (n) > size) return 0
	NEED (32 + 32 + 128 + 4 + 40 + 4);
	memcpy (drv->name, p, 32);	drv->name[31] = 0;	pos += 32;
	memcpy (drv->parent, p + pos, 32); drv->parent[31] = 0;	pos += 32;
	memcpy (drv->longname, p + pos, 128); drv->longname[127] = 0; pos += 128;
	drv->year = le32 (p + pos);	pos += 4;
	for (int i = 0; i < 10; i++, pos += 4)
		drv->romsize[i] = le32 (p + pos);
	drv->nb_romfile = le32 (p + pos); pos += 4;
	if (drv->nb_romfile > 32)
		return 0;
	for (Uint32 i = 0; i < drv->nb_romfile; i++)
	{
		NEED (32 + 1 + 16);
		memcpy (drv->rom[i].filename, p + pos, 32); pos += 32;
		drv->rom[i].region = p[pos++];
		drv->rom[i].src = le32 (p + pos);	pos += 4;
		drv->rom[i].dest = le32 (p + pos);	pos += 4;
		drv->rom[i].size = le32 (p + pos);	pos += 4;
		drv->rom[i].crc = le32 (p + pos);	pos += 4;
	}
#undef NEED
	return 1;
}

/* Region numbers of BIOS files, which live in neogeo.zip, not the game */
static int is_bios_region (int region)
{
	return region == REGION_MAIN_CPU_BIOS || region == REGION_AUDIO_CPU_BIOS
	    || region == REGION_FIXED_LAYER_BIOS;
}

static int detect_driver (char *name, size_t name_size, char *longname, size_t longname_size,
			  char *error, int error_size)
{
	/* CRCs of everything in the game's zip */
	FILE *f = fopen (game_zip, "rb");
	if (f == NULL)
	{
		snprintf (error, error_size, "Cannot open %s", game_zip);
		return 0;
	}
	Uint8 *dir;
	size_t dir_size;
	int entries = read_central_dir (f, &dir, &dir_size);
	fclose (f);
	if (entries <= 0)
	{
		snprintf (error, error_size, "%s is not a zip file", game_zip);
		return 0;
	}
	Uint32 *crcs = malloc (entries * sizeof (Uint32));
	int ncrc = 0;
	for (size_t pos = 0; pos + 46 <= dir_size && ncrc < entries; )
	{
		if (le32 (dir + pos) != 0x02014b50)
			break;
		crcs[ncrc++] = le32 (dir + pos + 16);
		pos += 46 + le16 (dir + pos + 28) + le16 (dir + pos + 30) + le16 (dir + pos + 32);
	}
	free (dir);

	/* Every driver in gngeo_data.zip, scored by how many of its game ROMs
	 * the game's zip holds. A complete match wins; among those, the one with the
	 * most files (a clone set also contains most of its parent's files). */
	size_t data_size;
	Uint8 *data = read_file (CF_STR (cf_get_item_by_name ("datafile")), &data_size);
	if (data == NULL)
	{
		snprintf (error, error_size, "Cannot read %s", CF_STR (cf_get_item_by_name ("datafile")));
		free (crcs);
		return 0;
	}

	int best_score = -1;
	ROM_DEF *drv = malloc (sizeof (ROM_DEF));
	Uint8 *drvbuf = malloc (4096);
	size_t pos = 0;
	/* Local headers are walked in order: they start at offset 0 */
	while (pos + 30 <= data_size && le32 (data + pos) == 0x04034b50)
	{
		int method = le16 (data + pos + 8);
		Uint32 csize = le32 (data + pos + 18);
		Uint32 usize = le32 (data + pos + 22);
		int fname_len = le16 (data + pos + 26);
		int extra_len = le16 (data + pos + 28);
		const char *fname = (const char *) data + pos + 30;
		const Uint8 *body = data + pos + 30 + fname_len + extra_len;
		pos += 30 + fname_len + extra_len + csize;

		if (fname_len < 9 || strncmp (fname, "rom/", 4) != 0
		    || strncmp (fname + fname_len - 4, ".drv", 4) != 0 || usize > 4096)
			continue;

		int got;
		if (method == 0)
		{
			memcpy (drvbuf, body, usize);
			got = usize;
		}
		else
		{
			zbuf *z = stbi_zlib_create_zbuf ((const char *) body, NULL, csize);
			got = stbi_zlib_decode_noheader_stream (z, (char *) drvbuf, usize);
			free (z->cbuf);
			free (z);
		}
		if (got != (int) usize || !parse_drv (drvbuf, usize, drv))
			continue;

		int total = 0, found = 0;
		for (Uint32 i = 0; i < drv->nb_romfile; i++)
		{
			if (is_bios_region (drv->rom[i].region))
				continue;
			total++;
			found += has_crc (crcs, ncrc, drv->rom[i].crc);
		}
		if (total == 0 || found < total)
			continue;
		if (total > best_score)
		{
			best_score = total;
			snprintf (name, name_size, "%s", drv->name);
			snprintf (longname, longname_size, "%s", drv->longname);
		}
	}

	free (drvbuf);
	free (drv);
	free (data);
	if (best_score <= 0)
		snprintf (error, error_size, "%s matches no driver in gngeo_data.zip "
			  "(it needs a complete, non-merged set of a game GnGeo knows)", game_zip);
	free (crcs);
	return best_score > 0;
}

/* ------------------------------------------------------------------------
 * Start-up
 * ------------------------------------------------------------------------ */

/* Diagnostics: reads the game's zip in 1 MB pieces, for the card's raw speed
 * in the log (make ... NEO_PI_READ_TEST=1) */
#ifndef NEO_PI_READ_TEST
#define NEO_PI_READ_TEST 0
#endif
static void read_test (const char *path)
{
	FILE *f = fopen (path, "rb");
	char *buf = malloc (1 << 20);
	if (f == NULL || buf == NULL)
	{
		if (f) fclose (f);
		free (buf);
		return;
	}
	setvbuf (f, NULL, _IONBF, 0);	/* 1 MB reads, not 1 KB through a buffer */
	Uint32 t = SDL_GetTicks ();
	size_t n, total = 0;
	Uint32 hash = 2166136261u;	/* FNV-1a, with NEO_PI_READ_TEST=2: checks the data */
	while ((n = fread (buf, 1, 1 << 20, f)) > 0)
	{
		if (NEO_PI_READ_TEST == 2)
			for (size_t i = 0; i < n; i++)
				hash = (hash ^ (Uint8) buf[i]) * 16777619u;
		total += n;
	}
	t = SDL_GetTicks () - t;
	fclose (f);
	free (buf);
	neo_pi_log ("Read test: %u KB in %u ms (%u KB/s), hash %08x", (unsigned) (total >> 10), (unsigned) t,
		    t ? (unsigned) ((Uint64) total * 1000 / 1024 / t) : 0, (unsigned) hash);
}

const char *neo_pi_init (int sample_rate, const char *game_zip_path, char *error, int error_size)
{
	static char longname[128];

	snprintf (game_zip, sizeof game_zip, "%s", game_zip_path);

	cf_init ();
	strcpy (CF_STR (cf_get_item_by_name ("rompath")), NEO_PI_DIR);
	strcpy (CF_STR (cf_get_item_by_name ("biospath")), NEO_PI_DIR);
	strcpy (CF_STR (cf_get_item_by_name ("datafile")), NEO_PI_DIR "/gngeo_data.zip");
	CF_VAL (cf_get_item_by_name ("samplerate")) = sample_rate;
	CF_BOOL (cf_get_item_by_name ("sound")) = GN_TRUE;
	CF_BOOL (cf_get_item_by_name ("autoframeskip")) = GN_FALSE;
	cf_cache_conf ();

	if (NEO_PI_READ_TEST)
		read_test (game_zip);

	Uint32 t0 = SDL_GetTicks ();
	if (!detect_driver (game_name, sizeof game_name, longname, sizeof longname, error, error_size))
	{
		return NULL;
	}
	Uint32 t1 = SDL_GetTicks ();
	neo_pi_log ("Found driver %s in %u ms", game_name, (unsigned) (t1 - t0));

	/* The 352x256 RGB565 surface the core draws into */
	buffer = SDL_CreateRGBSurface (SDL_SWSURFACE, 352, 256, 16, 0xF800, 0x7E0, 0x1F, 0);
	visible_area.x = 24;
	visible_area.y = 16;
	visible_area.w = NEO_PI_SCREEN_WIDTH;
	visible_area.h = NEO_PI_SCREEN_HEIGHT;

	mkdir (NEO_PI_DIR "/save", 0777);

	if (!init_game (game_name))
	{
		extern char gnerror[];
		snprintf (error, error_size, "Cannot load %s: %s", game_name, gnerror);
		return NULL;
	}
	neo_pi_log ("Game set up in %u ms (ROM reading included)", (unsigned) (SDL_GetTicks () - t1));

	return longname;
}

const Uint16 *neo_pi_get_screen (int *pitch_pixels)
{
	*pitch_pixels = buffer->pitch / 2;
	return (const Uint16 *) buffer->pixels + visible_area.y * (buffer->pitch / 2) + visible_area.x;
}

void neo_pi_set_input (unsigned p1, unsigned start, unsigned coin)
{
	memory.intern_p1 = ~p1;
	memory.intern_p2 = 0xFF;
	memory.intern_start = 0x8F & ~start;
	memory.intern_coin = 0x7 & ~coin;
}

/* NVRAM (MVS backup RAM) and the memory card, as GnGeo saves them */
const Uint8 *neo_pi_get_nvram (unsigned *size)	{ *size = 0x10000; return memory.sram; }
const Uint8 *neo_pi_get_memcard (unsigned *size)	{ *size = 0x800; return memory.memcard; }
void neo_pi_save_nvram (void)	{ save_nvram (conf.game); }
void neo_pi_save_memcard (void)	{ save_memcard (conf.game); }
