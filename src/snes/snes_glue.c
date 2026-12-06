/*
 * snes_glue.c - Snes9x 2002 set up for the Circle frontend
 *
 * Takes the place of the core's libretro/libretro.c: the same settings and
 * buffers, without the libretro API. Sound is mixed at the frontend's
 * rate, so it needs no resampling.
 */
#include "snes_pi.h"

#include <stdlib.h>
#include <string.h>

#include "snes9x.h"
#include "memmap.h"
#include "cpuexec.h"
#include "srtc.h"
#include "apu.h"
#include "ppu.h"
#include "snapshot.h"
#include "soundux.h"
#include "cheats.h"
#include "display.h"
#include "gfx.h"

/* Used by the core (memmap.c, snes9x.h) */
bool8 ROMAPUEnabled = 0;
bool overclock_cycles = false;
int one_c, slow_one_c, two_c;

static uint32 s_Pad;
static const uint16_t *s_pScreen;

/* The core reads the ROM (and save states) through these, from memory */
static memstream_t *s_pStream;
unsigned char *s9x_stream_buffer = NULL;
unsigned long long s9x_stream_buffer_size = 0;

void S9xSetStreamBuffer (unsigned char *buffer, unsigned long long size)
{
	s9x_stream_buffer = buffer;
	s9x_stream_buffer_size = size;
}

static int s_open (const char *fname, const char *mode)
{
	unsigned writing = mode != NULL && strcmp (mode, "wb") == 0;
	s_pStream = memstream_open ((uint8_t *) s9x_stream_buffer, (uint64_t) s9x_stream_buffer_size, writing);
	return TRUE;
}
static int s_read (void *p, int l)	{ return memstream_read (s_pStream, p, l); }
static int s_write (void *p, int l)	{ return memstream_write (s_pStream, p, l); }
static void s_close (void)		{ memstream_close (s_pStream); s_pStream = NULL; }

int  (*statef_open) (const char *fname, const char *mode) = s_open;
int  (*statef_read) (void *p, int l) = s_read;
int  (*statef_write) (void *p, int l) = s_write;
void (*statef_close) (void) = s_close;

int snes_pi_init (int sample_rate)
{
	const int safety = 128;

	/* As libretro.c's snes_init() */
	memset (&Settings, 0, sizeof Settings);
	Settings.JoystickEnabled = FALSE;
	Settings.SoundPlaybackRate = sample_rate;
	Settings.Stereo = TRUE;
	Settings.SoundBufferSize = 0;
	Settings.CyclesPercentage = 100;
	Settings.DisableSoundEcho = FALSE;
	Settings.APUEnabled = FALSE;
	Settings.H_Max = SNES_CYCLES_PER_SCANLINE;
	Settings.SkipFrames = AUTO_FRAMERATE;
	Settings.Shutdown = Settings.ShutdownMaster = TRUE;
	Settings.FrameTimePAL = 20000;
	Settings.FrameTimeNTSC = 16667;
	Settings.FrameTime = Settings.FrameTimeNTSC;
	Settings.DisableSampleCaching = FALSE;
	Settings.DisableMasterVolume = FALSE;
	Settings.Mouse = FALSE;
	Settings.SuperScope = FALSE;
	Settings.MultiPlayer5 = FALSE;
	Settings.ControllerOption = 0;
	Settings.ForceTransparency = FALSE;
	Settings.Transparency = TRUE;
	Settings.SixteenBit = TRUE;
	Settings.SupportHiRes = FALSE;
	Settings.AutoSaveDelay = 30;
	Settings.ApplyCheats = FALSE;
	Settings.TurboMode = FALSE;
	Settings.TurboSkipFrames = 15;
	Settings.SoundSync = FALSE;
#ifdef ASM_SPC700
	Settings.asmspc700 = TRUE;
#endif
	Settings.SpeedHacks = TRUE;
	Settings.HBlankStart = (256 * Settings.H_Max) / SNES_HCOUNTER_MAX;
	Settings.InterpolatedSound = TRUE;
	CPU.Flags = 0;

	if (!MemoryInit () || !S9xInitAPU ())
	{
		return 0;
	}
	if (!S9xInitSound () || !S9xGraphicsInit ())
	{
		return 0;
	}

	/* The renderer relies on these sizes and on GFX.Delta (tile16_t.h) */
	GFX.Pitch = 2048;
	GFX.Screen_buffer = (uint8 *) calloc (1, 2048 * 512 * 2 * 2 + safety);
	GFX.ZBuffer_buffer = (uint8 *) calloc (1, GFX.Pitch * 512 * sizeof (uint16) + safety);
	GFX.SubZBuffer_buffer = (uint8 *) calloc (1, GFX.Pitch * 512 * sizeof (uint16) + safety);
	if (GFX.Screen_buffer == NULL || GFX.ZBuffer_buffer == NULL || GFX.SubZBuffer_buffer == NULL)
	{
		return 0;
	}
	GFX.Screen = GFX.Screen_buffer + safety;
	GFX.SubScreen = GFX.Screen + 2048 * 512 * 2;
	GFX.ZBuffer = GFX.ZBuffer_buffer + safety;
	GFX.SubZBuffer = GFX.SubZBuffer_buffer + safety;
	GFX.Delta = 1048576;	/* (GFX.SubScreen - GFX.Screen) >> 1 */

	s_pScreen = (const uint16_t *) GFX.Screen;
	return 1;
}

