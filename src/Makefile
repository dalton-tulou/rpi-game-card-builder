#
# Circle application Makefile. Invoked from the top-level Makefile, which
# runs it in a copy of src/ per Pi model (build/obj/...) and passes SYSTEM,
# STDLIB_DIR (circle-stdlib built for that model), AUDIO, PROFILE, and
#   SYSTEM=gb:     GAMBATTE_DIR, DMG_BOOT, CGB_BOOT, SGB_BOOT, AGB_BOOT
#

include $(STDLIB_DIR)/Config.mk

SYSTEM ?= gb

OBJS = main.o kernel.o seriallog.o video.o audio.o input.o keymapmenu.o
OBJS += emulator.o sram.o gb/config.o gb/bootroms.o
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
OBJS += $(GAMBATTE_OBJS)

EXTRACLEAN = gb/*.o gb/*.d $(GAMBATTE_OBJS) $(GAMBATTE_OBJS:.o=.d)

include $(CIRCLEHOME)/Rules.mk

# libgambatte's objects write their own .d files (-MMD) with the flags they
# need; Circle's generic %.d rule would get the include paths wrong.
DEPS := $(filter-out $(GAMBATTE_OBJS:.o=.d),$(DEPS))

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE)
INCLUDE += -I $(GAMBATTE_DIR)/libgambatte/include -I gb/include
LIBS := $(CIRCLE_STDLIB_LIBS) $(CIRCLEHOME)/lib/sound/libsound.a

# Frontend configuration
AUDIO_ID_auto = 0
AUDIO_ID_hdmi = 1
AUDIO_ID_pwm  = 2
AUDIO_ID_none = 3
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

# GnGeo's sources (SYSTEM=neogeo)
GNGEO_SRC  = $(GNGEO_DIR)/gngeo/src

# DrZ80 swaps register sets (EX AF,AF' and EXX) with SWP, which ARMv8 (the
# Pi 4's Cortex-A72) no longer has. A load, a store and a move through r2
# (free in those opcodes) do the same; the copy is used on every model.
gngeo/asm/DrZ80.s: $(GNGEO_SRC)/drz80/DrZ80.s Makefile
	@echo "  SWP   $@"
	@mkdir -p $(dir $@)
	@$(NODE) -e "process.stdout.write(require('fs').readFileSync(0, 'utf8').replace(/^(\s*)swp\s+(\w+),\2,\[r1\]/gm, '\$$1ldr r2,[r1]\n\$$1str \$$2,[r1]\n\$$1mov \$$2,r2'))" < $< > $@
	@! grep -qw swp $@

# Embedded boot ROMs
gb/bootroms.o: $(DMG_BOOT) $(CGB_BOOT) $(SGB_BOOT) $(AGB_BOOT)

-include $(DEPS)
# Written by the compiler (-MMD); never remade by Circle's %.d rule
$(GAMBATTE_OBJS:.o=.d): ;
-include $(GAMBATTE_OBJS:.o=.d)
