#
# Circle application Makefile. Invoked from the top-level Makefile, which
# runs it in a copy of src/ per Pi model (build/obj/...) and passes SYSTEM,
# STDLIB_DIR (circle-stdlib built for that model), AUDIO, PROFILE,
#   SCALETEST, and
#   SYSTEM=gb:     GAMBATTE_DIR, DMG_BOOT, CGB_BOOT, SGB_BOOT, AGB_BOOT
#   SYSTEM=neogeo: GNGEO_DIR, GNGEO_PATCH
#   SYSTEM=snes:   SNES9X_DIR, SNES9X_ASM (tools/snes9x-asm.ts)
#   SYSTEM=md:     PICODRIVE_DIR
#

include $(STDLIB_DIR)/Config.mk

SYSTEM ?= gb

OBJS = main.o kernel.o seriallog.o video.o audio.o input.o keymapmenu.o linefilter.o
ifeq ($(SYSTEM),neogeo)
OBJS += neogeo/neogeo.o
else ifeq ($(SYSTEM),snes)
OBJS += snes/snes.o
else ifeq ($(SYSTEM),md)
OBJS += md/megadrive.o
else
OBJS += emulator.o sram.o gb/config.o gb/bootroms.o
endif
ifeq ($(PROFILE),1)
OBJS += profiler.o
endif

# Game Boy core (SYSTEM=gb): libgambatte from gambatte-speedrun, the file
# set of its SConstruct without zip support. gb/crc32.c stands in for zlib.
GAMBATTE_SRC  = $(GAMBATTE_DIR)/libgambatte/src
GAMBATTE_CPP  = bitmap_font cpu gambatte initstate interrupter interruptrequester \
		loadres memory newstate sound state_osd_elements statesaver tima video \
		mem/cartridge mem/huc3 mem/memptrs mem/pakinfo mem/rtc mem/sgb mem/time \
		sound/channel1 sound/channel2 sound/channel3 sound/channel4 \
		sound/duty_unit sound/envelope_unit sound/length_counter \
		video/ly_counter video/lyc_irq video/next_m0_time video/ppu \
		video/sprite_mapper file/file
GAMBATTE_OBJS = $(addprefix gambatte/,$(addsuffix .o,$(GAMBATTE_CPP))) gb/crc32.o
ifeq ($(SYSTEM),gb)
OBJS += $(GAMBATTE_OBJS)
endif

# GnGeo core (SYSTEM=neogeo): GnGeo-Pi's file set for Cyclone (68000) and
# DrZ80, without its SDL frontend (menus, screen, events, sound output),
# which neogeo/neo_glue.c and neogeo/sdl_shim.c replace.
GNGEO_SRC  = $(GNGEO_DIR)/gngeo/src
GNGEO_C    = pd4990a video memory resfile timer frame_skip neocrypt conf gnutil \
	     mame_layer neoboot list state transpack cyclone_interf drz80_interf \
	     ym2610/2610intf ym2610/ym2610
GNGEO_PATCHED = roms stb_zlib unzip
GNGEO_ASM  = cyclone/Cyclone drz80/DrZ80 video_arm
GNGEO_OBJS = $(addprefix gngeo/,$(addsuffix .o,$(GNGEO_C) $(GNGEO_ASM) $(GNGEO_PATCHED))) \
	     neogeo/neo_glue.o neogeo/sdl_shim.o
ifeq ($(SYSTEM),neogeo)
OBJS += $(GNGEO_OBJS)
endif

# Snes9x 2002 core (SYSTEM=snes): the file set of its Makefile.common with
# ARM_ASM=1 (the renderer tuned for ARM), in C; snes/snes_glue.c replaces
# its libretro frontend.
SNES9X_SRC  = $(SNES9X_DIR)/src
SNES9X_C    = apu apuaux c4 c4emu cheats cheats2 clip data dsp1 fxemu fxinst globals dma \
	      memmap cpu cpuexec cpuops sa1 sa1cpu sdd1 sdd1emu snapshot soundux spc700 srtc \
	      ppu rops mode7new mode7 mode7add mode7add1_2 mode7sub mode7sub1_2 mode7prio \
	      mode7addprio mode7add1_2prio mode7subprio mode7sub1_2prio gfx16 tile16 tile16add \
	      tile16add1_2 tile16fadd1_2 tile16sub tile16sub1_2 tile16fsub1_2
