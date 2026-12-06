#
# Circle application Makefile. Invoked from the top-level Makefile, which
# runs it in a copy of src/ per Pi model (build/obj/...) and passes SYSTEM,
# STDLIB_DIR (circle-stdlib built for that model), AUDIO, PROFILE, and
#   SYSTEM=gb:     GAMBATTE_DIR, DMG_BOOT, CGB_BOOT, SGB_BOOT, AGB_BOOT
#   SYSTEM=neogeo: GNGEO_DIR, GNGEO_PATCH
#

include $(STDLIB_DIR)/Config.mk

SYSTEM ?= gb

OBJS = main.o kernel.o seriallog.o video.o audio.o input.o keymapmenu.o
ifeq ($(SYSTEM),neogeo)
OBJS += neogeo/neogeo.o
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
ifneq ($(SYSTEM),neogeo)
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

EXTRACLEAN = gb/*.o gb/*.d $(GAMBATTE_OBJS) $(GAMBATTE_OBJS:.o=.d) \
	     neogeo/*.o neogeo/*.d $(GNGEO_OBJS) $(GNGEO_OBJS:.o=.d) $(GNGEO_PATCHED:%=gngeo/patched/%.c) gngeo/patched/.patched

include $(CIRCLEHOME)/Rules.mk

# GnGeo objects write their own .d files (-MMD) with the flags they need;
# Circle's generic %.d rule would get the include paths wrong.
# The same goes for libgambatte's.
DEPS := $(filter-out $(GNGEO_OBJS:.o=.d) $(GAMBATTE_OBJS:.o=.d),$(DEPS))

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE)
ifneq ($(SYSTEM),neogeo)
INCLUDE += -I $(GAMBATTE_DIR)/libgambatte/include -I gb/include
endif
LIBS := $(CIRCLE_STDLIB_LIBS) $(CIRCLEHOME)/lib/sound/libsound.a

# Frontend configuration
AUDIO_ID_auto = 0
AUDIO_ID_hdmi = 1
AUDIO_ID_pwm  = 2
AUDIO_ID_none = 3
CPPFLAGS += -DCONFIG_NEOGEO=$(if $(filter neogeo,$(SYSTEM)),1,0)
CPPFLAGS += -DCONFIG_AUDIO=$(AUDIO_ID_$(AUDIO))
CPPFLAGS += -DCONFIG_PROFILE=$(if $(filter 1,$(PROFILE)),1,0)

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

# Embedded boot ROMs
gb/bootroms.o: $(DMG_BOOT) $(CGB_BOOT) $(SGB_BOOT) $(AGB_BOOT)

-include $(DEPS)
# Written by the compiler (-MMD); never remade by Circle's %.d rule
$(GNGEO_OBJS:.o=.d) $(GAMBATTE_OBJS:.o=.d): ;
-include $(GNGEO_OBJS:.o=.d)
-include $(GAMBATTE_OBJS:.o=.d)
