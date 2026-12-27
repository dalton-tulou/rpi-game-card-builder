#
# Raspberry Pi Game Card Builder: Game Boy (gambatte-speedrun), Neo Geo (GnGeo),
# SNES (Snes9x 2002) or Mega Drive (PicoDrive) on
# a bare-metal Raspberry Pi 1, Zero, 2, 3 or 4 (Circle + circle-stdlib)
#
# Usage:
#   make setup                         # once: newlib + Circle for each Pi model (slow)
#   make sdcard                        # Game Boy: kernels + firmware + gb/config.txt in build/sdcard
#   make SYSTEM=neogeo sdcard          # Neo Geo (GnGeo)
#   make SYSTEM=snes sdcard            # SNES (Snes9x 2002)
#   make SYSTEM=md sdcard              # Mega Drive (PicoDrive)
#   make webapp                        # all kernels in build/webapp/game-card-builder.html,
#                                      # a page that makes SD card zips (local use only)
#   make kernel MODELS=1               # one model only, for quick work
#
# The game is read from the SD card: SD:/gb/config.txt names the ROM and the
# system, SD:/neogeo/config.txt the Neo Geo game zip, SD:/snes/config.txt
# the SNES ROM, SD:/md/config.txt the Mega Drive ROM (see README).
#
# Build-time options (see config.mk for defaults):
#   SYSTEM       gb | neogeo | snes | md  (all but gb: personal use only, see README)
#   AUDIO        auto | hdmi | pwm | none  (auto: headphone jack, plus HDMI
#                with an HDMI display; HDMI vs composite video is detected)
#   PROFILE      0 | 1             (1 = write a CPU profile to SD:/profile.txt)
#   SCALETEST    0 | 1             (1 = Select with left/right changes the scaling method)
#   MODELS       1 2 4             (Circle's RASPPI: 1 = Pi 1 and Zero, 2 = Pi 2, 3
#                                   and Zero 2, 4 = Pi 4; kernel.img, kernel7.img,
#                                   kernel7l.img, which the firmware picks from)
#

TOP := $(abspath .)
include $(TOP)/config.mk

# circle-stdlib (newlib + Circle) is built once per Pi model, in a copy of the
# submodule under stdlib/pi<N>, because Circle and newlib are compiled for
# one model at a time. The submodule itself stays unbuilt.
STDLIB_SRC  := $(TOP)/external/circle-stdlib
STDLIB_ROOT := $(TOP)/stdlib
# The firmware (bootcode.bin, start*.elf, ...) is downloaded into the
# submodule's boot directory once.
BOOT_DIR    := $(STDLIB_SRC)/libs/circle/boot
GAMBATTE_DIR := $(TOP)/external/gambatte-speedrun/gambatte_core
GNGEO_DIR   := $(TOP)/external/gngeo
SNES9X_DIR  := $(TOP)/external/snes9x2002
PICODRIVE_DIR := $(TOP)/external/picodrive
BUILD       := $(TOP)/build

# SameBoy's open-source boot ROMs and the test ROM are committed, built:
# only make bootroms and make testrom need RGBDS
BOOTROM_DIR := $(TOP)/bootroms
DMG_BOOT    := $(BOOTROM_DIR)/dmg_boot.bin
CGB_BOOT    := $(BOOTROM_DIR)/cgb_boot.bin
SGB_BOOT    := $(BOOTROM_DIR)/sgb_boot.bin
AGB_BOOT    := $(BOOTROM_DIR)/agb_boot.bin

TESTROM     := $(TOP)/testrom/sramtest.gb

# Circle's kernel file name for each RASPPI
KERNEL_NAME_1 := kernel
KERNEL_NAME_2 := kernel7
KERNEL_NAME_3 := kernel8-32
KERNEL_NAME_4 := kernel7l

