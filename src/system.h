//
// system.h - which console this kernel emulates (SYSTEM= in the Makefile)
//
#ifndef _system_h
#define _system_h

#ifndef CONFIG_NEOGEO
#define CONFIG_NEOGEO		0
#endif
#ifndef CONFIG_SNES
#define CONFIG_SNES		0
#endif
#ifndef CONFIG_MD
#define CONFIG_MD		0
#endif
#define CONFIG_GB		(!CONFIG_NEOGEO && !CONFIG_SNES && !CONFIG_MD)

#endif
