#
# Raspberry Pi Game Card Builder: game emulators on a bare-metal Raspberry Pi
# 1, Zero, 2, 3 or 4 (Circle + circle-stdlib)
#
# Usage:
#   make setup                         # once: newlib + Circle for each Pi model (slow)
#   make tools                         # only the Arm toolchain and Node.js, if missing
#
# Build-time options (see config.mk for defaults):
#   MODELS       1 2 4             (Circle's RASPPI: 1 = Pi 1 and Zero, 2 = Pi 2, 3
#                                   and Zero 2, 4 = Pi 4)
#

TOP := $(abspath .)
include $(TOP)/config.mk

# circle-stdlib (newlib + Circle) is built once per Pi model, in a copy of the
# submodule under stdlib/pi<N>, because Circle and newlib are compiled for
# one model at a time. The submodule itself stays unbuilt.
STDLIB_SRC  := $(TOP)/external/circle-stdlib
STDLIB_ROOT := $(TOP)/stdlib
BUILD       := $(TOP)/build

# SameBoy's open-source boot ROMs are committed, built: only make bootroms
# needs RGBDS
BOOTROM_DIR := $(TOP)/bootroms
DMG_BOOT    := $(BOOTROM_DIR)/dmg_boot.bin
CGB_BOOT    := $(BOOTROM_DIR)/cgb_boot.bin
SGB_BOOT    := $(BOOTROM_DIR)/sgb_boot.bin
AGB_BOOT    := $(BOOTROM_DIR)/agb_boot.bin

.PHONY: all setup stdlib bootroms clean distclean

all: setup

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
# Rebuilding the committed boot ROMs (needs RGBDS >= 0.6). Not part of the build:
# run this after changing SAMEBOY_VERSION.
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

clean:
	rm -rf $(BUILD)

distclean: clean
	rm -rf $(STDLIB_ROOT)