# Everything that changes the kernel, apart from the model
TEST_SUFFIX := $(if $(filter 1,$(SCALETEST)),-scaletest)
VARIANT     := $(SYSTEM)-$(AUDIO)$(if $(filter 1,$(PROFILE)),-profile)$(TEST_SUFFIX)
# The kernels of one variant, under their Circle names
KERNEL_DIR  := $(BUILD)/kernels/$(VARIANT)

.PHONY: all setup stdlib bootroms testrom kernel kernel-model sdcard firmware webapp site check check-options clean distclean

all: kernel

# ---------------------------------------------------------------------------
# Toolchain libraries (newlib + Circle), one build per Pi model
# ---------------------------------------------------------------------------

setup: stdlib

stdlib: $(foreach m,$(MODELS),$(STDLIB_ROOT)/pi$(m)/.fatfs-patched)

# Runs the TypeScript tools (Node.js 22.18 or newer, see config.mk)
RUN_TS := $(NODE) --disable-warning=ExperimentalWarning

.PHONY: check-node tools
check-node: $(NODE_DEP)
	@$(NODE) -e 'process.exit(process.features.typescript ? 0 : 1)' 2>/dev/null || \
		{ echo "Needs Node.js 22.18 or newer (found $(NODE): $$($(NODE) --version 2>/dev/null || echo none)). Set NODE=/path/to/node."; exit 1; }

# npm of the Node.js in use
NPM = PATH="$(NODE_BIN):$$PATH" npm --no-fund --no-audit

# ---------------------------------------------------------------------------
# Downloaded tools (see config.mk): only when the machine has none that fits
# ---------------------------------------------------------------------------

tools: $(TOOLCHAIN_DEP) $(NODE_DEP)

# $(call download,url,file,sha256): fetches url to file and checks it
define download
	@mkdir -p $(TOOLS_DIR)
	curl -fL --progress-bar -o $(2).part $(1)
	@sum=$$( (sha256sum $(2).part 2>/dev/null || shasum -a 256 $(2).part) | cut -d' ' -f1); \
		[ "$$sum" = "$(3)" ] || { echo "$(2): wrong SHA-256 $$sum"; rm -f $(2).part; exit 1; }
	mv $(2).part $(2)
endef

$(ARM_GCC_DIR)/bin/arm-none-eabi-gcc:
	@[ -n "$(ARM_GCC_HOST)" ] || { echo "No Arm GNU Toolchain download for $(HOST): install Arm GNU Toolchain $(ARM_GCC_VERSION) (arm-none-eabi) and set ARM_TOOLCHAIN_BIN to its bin directory."; exit 1; }
	@echo "Downloading Arm GNU Toolchain $(ARM_GCC_VERSION) for $(HOST) to .tools/ (about 150 MB, once)"
	$(call download,$(ARM_GCC_URL),$(ARM_GCC_DIR).tar.xz,$(ARM_GCC_SHA256_$(ARM_GCC_HOST)))
	tar -xJf $(ARM_GCC_DIR).tar.xz -C $(TOOLS_DIR)
	rm $(ARM_GCC_DIR).tar.xz
	touch $@

$(NODE_DIR)/bin/node:
	@[ -n "$(NODE_HOST)" ] || { echo "No Node.js download for $(HOST): install Node.js 22.18 or newer and set NODE."; exit 1; }
	@echo "Downloading Node.js $(NODE_VERSION) for $(HOST) to .tools/ (about 50 MB, once)"
	$(call download,$(NODE_URL),$(NODE_DIR).tar.gz,$(NODE_SHA256_$(NODE_HOST)))
	tar -xzf $(NODE_DIR).tar.gz -C $(TOOLS_DIR)
	rm $(NODE_DIR).tar.gz
	touch $@

# Kept: make would delete these stamps as intermediate files (only the
# .fatfs-patched rule needs them), and the next patch change would then
# rebuild the whole library
.PRECIOUS: $(STDLIB_ROOT)/pi%/.built

