/*
 * md_pi.h - interface between the Circle frontend (C++) and PicoDrive (C)
 */
#ifndef _md_pi_h
#define _md_pi_h

#include <stdint.h>

#define MD_PI_DIR		"SD:/md"
#define MD_PI_CONFIG		MD_PI_DIR "/config.txt"		/* rom = <file>, pad = 3 or 6 */
#define MD_PI_SAVE_DIR		MD_PI_DIR "/save"

/* The picture as the frontend shows it. The 256-pixel mode is stretched to
 * 320, as both fill the same width on a TV; PAL games with 240 lines lose 8
 * at the top and at the bottom. */
#define MD_PI_SCREEN_WIDTH	320
#define MD_PI_SCREEN_HEIGHT	224

/* Controller bits, as PicoDrive reads them (PicoIn.pad: MXYZ SACB RLDU) */
#define MD_PI_UP		0x0001
#define MD_PI_DOWN		0x0002
#define MD_PI_LEFT		0x0004
#define MD_PI_RIGHT		0x0008
#define MD_PI_B			0x0010
#define MD_PI_C			0x0020
#define MD_PI_A			0x0040
#define MD_PI_START		0x0080
#define MD_PI_Z			0x0100
#define MD_PI_Y			0x0200
#define MD_PI_X			0x0400
#define MD_PI_MODE		0x0800

#ifdef __cplusplus
extern "C" {
#endif

/* Sets up the emulator, with sound at sample_rate. Returns 0 if memory
 * runs out. */
int md_pi_init (int sample_rate);

/* Loads a ROM image (plain or interleaved .smd) from memory and starts the
 * console with a 3- or 6-button pad. PicoDrive keeps its own copy, so data
 * may be freed afterwards. Returns NULL, or why the game cannot run. */
const char *md_pi_load (const uint8_t *data, unsigned size, int six_buttons);

/* The game's name in its header (trimmed) and whether the console runs as a
 * PAL (50 Hz) one: only for games without a US or Japanese version in them */
const char *md_pi_get_name (void);
int md_pi_is_pal (void);

/* Emulates one frame; draw = 0 skips rendering. Its sound goes to
 * md_pi_put_samples(). */
void md_pi_run_frame (unsigned pad, int draw);

/* RGB565 picture, MD_PI_SCREEN_WIDTH x MD_PI_SCREEN_HEIGHT */
const uint16_t *md_pi_get_screen (int *pitch_pixels);

/* Battery-backed cartridge RAM or EEPROM; size 0 if there can be none.
 * PicoDrive provides RAM for games that do not declare any, too. */
uint8_t *md_pi_get_sram (unsigned *size);

/* Provided by the frontend: interleaved stereo samples, and log text */
void md_pi_put_samples (const int16_t *samples, int frames);
void md_pi_log (const char *text);

#ifdef __cplusplus
}
#endif

#endif