SNES9X_OBJS = $(addprefix snes9x/,$(addsuffix .o,$(SNES9X_C))) snes9x/memory_stream.o snes/snes_glue.o
ifeq ($(SYSTEM),snes)
OBJS += $(SNES9X_OBJS)
endif

# PicoDrive core (SYSTEM=md): the file set of its common.mak for ARM, with
# all its assembly (Cyclone for the 68000, DrZ80, renderer, memory, YM2612,
# mixer), without the recompilers and their 4 MB buffer (cpu/drc/cmn.c). The Mega-CD, 32X and Master System code
# is linked in but never turned on: PicoDrive does not build without it
# (its NO_32X is broken). md/md_glue.c replaces its libretro frontend.
PICO_C    = $(addprefix pico/,pico cart memory state sek z80if videoport draw2 draw mode4 misc \
	    eeprom patch debug media sms \
	    cd/mcd cd/memory cd/sek cd/cdc cd/cdd cd/cd_image cd/cd_parse cd/gfx cd/gfx_dma \
	    cd/misc cd/pcm cd/megasd \
	    32x/32x 32x/memory 32x/draw 32x/sh2soc 32x/pwm pico/pico pico/memory pico/xpcm \
	    carthw/carthw carthw/eeprom_spi carthw/svp/svp carthw/svp/memory carthw/svp/ssp16 \
	    sound/sound sound/resampler sound/sn76496 sound/ym2612 sound/ym2413 sound/vgm) \
	    cpu/sh2/sh2 cpu/sh2/mame/sh2pico unzip/unzip \
	    $(addprefix zlib/,adler32 compress crc32 deflate gzio inffast inflate inftrees trees zutil)
PICO_ASM  = $(addprefix pico/,draw_arm draw2_arm memory_arm misc_arm cd/misc_arm cd/memory_arm \
	    32x/draw_arm 32x/memory_arm \
	    sound/ym2612_arm sound/mix_arm m68kif_cyclone) cpu/cyclone/tools/idle cpu/DrZ80/drz80
PICO_OBJS = $(addprefix picodrive/,$(addsuffix .o,$(PICO_C) $(PICO_ASM) Cyclone)) md/md_glue.o
ifeq ($(SYSTEM),md)
OBJS += $(PICO_OBJS)
endif