# A clean copy of the submodule (no build products, no git metadata),
# configured for model N (with C++, for libgambatte). tools/configure-stdlib.ts
# does what circle-stdlib's configure script would.
$(STDLIB_ROOT)/pi%/.built: | check-node $(TOOLCHAIN_DEP)
	rm -rf $(STDLIB_ROOT)/pi$*
	@mkdir -p $(STDLIB_ROOT)/pi$*
	rsync -a --exclude .git --exclude '/build/' --exclude '/install/' --exclude '/Config.mk' \
		--exclude '/libs/circle/Config.mk' --exclude '*.o' --exclude '*.a' --exclude '*.d' \
		$(STDLIB_SRC)/ $(STDLIB_ROOT)/pi$*/
	mkdir -p $(STDLIB_ROOT)/pi$*/build/circle-newlib $(STDLIB_ROOT)/pi$*/install
	$(RUN_TS) $(TOP)/tools/configure-stdlib.ts $(STDLIB_ROOT)/pi$* $* $(PREFIX)
	$(MAKE) -C $(STDLIB_ROOT)/pi$* newlib MAKEINFO=true	# skip newlib's docs (no texinfo needed)
	cd $(STDLIB_ROOT)/pi$*/libs/circle && ./makeall --nosample	# Circle libs, incl. lib/sound
	$(MAKE) -C $(STDLIB_ROOT)/pi$*/libs/circle/addon/SDCard
	$(MAKE) -C $(STDLIB_ROOT)/pi$*/libs/circle/addon/fatfs
	$(MAKE) -C $(STDLIB_ROOT)/pi$*/libs/circle/addon/qemu
	touch $@

# Circle's FatFs, patched to read neighbouring clusters with one SD command
# (patches/fatfs-contiguous.patch): reapplied to a clean ff.c when the patch
# changes, without rebuilding the rest of the library
FATFS_PATCH := $(TOP)/patches/fatfs-contiguous.patch

$(STDLIB_ROOT)/pi%/.fatfs-patched: $(FATFS_PATCH) $(STDLIB_ROOT)/pi%/.built
	cp $(STDLIB_SRC)/libs/circle/addon/fatfs/ff.c $(STDLIB_ROOT)/pi$*/libs/circle/addon/fatfs/ff.c
	patch -s -d $(STDLIB_ROOT)/pi$*/libs/circle -p1 < $(FATFS_PATCH)
	@# ff.o may be from the same second as the patched ff.c (fresh setup),
	@# which make (1 s file times on macOS) would take as up to date
	rm -f $(STDLIB_ROOT)/pi$*/libs/circle/addon/fatfs/ff.o
	$(MAKE) -C $(STDLIB_ROOT)/pi$*/libs/circle/addon/fatfs
	touch $@

# ---------------------------------------------------------------------------
# Rebuilding the committed ROMs (needs RGBDS >= 0.6). Not part of the build:
# run these after changing SAMEBOY_VERSION or testrom/sramtest.asm.
# ---------------------------------------------------------------------------

SAMEBOY_VERSION := 1.0.5
SAMEBOY_DIR := $(BUILD)/SameBoy-$(SAMEBOY_VERSION)

# SameBoy's boot ROMs, from its source at that release
bootroms:
	rm -rf $(SAMEBOY_DIR)
	@mkdir -p $(BUILD)
	curl -fsSL https://github.com/LIJI32/SameBoy/archive/refs/tags/v$(SAMEBOY_VERSION).tar.gz | tar -xz -C $(BUILD)
	$(MAKE) -C $(SAMEBOY_DIR) RGBDS=$(RGBDS) $(addprefix build/bin/BootROMs/,$(notdir $(DMG_BOOT) $(CGB_BOOT) $(SGB_BOOT) $(AGB_BOOT)))
	cp $(addprefix $(SAMEBOY_DIR)/build/bin/BootROMs/,$(notdir $(DMG_BOOT) $(CGB_BOOT) $(SGB_BOOT) $(AGB_BOOT))) $(BOOTROM_DIR)/

