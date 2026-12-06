/*
 * snes_pi.h - interface between the Circle frontend (C++) and Snes9x 2002 (C)
 */
#ifndef _snes_pi_h
#define _snes_pi_h

#include <stdint.h>

#define SNES_PI_DIR		"SD:/snes"
#define SNES_PI_CONFIG		SNES_PI_DIR "/config.txt"	/* rom = <file> */
#define SNES_PI_SAVE_DIR	SNES_PI_DIR "/save"

/* The picture as the frontend shows it: 256 wide (Snes9x 2002 renders no
 * hi-res), 224 lines; games with 239 lines lose 7 at the top and 8 at the
 * bottom */
#define SNES_PI_SCREEN_WIDTH	256
#define SNES_PI_SCREEN_HEIGHT	224

/* SNES controller bits, as Snes9x reads them (S9xReadJoypad) */
#define SNES_PI_R		0x0010
#define SNES_PI_L		0x0020
#define SNES_PI_X		0x0040
#define SNES_PI_A		0x0080
#define SNES_PI_RIGHT		0x0100
#define SNES_PI_LEFT		0x0200
#define SNES_PI_DOWN		0x0400
#define SNES_PI_UP		0x0800
#define SNES_PI_START		0x1000
#define SNES_PI_SELECT		0x2000
#define SNES_PI_Y		0x4000
#define SNES_PI_B		0x8000

#ifdef __cplusplus
extern "C" {
#endif

/* Sets up the emulator, mixing sound at sample_rate. Returns 0 if memory
 * runs out. */
int snes_pi_init (int sample_rate);

/* Loads a ROM image (with or without a 512-byte copier header) from memory
 * and resets the console. Snes9x keeps its own copy, so data may be freed
 * afterwards. Returns 0 if the image is no SNES game. */
int snes_pi_load (const uint8_t *data, unsigned size);

/* The game's internal name and whether it is a PAL (50 Hz) game */
const char *snes_pi_get_name (void);
int snes_pi_is_pal (void);

/* Emulates one frame; draw = 0 skips rendering (frame skip). */
void snes_pi_run_frame (unsigned pad, int draw);

/* Mixes frames stereo samples (interleaved) of sound. */
void snes_pi_render_audio (int16_t *samples, int frames);

/* RGB565 picture, SNES_PI_SCREEN_WIDTH x SNES_PI_SCREEN_HEIGHT, valid
 * after the first drawn frame (it can move when a game changes its
 * screen height) */
const uint16_t *snes_pi_get_screen (int *pitch_pixels);

/* Battery-backed cartridge RAM; size 0 if the game has none */
uint8_t *snes_pi_get_sram (unsigned *size);

#ifdef __cplusplus
}
#endif

#endif
