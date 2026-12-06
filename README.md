# Raspberry Pi Game Card Builder

Turns an SD card into a game cartridge for a Raspberry Pi (1, Zero, 2, 3 or 4): put one game on the card, power on, and it plays.

The emulators run bare-metal on the Pi using [Circle](https://github.com/rsta2/circle) through [circle-stdlib](https://github.com/smuehlst/circle-stdlib) (newlib and the
C++ standard library), built once for each Pi model.

## Requirements

Builds on macOS (Apple silicon) and on Linux (x86_64 or arm64). Install
the basic tools, which most systems already have:

| System | Command |
|--------|---------|
| macOS | `xcode-select --install` |
| Debian, Ubuntu, Raspberry Pi OS (64-bit) | `sudo apt install build-essential git rsync curl xz-utils zip unzip` |
| Fedora | `sudo dnf install make gcc git rsync curl xz patch zip unzip` |
| Arch | `sudo pacman -S --needed base-devel git rsync curl zip unzip` |

The build needs two more, and downloads them into `.tools/` the first time
if the machine has none that fits (pinned versions, checked against their
SHA-256):

- **Arm GNU Toolchain** for `arm-none-eabi`, Arm's own build (15.3.rel2,
  about 150 MB). It uses one on PATH, or on macOS the Homebrew cask
  (`brew install --cask gcc-arm-embedded`, found in `/Applications/ArmGNUToolchain`).
  Distributions' `arm-none-eabi-gcc` packages are passed over: they are
  older and often lack the C++ library headers. Set `ARM_TOOLCHAIN_BIN` to
  use another.
- **Node.js** 22.18 or newer (the download is 26.14.0 LTS), which runs the
  TypeScript tools as they are: `make setup` uses `tools/configure-stdlib.ts`
  in place of circle-stdlib's configure script. It uses the `node` on PATH
  if it is new enough, else Homebrew's. Set `NODE` to use another.

`make tools` fetches whatever is missing without building anything. The
boot ROMs are committed built; only rebuilding them needs RGBDS 0.6 or newer
(`brew install rgbds`, or the distribution's `rgbds` package): `make bootroms`
downloads SameBoy's source and builds them.

Tested on macOS with GCC 15.3.rel2, Node.js 24.1 and RGBDS 1.0.4. Linux is
untested on a real machine; the macOS test builds on a case-sensitive
volume, with the downloaded tools and only the system's own commands.

## Build

```bash
git submodule update --init
git -C external/circle-stdlib submodule update --init libs/circle libs/circle-newlib
git -C external/gambatte-speedrun submodule update --init
make setup          # once: newlib + Circle for each Pi model, in stdlib/ (slow)
```

- Put your own defaults in `config.local.mk` (not tracked).

## Layout

```
Makefile, config.mk     build entry point and options
bootroms/               SameBoy's boot ROMs, built (make bootroms rebuilds them)
patches/                Circle's FatFs, patched to read neighbouring clusters with one
                        SD command (fatfs-contiguous.patch), applied at build time
stdlib/                 circle-stdlib built per Pi model by make setup (not tracked)
tools/                  configure-stdlib.ts
external/gambatte-speedrun  submodule (libgambatte in its gambatte_core submodule)
external/circle-stdlib  submodule, v21 (pins Circle)
```

## Licence

The source in this repository is under the MIT licence (`LICENSE`),
except the patches in `patches/`: they change other projects' code and come
under those projects' licences.