EXTRACLEAN = gb/*.o gb/*.d $(GAMBATTE_OBJS) $(GAMBATTE_OBJS:.o=.d) \
	     neogeo/*.o neogeo/*.d $(GNGEO_OBJS) $(GNGEO_OBJS:.o=.d) $(GNGEO_PATCHED:%=gngeo/patched/%.c) gngeo/patched/.patched \
	     snes/*.o snes/*.d $(SNES9X_OBJS) $(SNES9X_OBJS:.o=.d) snes9x/src \
	     md/*.o md/*.d $(PICO_OBJS) $(PICO_OBJS:.o=.d) picodrive/gen

include $(CIRCLEHOME)/Rules.mk

# GnGeo objects write their own .d files (-MMD) with the flags they need;
# Circle's generic %.d rule would get the include paths wrong.
# The same goes for libgambatte's.
DEPS := $(filter-out $(GNGEO_OBJS:.o=.d) $(GAMBATTE_OBJS:.o=.d) $(SNES9X_OBJS:.o=.d) $(PICO_OBJS:.o=.d),$(DEPS))

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE)
ifeq ($(SYSTEM),gb)
INCLUDE += -I $(GAMBATTE_DIR)/libgambatte/include -I gb/include
endif
LIBS := $(CIRCLE_STDLIB_LIBS) $(CIRCLEHOME)/lib/sound/libsound.a

# Frontend configuration
AUDIO_ID_auto = 0
AUDIO_ID_hdmi = 1
AUDIO_ID_pwm  = 2
AUDIO_ID_none = 3
CPPFLAGS += -DCONFIG_NEOGEO=$(if $(filter neogeo,$(SYSTEM)),1,0)
CPPFLAGS += -DCONFIG_SNES=$(if $(filter snes,$(SYSTEM)),1,0)
CPPFLAGS += -DCONFIG_MD=$(if $(filter md,$(SYSTEM)),1,0)
CPPFLAGS += -DCONFIG_AUDIO=$(AUDIO_ID_$(AUDIO))
CPPFLAGS += -DCONFIG_PROFILE=$(if $(filter 1,$(PROFILE)),1,0)
CPPFLAGS += -DCONFIG_SCALETEST=$(if $(filter 1,$(SCALETEST)),1,0)

# The FIQ stub does not save VFP registers on a Pi 1.
profiler.o: CPPFLAGS += -mgeneral-regs-only

AFLAGS += -DDMG_BOOT='"$(DMG_BOOT)"' -DCGB_BOOT='"$(CGB_BOOT)"' \
	  -DSGB_BOOT='"$(SGB_BOOT)"' -DAGB_BOOT='"$(AGB_BOOT)"'

# libgambatte: C++ of its time, built as its SConstruct does (no exceptions
# or RTTI), but -O3. NDEBUG drops its asserts.
GAMBATTE_CXXFLAGS = -I gb/include -I $(GAMBATTE_SRC) -I $(GAMBATTE_DIR)/libgambatte/include \
	-I $(GAMBATTE_DIR)/common $(CPPFLAGS) -std=gnu++11 -DHAVE_STDINT_H -DNDEBUG \
	-fno-exceptions -fno-rtti -w $(GAMBATTE_OPT)
GAMBATTE_OPT ?= -O3 -fomit-frame-pointer

$(GAMBATTE_OBJS): Makefile

gambatte/%.o: $(GAMBATTE_SRC)/%.cpp
	@echo "  CPP   $@"
	@mkdir -p $(dir $@)
	@$(CPP) $(GAMBATTE_CXXFLAGS) -MMD -MP -c -o $@ $<

gb/crc32.o: gb/crc32.c
	@echo "  CC    $@"
	@$(CC) -I gb/include $(CFLAGS) -O3 -MMD -MP -c -o $@ $<

# GnGeo: old C, built as it was written (implicit declarations, common
# symbols in headers). The shim headers in neogeo/include stand in for SDL,
# zlib and autoconf's config.h.
GNGEO_CFLAGS = -I neogeo/include -I $(GNGEO_SRC) $(CFLAGS) -std=gnu99 \
	-DHAVE_CONFIG_H -include stdarg.h -fcommon -fpermissive -w $(GNGEO_OPT)
GNGEO_OPT ?= -O3 -fomit-frame-pointer

$(GNGEO_OBJS): Makefile

gngeo/%.o: $(GNGEO_SRC)/%.c
	@echo "  CC    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(GNGEO_CFLAGS) -MMD -MP -c -o $@ $<

gngeo/%.o: $(GNGEO_SRC)/%.s
	@echo "  AS    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH) -g -c -o $@ $<

# DrZ80 swaps register sets (EX AF,AF' and EXX) with SWP, which ARMv8 (the
# Pi 4's Cortex-A72) no longer has. A load, a store and a move through r2
# (free in those opcodes) do the same; the copy is used on every model.
gngeo/asm/DrZ80.s: $(GNGEO_SRC)/drz80/DrZ80.s Makefile
	@echo "  SWP   $@"
	@mkdir -p $(dir $@)
	@$(NODE) -e "process.stdout.write(require('fs').readFileSync(0, 'utf8').replace(/^(\s*)swp\s+(\w+),\2,\[r1\]/gm, '\$$1ldr r2,[r1]\n\$$1str \$$2,[r1]\n\$$1mov \$$2,r2'))" < $< > $@
	@! grep -qw swp $@

gngeo/drz80/DrZ80.o: gngeo/asm/DrZ80.s
	@echo "  AS    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH) -g -c -o $@ $<

neogeo/neo_glue.o neogeo/sdl_shim.o: neogeo/%.o: neogeo/%.c
	@echo "  CC    $@"
	@$(CC) $(GNGEO_CFLAGS) $(if $(NEO_PI_READ_TEST),-DNEO_PI_READ_TEST=$(NEO_PI_READ_TEST)) -MMD -MP -c -o $@ $<

# Pi-specific changes (patches/gngeo-core.patch: fixed zip names, no config
# files, buffered zip reads) go to copies of roms.c, stb_zlib.c and unzip.c, so the
# submodule stays untouched.
GNGEO_PATCH ?= $(abspath ../patches/gngeo-core.patch)

gngeo/patched/.patched: $(GNGEO_PATCH) $(GNGEO_PATCHED:%=$(GNGEO_SRC)/%.c)
	@rm -rf gngeo/patched && mkdir -p gngeo/patched
	@cp $(filter %.c,$^) gngeo/patched/
	@echo "  PATCH gngeo/patched"
	@patch -s -p2 -d gngeo/patched < $(GNGEO_PATCH)
	@touch $@

$(GNGEO_PATCHED:%=gngeo/patched/%.c): gngeo/patched/.patched ;

$(GNGEO_PATCHED:%=gngeo/%.o): gngeo/%.o: gngeo/patched/%.c
	@echo "  CC    $@"
	@$(CC) $(GNGEO_CFLAGS) -MMD -MP -c -o $@ $<

# Snes9x 2002: built with the defines of its Makefile.common for ARM_ASM=1
# (and its default LAGFIX). The libretro headers it includes come from
# its own libretro-common.
SNES9X_CFLAGS = -I $(SNES9X_DIR)/libretro -I $(SNES9X_DIR)/libretro/libretro-common/include -I snes9x/src \
	$(CFLAGS) -std=gnu99 -DARM_ASM -DRIGHTSHIFT_IS_SAR -DHAVE_STRINGS_H -DHAVE_STDINT_H \
	-DHAVE_INTTYPES_H -D__LIBRETRO__ -DUSE_SA1 -DLAGFIX -fsigned-char -ffast-math \
	-fstrict-aliasing -fcommon -fpermissive -w $(SNES9X_OPT)
SNES9X_OPT ?= -O3 -fomit-frame-pointer

$(SNES9X_OBJS): Makefile

# The core's sources, with their inline assembly made safe for GCC 15's
# optimiser (see tools/snes9x-asm.ts); the objects are compiled from these
SNES9X_ASM ?= $(abspath ../tools/snes9x-asm.ts)
# Circle's Rules.mk sets NODE to plain node; this one runs TypeScript
SNES9X_NODE ?= node
snes9x/src/.fixed: $(SNES9X_ASM) $(wildcard $(SNES9X_SRC)/*.c $(SNES9X_SRC)/*.h)
	@rm -rf snes9x/src
	@$(SNES9X_NODE) --disable-warning=ExperimentalWarning $(SNES9X_ASM) $(SNES9X_SRC) snes9x/src
	@touch $@

$(SNES9X_OBJS): snes9x/src/.fixed
snes9x/src/%.c: snes9x/src/.fixed ;
.PRECIOUS: snes9x/src/%.c

snes9x/%.o: snes9x/src/%.c
	@echo "  CC    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(SNES9X_CFLAGS) -MMD -MP -c -o $@ $<

snes9x/memory_stream.o: $(SNES9X_DIR)/libretro/libretro-common/streams/memory_stream.c
	@echo "  CC    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(SNES9X_CFLAGS) -MMD -MP -c -o $@ $<

snes/snes_glue.o: snes/snes_glue.c
	@echo "  CC    $@"
	@$(CC) $(SNES9X_CFLAGS) -MMD -MP -c -o $@ $<

# PicoDrive: its own zlib and headers, and those generated in picodrive/gen
PICO_CFLAGS = -I picodrive/gen -I picodrive/gen/pico -I $(PICODRIVE_DIR) -I $(PICODRIVE_DIR)/pico \
	-I $(PICODRIVE_DIR)/zlib $(CFLAGS) -std=gnu99 -DNDEBUG -DEMU_C68K -D_USE_DRZ80 \
	-D_ASM_DRAW_C -D_ASM_MEMORY_C -D_ASM_YM2612_C -D_ASM_MISC_C -D_ASM_CD_MEMORY_C \
	-D_ASM_32X_DRAW -D_ASM_32X_MEMORY_C \
	-fno-common -fno-strict-aliasing -ffast-math -fpermissive -w $(PICO_OPT)
PICO_OPT ?= -O3 -fomit-frame-pointer

$(PICO_OBJS): Makefile picodrive/gen/pico/pico_int_offs.h

# The structure offsets PicoDrive's assembly needs, from the list in its
# tools/mkoffsets.sh (which itself needs a readelf on the build machine and
# shares files in /tmp): the compiler writes each one into assembly text
picodrive/gen/pico/pico_int_offs.h: $(PICODRIVE_DIR)/tools/mkoffsets.sh $(PICODRIVE_DIR)/pico/pico_int.h Makefile
	@echo "  GEN   $@"
	@mkdir -p $(dir $@)
	@{ echo '#include <stddef.h>'; echo '#include <pico/pico_int.h>'; echo 'void f (void) {'; \
	   awk '$$1 == "get_define" && $$2 ~ /^OFS_/ { n = $$2; m = ""; \
		for (i = 4; $$i != ";" && i <= NF; i++) { n = n (i > 4 ? "_" : "") $$i; m = m (i > 4 ? "." : "") $$i } \
		printf "asm volatile (\"@OFS %s %%c0\" : : \"i\" (offsetof (struct %s, %s)));\n", n, $$3, m }' $<; \
	   echo '}'; } > picodrive/gen/offsets.c
	@$(CC) $(PICO_CFLAGS) -S -o picodrive/gen/offsets.s picodrive/gen/offsets.c
	@awk '$$1 == "@OFS" { print "#define", $$2, $$3 }' picodrive/gen/offsets.s > $@.tmp
	@grep -q OFS_EST_HighPal $@.tmp && mv $@.tmp $@

# Cyclone is a program that writes the 68000 core; it runs on the build machine
HOST_CXX    ?= c++
CYCLONE_DIR  = $(PICODRIVE_DIR)/cpu/cyclone
CYCLONE_SRCS = $(addprefix $(CYCLONE_DIR)/,Main.cpp Ea.cpp OpAny.cpp OpArith.cpp OpBranch.cpp OpLogic.cpp OpMove.cpp Disa/Disa.c)

picodrive/gen/Cyclone.s: $(CYCLONE_SRCS) $(PICODRIVE_DIR)/cpu/cyclone_config.h Makefile
	@echo "  GEN   $@"
	@mkdir -p $(dir $@)
	@$(HOST_CXX) -O1 -w -x c++ -DHAVE_ARMv6=1 -DCONFIG_FILE='"../cyclone_config.h"' \
		-o picodrive/gen/cyclone_gen $(CYCLONE_SRCS)
	@cd picodrive/gen && ./cyclone_gen > /dev/null

picodrive/Cyclone.o: picodrive/gen/Cyclone.s
	@echo "  AS    $@"
	@$(CC) $(ARCH) -g -c -o $@ $<

picodrive/%.o: $(PICODRIVE_DIR)/%.c
	@echo "  CC    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(PICO_CFLAGS) -MMD -MP -c -o $@ $<

picodrive/%.o: $(PICODRIVE_DIR)/%.S
	@echo "  AS    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(PICO_CFLAGS) -MMD -MP -c -o $@ $<

picodrive/%.o: $(PICODRIVE_DIR)/%.s
	@echo "  AS    $@"
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH) -g -c -o $@ $<

md/md_glue.o: md/md_glue.c
	@echo "  CC    $@"
	@$(CC) $(PICO_CFLAGS) -MMD -MP -c -o $@ $<

# Embedded boot ROMs
gb/bootroms.o: $(DMG_BOOT) $(CGB_BOOT) $(SGB_BOOT) $(AGB_BOOT)

-include $(DEPS)
# Written by the compiler (-MMD); never remade by Circle's %.d rule
$(GNGEO_OBJS:.o=.d) $(GAMBATTE_OBJS:.o=.d) $(SNES9X_OBJS:.o=.d) $(PICO_OBJS:.o=.d): ;
-include $(GNGEO_OBJS:.o=.d)
-include $(GAMBATTE_OBJS:.o=.d)
-include $(SNES9X_OBJS:.o=.d)
-include $(PICO_OBJS:.o=.d)
