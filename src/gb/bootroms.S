/*
 * SameBoy's open-source boot ROMs, built into the kernel (the game is read
 * from the SD card). Paths are passed in by the Makefile.
 */

	.section .rodata.bootroms, "a"

	.macro bootrom name, file
	.balign 4
	.global g_\name\()BootData
g_\name\()BootData:
	.incbin "\file"
g_\name\()BootDataEnd:
	.balign 4
	.global g_\name\()BootSize
g_\name\()BootSize:
	.word g_\name\()BootDataEnd - g_\name\()BootData
	.endm

	bootrom DMG, DMG_BOOT
	bootrom CGB, CGB_BOOT
	bootrom SGB, SGB_BOOT
	bootrom AGB, AGB_BOOT