# The bundled test ROM: counts boots / A presses in battery-backed SRAM
testrom:
	@mkdir -p $(BUILD)/testrom
	$(RGBDS)rgbasm -o $(BUILD)/testrom/sramtest.o testrom/sramtest.asm
	$(RGBDS)rgblink -o $(TESTROM) $(BUILD)/testrom/sramtest.o
	$(RGBDS)rgbfix -v -p 0xFF -m 0x03 -r 0x02 -t SRAMTEST $(TESTROM)

# ---------------------------------------------------------------------------
# Option check (build-time)
# ---------------------------------------------------------------------------

check-options:
	@case "$(SYSTEM)" in gb|neogeo|snes|md) ;; *) echo "SYSTEM must be gb, neogeo, snes or md (got '$(SYSTEM)')"; exit 1;; esac
	@case "$(AUDIO)" in auto|hdmi|pwm|none) ;; *) echo "AUDIO must be auto, hdmi, pwm or none (got '$(AUDIO)')"; exit 1;; esac
	@case "$(PROFILE)" in 0|1) ;; *) echo "PROFILE must be 0 or 1 (got '$(PROFILE)')"; exit 1;; esac
	@case "$(SCALETEST)" in 0|1) ;; *) echo "SCALETEST must be 0 or 1 (got '$(SCALETEST)')"; exit 1;; esac
	@for m in $(MODELS); do case "$$m" in 1|2|3|4) ;; *) echo "MODELS must be from 1 2 3 4 (got '$$m')"; exit 1;; esac; done
	@echo "SYSTEM=$(SYSTEM), AUDIO=$(AUDIO), PROFILE=$(PROFILE), SCALETEST=$(SCALETEST), MODELS=$(MODELS)"

# ---------------------------------------------------------------------------
# Kernel
# ---------------------------------------------------------------------------

# Each model and variant compiles in its own copy of src/ (rsync keeps the
# file times, so rebuilds are incremental), next to its kernel image.
OBJ_DIR = $(BUILD)/obj/$(VARIANT)-pi$(MODEL)

KERNEL_ARGS_gb     = GAMBATTE_DIR="$(GAMBATTE_DIR)" \
		     DMG_BOOT="$(DMG_BOOT)" CGB_BOOT="$(CGB_BOOT)" SGB_BOOT="$(SGB_BOOT)" AGB_BOOT="$(AGB_BOOT)"
KERNEL_ARGS_neogeo = GNGEO_DIR="$(GNGEO_DIR)" GNGEO_PATCH="$(TOP)/patches/gngeo-core.patch"
KERNEL_ARGS_snes   = SNES9X_DIR="$(SNES9X_DIR)" SNES9X_ASM="$(TOP)/tools/snes9x-asm.ts" SNES9X_NODE="$(NODE)"
KERNEL_ARGS_md     = PICODRIVE_DIR="$(PICODRIVE_DIR)"

kernel: check-options
	@for m in $(MODELS); do $(MAKE) --no-print-directory kernel-model MODEL=$$m || exit 1; done

kernel-model: $(STDLIB_ROOT)/pi$(MODEL)/.fatfs-patched | $(TOOLCHAIN_DEP)
	@mkdir -p $(OBJ_DIR) $(KERNEL_DIR)
	@rsync -a --delete --exclude '*.o' --exclude '*.d' --exclude '/kernel*.img' --exclude '/kernel*.elf' --exclude '/kernel*.lst' \
		--exclude '/kernel*.map' --exclude '/gambatte/' \
		--exclude '/gngeo/' --exclude '/snes9x/' --exclude '/picodrive/' $(TOP)/src/ $(OBJ_DIR)/
	@echo "  Pi model $(MODEL): $(KERNEL_NAME_$(MODEL)).img ($(VARIANT))"
	$(MAKE) -C $(OBJ_DIR) SYSTEM=$(SYSTEM) STDLIB_DIR="$(STDLIB_ROOT)/pi$(MODEL)" \
		$(KERNEL_ARGS_$(SYSTEM)) AUDIO="$(AUDIO)" PROFILE="$(PROFILE)" SCALETEST="$(SCALETEST)"
	cp $(OBJ_DIR)/$(KERNEL_NAME_$(MODEL)).img $(OBJ_DIR)/$(KERNEL_NAME_$(MODEL)).elf $(KERNEL_DIR)/