int snes_pi_load (const uint8_t *data, unsigned size)
{
	S9xSetStreamBuffer ((unsigned char *) data, size);
	if (!LoadROM ())
	{
		return 0;
	}

	S9xReset ();
	CPU.APU_APUExecuting = Settings.APUEnabled = 1;
	Settings.SixteenBitSound = TRUE;
	so.stereo = Settings.Stereo;
	S9xSetPlaybackRate (Settings.SoundPlaybackRate);
	S9xSetSoundMute (FALSE);
	return 1;
}

const char *snes_pi_get_name (void)
{
	return Memory.ROMName;
}

int snes_pi_is_pal (void)
{
	return Settings.PAL ? 1 : 0;
}

void snes_pi_run_frame (unsigned pad, int draw)
{
	s_Pad = pad;
	IPPU.RenderThisFrame = draw ? TRUE : FALSE;
	S9xMainLoop ();
}

void snes_pi_render_audio (int16_t *samples, int frames)
{
	S9xMixSamples (samples, frames * 2);
}

const uint16_t *snes_pi_get_screen (int *pitch_pixels)
{
	*pitch_pixels = GFX_PITCH / 2;
	return s_pScreen;
}

uint8_t *snes_pi_get_sram (unsigned *size)
{
	unsigned n = Memory.SRAMSize ? (1u << (Memory.SRAMSize + 3)) * 128 : 0;
	*size = n > 0x20000 ? 0x20000 : n;
	return Memory.SRAM;
}

/* Called by the core */

uint32 S9xReadJoypad (int which1)
{
	return which1 == 0 ? s_Pad : 0;
}

bool8 S9xDeinitUpdate (int width, int height)
{
	/* Centre a 239-line picture in the 224 lines shown */
	int top = height > SNES_PI_SCREEN_HEIGHT ? (height - SNES_PI_SCREEN_HEIGHT) / 2 : 0;
	s_pScreen = (const uint16_t *) (GFX.Screen + top * GFX_PITCH);
	return TRUE;
}

void S9xGenerateSound (void) { }
bool8 S9xContinueUpdate (int width, int height) { return TRUE; }
void S9xLoadSDD1Data (void) { }
bool8 S9xReadMousePosition (int which1_0_to_1, int *x, int *y, uint32 *buttons) { return FALSE; }
bool8 S9xReadSuperScopePosition (int *x, int *y, uint32 *buttons) { return FALSE; }
bool JustifierOffscreen (void) { return false; }
void S9xToggleSoundChannel (int channel) { }
void S9xExit (void) { abort (); }
void S9xMessage (int a, int b, const char *msg) { }
