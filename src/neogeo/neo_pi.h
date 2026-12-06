/*
 * neo_pi.h - interface between the Circle frontend (C++) and GnGeo (C)
 */
#ifndef _neo_pi_h
#define _neo_pi_h

#include <stdint.h>

#define NEO_PI_DIR		"SD:/neogeo"
#define NEO_PI_CONFIG		NEO_PI_DIR "/config.txt"	/* game = <file> */
#define NEO_PI_GAME_ZIP		"game.zip"	/* without a config file */

/* The visible part of GnGeo's 352x256 buffer, as GnGeo shows it */
#define NEO_PI_SCREEN_WIDTH	304
#define NEO_PI_SCREEN_HEIGHT	224

/* Neo Geo controller bits (active high here) */
#define NEO_PI_UP		0x01
#define NEO_PI_DOWN		0x02
#define NEO_PI_LEFT		0x04
#define NEO_PI_RIGHT		0x08
#define NEO_PI_A		0x10
#define NEO_PI_B		0x20
#define NEO_PI_C		0x40
#define NEO_PI_D		0x80
#define NEO_PI_START_P1		0x01	/* start byte */
#define NEO_PI_COIN_P1		0x01	/* coin byte */

#ifdef __cplusplus
extern "C" {
#endif

/* Detects the driver for game_zip (full path), loads it and the BIOS,
 * resets the machine. Returns the game's full name, or NULL with a message
 * in error. */
const char *neo_pi_init (int sample_rate, const char *game_zip, char *error, int error_size);

/* Emulates one 60 Hz frame; draw = 0 skips rendering (frame skip). */
void neo_pi_run_frame (int draw);

/* Renders frames stereo samples (interleaved) of the last frame's sound. */
void neo_pi_render_audio (int16_t *samples, int frames);

/* RGB565 picture, NEO_PI_SCREEN_WIDTH x NEO_PI_SCREEN_HEIGHT */
const uint16_t *neo_pi_get_screen (int *pitch_pixels);

void neo_pi_set_input (unsigned p1, unsigned start, unsigned coin);

const uint8_t *neo_pi_get_nvram (unsigned *size);
const uint8_t *neo_pi_get_memcard (unsigned *size);
void neo_pi_save_nvram (void);
void neo_pi_save_memcard (void);

/* Implemented by the frontend */
unsigned neo_pi_get_ticks_ms (void);
/* A line in the kernel log (printf output is not logged) */
void neo_pi_log (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));
void neo_pi_delay_us (unsigned us);

#ifdef __cplusplus
}
#endif

#endif