# ---------------------------------------------------------------------------
# SD card image contents
# ---------------------------------------------------------------------------

# Firmware for every model: start.elf for the Pi 1 to 3, start4.elf for the
# Pi 4, which also needs Circle's ARM stub and its device trees (the Zero 2
# W too). The Pi 5 is not supported (Circle runs it 64-bit only).
BOOT_FILES := bootcode.bin start.elf fixup.dat start4.elf fixup4.dat LICENCE.broadcom \
	      bcm2711-rpi-4-b.dtb bcm2711-rpi-400.dtb bcm2711-rpi-cm4.dtb bcm2710-rpi-zero-2-w.dtb \
	      armstub7-rpi4.bin

# Downloaded once with curl, at the firmware revision Circle pins in its
# boot/Makefile (Circle's own target needs wget and downloads every time)
FIRMWARE_REV  := $(shell sed -n 's/^FIRMWARE ?= *//p' $(BOOT_DIR)/Makefile)
FIRMWARE_URL  := https://github.com/raspberrypi/firmware/raw/$(FIRMWARE_REV)/boot
FIRMWARE_DL   := $(filter-out armstub7-rpi4.bin,$(BOOT_FILES))
FIRMWARE_STAMP := $(BOOT_DIR)/.firmware-$(FIRMWARE_REV)

firmware: $(FIRMWARE_STAMP) $(BOOT_DIR)/armstub7-rpi4.bin

$(FIRMWARE_STAMP):
	@test -n "$(FIRMWARE_REV)" || { echo "No FIRMWARE revision in $(BOOT_DIR)/Makefile"; exit 1; }
	@for f in $(FIRMWARE_DL); do \
		echo "Downloading $$f"; \
		curl -fsSL -o $(BOOT_DIR)/$$f.part $(FIRMWARE_URL)/$$f && mv $(BOOT_DIR)/$$f.part $(BOOT_DIR)/$$f || exit 1; \
	done
	rm -f $(BOOT_DIR)/.firmware-*
	touch $@

$(BOOT_DIR)/armstub7-rpi4.bin: $(STDLIB_ROOT)/pi4/.built
	$(MAKE) -C $(STDLIB_ROOT)/pi4/libs/circle/boot/armstub armstub7-rpi4.bin
	cp $(STDLIB_ROOT)/pi4/libs/circle/boot/armstub/armstub7-rpi4.bin $@

