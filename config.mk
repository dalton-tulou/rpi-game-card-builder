# Default build configuration. Override on the command line, e.g.
#   make SYSTEM=neogeo AUDIO=pwm
# or create config.local.mk (not tracked) with your own defaults. The game
# and its settings are not build options: they are read from the SD card.

-include $(TOP)/config.local.mk

# gb:     Game Boy / Game Boy Color (gambatte-speedrun), ROM and settings
#         read from SD:/gb/config.txt.
# neogeo: Neo Geo MVS (GnGeo with the Cyclone and DrZ80 CPU cores), game
#         loaded from the zip SD:/neogeo/config.txt names. Personal use only: see README.
# snes:   SNES (Snes9x 2002), ROM loaded from the file SD:/snes/config.txt
#         names. Personal use only: see README.
# md:     Mega Drive (PicoDrive with the Cyclone and DrZ80 CPU cores), ROM
#         loaded from the file SD:/md/config.txt names. Personal use only: see README.
SYSTEM ?= gb

PROFILE ?= 0

# 1 = kernels that can change the horizontal scaling method on composite video
# while the game runs, to compare them: Select with left or right
SCALETEST ?= 0

# Raspberry Pi models to build kernels for (Circle's RASPPI), all of which go
# on the SD card; the firmware starts the one for the Pi it runs on:
#   1  kernel.img    Pi 1 (A, B, A+, B+), Zero, Zero W
#   2  kernel7.img   Pi 2, Pi 3, Zero 2 W
#   3  kernel8-32.img  Pi 3 and Zero 2 W only (not needed: 2 covers them)
#   4  kernel7l.img  Pi 4, Pi 400
# The Pi 5 is not supported. MODELS=1 builds quicker while working on the code.
MODELS ?= 1 2 4

# Video goes to HDMI or the composite (analog) out, whichever the firmware
# picked at power-on (composite when no HDMI display answers); the kernel
# shapes the picture for it.
#
# auto: sound on the 3.5 mm headphone jack always, and on HDMI too when the
#       display is on HDMI
# hdmi, pwm: only HDMI, only the headphone jack
# none: no sound (QEMU)
AUDIO ?= auto

# Tools the build downloads when the machine has none that fits (the Arm
# GNU Toolchain, Node.js), at pinned versions: macOS (Apple silicon) and
# Linux on x86_64 or arm64. They go to .tools/ (not tracked).
TOOLS_DIR := $(TOP)/.tools
HOST      := $(shell uname -s)-$(shell uname -m)

# Arm GNU Toolchain (arm-none-eabi). Uses Arm's own build: the one on PATH,
# else the newest in /Applications (Homebrew cask), else the download.
# Distributions' arm-none-eabi-gcc packages are not used (older GCC, often
# without the C++ library headers). Set ARM_TOOLCHAIN_BIN to choose another.
ARM_GCC_VERSION := 15.3.rel2
ARM_GCC_HOST_Linux-x86_64  := x86_64
ARM_GCC_HOST_Linux-aarch64 := aarch64
ARM_GCC_HOST_Linux-arm64   := aarch64
ARM_GCC_HOST_Darwin-arm64  := darwin-arm64
ARM_GCC_SHA256_x86_64       := 463df9665c246fa13bab2102115bbf83440661b6eb70b44f3dfd4712ca30037a
ARM_GCC_SHA256_aarch64      := a0dc18893171d39dec82fd8d57eeab3da836fd3df4b61978db3eccbf4a6bb948
ARM_GCC_SHA256_darwin-arm64 := f011e4832046155f06408dda6b252b21b139a8159c8529802227371f06656c60
ARM_GCC_HOST := $(ARM_GCC_HOST_$(HOST))
ARM_GCC_NAME := arm-gnu-toolchain-$(ARM_GCC_VERSION)-$(ARM_GCC_HOST)-arm-none-eabi
ARM_GCC_URL  := https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain/$(ARM_GCC_VERSION)/$(ARM_GCC_NAME).tar.xz
ARM_GCC_DIR  := $(TOOLS_DIR)/$(ARM_GCC_NAME)

ifndef ARM_TOOLCHAIN_BIN
ifeq ($(shell arm-none-eabi-gcc --version 2>/dev/null | grep 'Arm GNU Toolchain'),)
ARM_TOOLCHAIN_BIN := $(lastword $(sort $(wildcard /Applications/ArmGNUToolchain/*/arm-none-eabi/bin)))
ifeq ($(ARM_TOOLCHAIN_BIN),)
ARM_TOOLCHAIN_BIN := $(ARM_GCC_DIR)/bin
endif
endif
endif
ifneq ($(ARM_TOOLCHAIN_BIN),)
export PATH := $(ARM_TOOLCHAIN_BIN):$(PATH)
endif
# The download, if that is the toolchain in use
TOOLCHAIN_DEP := $(if $(filter $(ARM_GCC_DIR)/bin,$(ARM_TOOLCHAIN_BIN)),$(ARM_GCC_DIR)/bin/arm-none-eabi-gcc)
PREFIX ?= arm-none-eabi-

# Node.js 22.18 or newer, which runs the TypeScript tools as they are. Uses
# the node on PATH if it can, else Homebrew's, else the download (the LTS
# release below). Set NODE to choose another.
NODE_VERSION := 26.14.0
NODE_HOST_Linux-x86_64  := linux-x64
NODE_HOST_Linux-aarch64 := linux-arm64
NODE_HOST_Linux-arm64   := linux-arm64
NODE_HOST_Darwin-arm64  := darwin-arm64
NODE_HOST_Darwin-x86_64 := darwin-x64
NODE_SHA256_linux-x64    := a7fa9204c3f21869de0e3e6658ad8fbd119ade99de373d5791c3b72a7f34341c
NODE_SHA256_linux-arm64  := 206121672327663b8b41d73a3a72bd412f4e5d336aad55cbdb3abe4af06787c7
NODE_SHA256_darwin-arm64 := 1c65aaa7d4f1a86e3448f09c536ea45f6e23e2ef472390eee080e9a8deb9a1fe
NODE_SHA256_darwin-x64   := beb83702da2b17cef03a9b714ece776ccdc4cc424c21d6403e4f5d12d9a74ce8
NODE_HOST := $(NODE_HOST_$(HOST))
NODE_NAME := node-v$(NODE_VERSION)-$(NODE_HOST)
NODE_URL  := https://nodejs.org/dist/v$(NODE_VERSION)/$(NODE_NAME).tar.gz
NODE_DIR  := $(TOOLS_DIR)/$(NODE_NAME)

ifndef NODE
NODE := $(firstword $(foreach n,node /opt/homebrew/bin/node /usr/local/bin/node $(NODE_DIR)/bin/node,\
	$(if $(shell $(n) -p 'process.features.typescript || ""' 2>/dev/null),$(n))))
ifeq ($(NODE),)
NODE := $(NODE_DIR)/bin/node
endif
endif
export NODE
NODE_DEP := $(filter $(NODE_DIR)/bin/node,$(NODE))
# npm from the same installation
NODE_BIN = $(patsubst %/,%,$(dir $(shell command -v $(NODE))))

# Directory prefix for rgbasm/rgblink/rgbfix/rgbgfx, with trailing slash,
# or empty to use $PATH. Needs RGBDS >= 0.6.
RGBDS ?=
