//
// config.h - the Game Boy settings file, SD:/gb/config.txt
//
//   # comment
//   rom = tetris.gb       ROM file in SD:/gb/ (or a full path, SD:/...)
//   system = auto         auto, dmg, cgb, sgb or gba
//   palette = auto        DMG game on cgb/gba: boot ROM palette combo
//
#ifndef _gb_config_h
#define _gb_config_h

#include <circle/types.h>

#define GB_DIR			"SD:/gb"
#define GB_CONFIG_FILE		GB_DIR "/config.txt"

class CGBConfig
{
public:
	enum TSystem
	{
		SystemAuto,		// CGB if the game supports it, else DMG
		SystemDMG,
		SystemCGB,
		SystemSGB,
		SystemGBA		// CGB in a Game Boy Advance
	};

public:
	CGBConfig (void);

	// FALSE (with the reason in pError) if the file is missing or wrong
	boolean Load (char *pError, unsigned nErrorSize);

	const char *GetROMPath (void) const	{ return m_ROMPath; }
	TSystem GetSystem (void) const		{ return m_System; }
	const char *GetPalette (void) const	{ return m_Palette; }

	static const char *GetSystemName (TSystem System);

private:
	char m_ROMPath[128];
	TSystem m_System;
	char m_Palette[32];
};

#endif