sdcard: kernel firmware
	@mkdir -p $(BUILD)/sdcard
	cp $(addprefix $(BOOT_DIR)/,$(BOOT_FILES)) $(BUILD)/sdcard/
	cp $(KERNEL_DIR)/*.img $(BUILD)/sdcard/
	cp sdcard/config.txt sdcard/cmdline.txt $(BUILD)/sdcard/
ifeq ($(SYSTEM),neogeo)
	@mkdir -p $(BUILD)/sdcard/neogeo
	@# GnGeo's driver list, repacked uncompressed (stored), which loads faster
	rm -rf $(BUILD)/gngeo_data $(BUILD)/sdcard/neogeo/gngeo_data.zip
	unzip -q $(GNGEO_DIR)/gngeo/gngeo.dat/gngeo_data.zip -d $(BUILD)/gngeo_data
	cd $(BUILD)/gngeo_data && zip -q -0 -r -D -X $(BUILD)/sdcard/neogeo/gngeo_data.zip .
	@echo "Add the game zip to neogeo/ (named in neogeo/config.txt, else game.zip) and the BIOS as neogeo/neogeo.zip."
else ifeq ($(SYSTEM),snes)
	@mkdir -p $(BUILD)/sdcard/snes
	cp sdcard/snes/config.txt $(BUILD)/sdcard/snes/
	@echo "Put the ROM in snes/ and its file name in snes/config.txt."
else ifeq ($(SYSTEM),md)
	@mkdir -p $(BUILD)/sdcard/md
	cp sdcard/md/config.txt $(BUILD)/sdcard/md/
	@echo "Put the ROM in md/ and its file name in md/config.txt."
else
	@mkdir -p $(BUILD)/sdcard/gb
	cp sdcard/gb/config.txt $(TESTROM) $(BUILD)/sdcard/gb/
	@echo "Put the game in gb/ and its file name in gb/config.txt (it starts the SRAM test ROM)."
endif
	@echo "Copy the contents of build/sdcard to a FAT32-formatted SD card."

# ---------------------------------------------------------------------------
# SD card builder page: every system's kernels, the firmware and the page's script in
# one HTML file. Contains the kernels, with their licences: see LICENSES.md
# before passing it on.
# ---------------------------------------------------------------------------

WEBAPP     := $(BUILD)/webapp
WEBAPP_SRC := $(TOP)/tools/webapp

# The page's script is bundled with esbuild, and unpacks the files with fzstd: the
# only packages the build installs. TypeScript is for make check.
webapp: firmware check-node
	@mkdir -p $(WEBAPP)
	$(MAKE) SYSTEM=gb kernel
	$(MAKE) SYSTEM=neogeo kernel
	$(MAKE) SYSTEM=snes kernel
	$(MAKE) SYSTEM=md kernel
	@[ -d $(WEBAPP_SRC)/node_modules/esbuild ] && [ -d $(WEBAPP_SRC)/node_modules/fzstd ] || (cd $(WEBAPP_SRC) && $(NPM) install --omit=dev)
	$(RUN_TS) $(WEBAPP_SRC)/build.ts --src $(WEBAPP_SRC) \
		--out $(WEBAPP)/game-card-builder$(TEST_SUFFIX).html --scaletest $(SCALETEST) \
		--gb-kernels $(BUILD)/kernels/gb-$(AUDIO)$(TEST_SUFFIX) --neogeo-kernels $(BUILD)/kernels/neogeo-$(AUDIO)$(TEST_SUFFIX) \
		--snes-kernels $(BUILD)/kernels/snes-$(AUDIO)$(TEST_SUFFIX) --md-kernels $(BUILD)/kernels/md-$(AUDIO)$(TEST_SUFFIX) \
		--boot $(BOOT_DIR) --boot-files "$(BOOT_FILES)" --config-txt $(TOP)/sdcard/config.txt \
		--gngeo-data $(GNGEO_DIR)/gngeo/gngeo.dat/gngeo_data.zip --root $(TOP)
	@echo "Open build/webapp/game-card-builder$(TEST_SUFFIX).html in a browser. See LICENSES.md before passing it on."

# The builder page on the project's website (docs/, GitHub Pages). It says which
# commit it is built from, where its source is, so everything must be committed.
site:
	@[ "$(SCALETEST)" = 0 ] && [ "$(AUDIO)" = auto ] && [ "$(PROFILE)" = 0 ] || { echo "make site takes no options"; exit 1; }
	@[ -z "$$(git -C $(TOP) status --porcelain -- . ':!docs')" ] || { echo "Commit your changes first: the page must match its source."; exit 1; }
	$(MAKE) webapp
	cp $(WEBAPP)/game-card-builder.html $(TOP)/docs/builder.html
	@echo "To publish it, commit docs/builder.html and push it with the commit it is built from."

# Type-checks the TypeScript tools and the page's script (installs
# TypeScript in tools/webapp the first time)
check: check-node
	@[ -d $(WEBAPP_SRC)/node_modules/typescript ] || (cd $(WEBAPP_SRC) && $(NPM) install)
	cd $(WEBAPP_SRC) && $(NODE) node_modules/typescript/bin/tsc -p .
	@echo "TypeScript checks passed"

clean:
	rm -rf $(BUILD)

distclean: clean
	rm -rf $(STDLIB_ROOT)
