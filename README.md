# Raspberry Pi Game Card Builder

Turns an SD card into a game cartridge for a Raspberry Pi (1, Zero, 2, 3 or 4): put one game on the card, power on, and it plays.

There are four kernels: a Game Boy / Game Boy Color emulator, a [Neo Geo](#neo-geo) one, a [SNES](#snes) one and a [Mega Drive](#mega-drive) one, all running bare-metal on the Pi using [Circle](https://github.com/rsta2/circle) through [circle-stdlib](https://github.com/smuehlst/circle-stdlib) (newlib and the
C++ standard library). The Game Boy core is libgambatte from
[gambatte-speedrun](https://github.com/pokemon-speedrunning/gambatte-speedrun);
the boot ROMs are [SameBoy](https://github.com/LIJI32/SameBoy)'s open-source
ones, committed built in `bootroms/`. `SYSTEM=neogeo` builds a [Neo Geo](#neo-geo) kernel
instead, `SYSTEM=snes` a [SNES](#snes) one and `SYSTEM=md` a [Mega Drive](#mega-drive) one.

The game is read from the SD card, as `gb/config.txt` says, so it can be
swapped without rebuilding. There is no file browser and no save states.
Battery-backed cartridge RAM (SRAM) is saved to the SD card.

The kernel logs the start-up and new gamepads to `log.txt` on the SD card, but
nothing while a game runs, as each write would skip a picture. `PROFILE=1`
builds also log the frame rate every 5 seconds, and send the log to the serial
port, which the others do not use.

All the kernels are for personal use only: see [Licence](#licence).

The easiest way to make an SD card is the [builder page](#the-builder-page):
drop a game on it and it gives you a zip to extract onto the card.

## The builder page

`make webapp` builds all the kernels and puts them, the Pi firmware and GnGeo's
driver list into one page, `build/webapp/game-card-builder.html` (about 7 MB).
Open it from disk in Chrome, Safari or Firefox; it works offline and nothing
leaves the computer. The same page is on
[the project's website](https://dalton-tulou.github.io/rpi-game-card-builder/builder.html):
`make site` builds it from a committed source tree into `docs/builder.html`.

- Drop a Game Boy ROM (`.gb`, `.gbc`), a SNES ROM (`.sfc`, `.smc`), a Mega
  Drive ROM (`.md`, `.gen`, `.bin`, `.smd`), a zip holding any of them, or a
  Neo Geo game zip. The page reads the ROM's header (title, colour support, saves, PAL) or matches the zip's CRCs
  against GnGeo's driver list the way the kernel does, and says which game
  it is or which files are missing.
- Game Boy: pick Game Boy or Game Boy Color (only Color for Color-only
  games). Other settings (`sgb`, `gba`, `palette`) are made by editing
  `gb/config.txt` afterwards.
- Neo Geo: a second box appears for the BIOS: `neogeo.zip` or the loose
  files. Each file is found by CRC, checked against its data, and written to
  the card's `neogeo.zip` under the name the kernel looks for. BIOS files
  inside the game zip are used too. The game is repacked uncompressed, which
  loads much faster on the Pi.
- The file name on the card can be changed; the page writes it into
  `gb/config.txt`, `neogeo/config.txt`, `snes/config.txt` or `md/config.txt`.
- The picture on composite video (resize to fit or exact lines) sets `border=`
  and `integer=` in `cmdline.txt`. The border's size can be set from 0, which
  fills the screen, to 20 percent (6 unless changed), and the width with exact
  lines (narrow, proportional or wide: 75, 100 or 133 % of the right one) sets
  `picwidth=` in nanoseconds, such as `166.6ns`. The horizontal scaling method
  "sharp" adds `sharp=1`, "blended" does not. Exact lines can also use a 240p
  signal: `sdtv_mode=16` in `config.txt`. PAL games for the SNES and the Mega
  Drive get 50 Hz instead: 576i or 288p, and 720p at 50 Hz on HDMI, which some
  computer monitors cannot show. Exact lines, proportional, blended
  and 240p are chosen from the start. A preview shows the picture on the TV screen to scale, with a
  circle in the game next to a perfect one. It can also show what a TV's own
  16:9 modes do to it.
- `game-card.txt` on the card says which game it holds and which settings it
  was made with, and links to the project's home page. It is only for people:
  the kernels do not read it.
- `LICENSES.txt` on the card has the licences of the kernel and the firmware.
  Keep it with them.

Extract the zip onto the card's top level and let it replace what is there.
Saves and button setups are not in the zip, so they survive. The page
contains the kernels, so read [Licence](#licence) before you pass it on. Its
source is `tools/webapp/` (TypeScript, bundled with esbuild; the files are
packed together with zstd, which fzstd unpacks. `make webapp` installs both
there the first time).

## Game Boy settings

`gb/config.txt` on the SD card (`make sdcard` puts a sample there, which
starts the SRAM test ROM):

```
rom = tetris.gb      # a file in gb/, or a full path such as SD:/roms/tetris.gb
system = auto        # auto, dmg, cgb, sgb or gba
palette = auto       # DMG game on cgb or gba: auto, or a combo such as left+b
```

- `system = auto` reads header byte `0x143`: games that support the Game
  Boy Color run as one, everything else on an original Game Boy (`dmg`).
  `dmg` or `sgb` with a Game Boy Color-only game is an error.
- `cgb` runs an original Game Boy game the way a real Game Boy Color does:
  its boot ROM colours it in from a table of titles.
- `palette` applies only then. `auto` takes the boot ROM's choice. A combo
  such as `left+b` is held during the boot animation, as on a real Game Boy
  Color, and released when the game starts.
- `sgb` is a Super Game Boy: the game's SGB palettes, but no border.
  `gba` is a Game Boy Advance running a Game Boy Color game.
- If the file or the ROM is missing or wrong, the ACT LED blinks 6 times in a
  row and the reason is in `log.txt`.

## Requirements

Builds on macOS (Apple silicon) and on Linux (x86_64 or arm64). Install
the basic tools, which most systems already have:

| System | Command |
|--------|---------|
| macOS | `xcode-select --install` |
| Debian, Ubuntu, Raspberry Pi OS (64-bit) | `sudo apt install build-essential git rsync curl xz-utils zip unzip` |
| Fedora | `sudo dnf install make gcc gcc-c++ git rsync curl xz patch zip unzip` |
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
firmware is downloaded the first time too. The boot ROMs and the test ROM
are committed built; only rebuilding them needs RGBDS 0.6 or newer
(`brew install rgbds`, or the distribution's `rgbds` package): `make bootroms`
downloads SameBoy's source and builds them, `make testrom` assembles
`testrom/sramtest.asm`.

Tested on macOS with GCC 15.3.rel2, Node.js 24.1 and RGBDS 1.0.4. Linux is
untested on a real machine; the macOS test builds on a case-sensitive
volume, with the downloaded tools and only the system's own commands.

## Build

```bash
git submodule update --init
git -C external/circle-stdlib submodule update --init libs/circle libs/circle-newlib
git -C external/gambatte-speedrun submodule update --init
git -C external/picodrive submodule update --init cpu/cyclone pico/sound/emu2413
make setup          # once: newlib + Circle for each Pi model, in stdlib/ (slow)
make sdcard         # kernels, config, firmware and gb/ in build/sdcard/
make check          # optional: type-checks the TypeScript (installs TypeScript)
```

Copy `build/sdcard/*` to a FAT32-formatted SD card, then put the game in
`gb/` and its file name in `gb/config.txt`.

### Options

| Variable      | Values                         | Default            |
|---------------|--------------------------------|--------------------|
| `SYSTEM`      | `gb`, `neogeo`, `snes`, `md`   | `gb`               |
| `AUDIO`       | `auto`, `hdmi`, `pwm`, `none`  | `auto` (headphone jack, plus HDMI with an HDMI display) |
| `PROFILE`     | `0`, `1`                       | `0`                |
| `SCALETEST`   | `0`, `1`                       | `0`                |
| `MODELS`      | `1`, `2`, `3`, `4` (Circle's RASPPI) | `1 2 4`          |
| `GAMBATTE_OPT` | compiler flags for libgambatte | `-O3 -fomit-frame-pointer` (`src/Makefile`) |

`AUDIO=none` is for running in QEMU, which has no PWM or HDMI audio:
`qemu-system-arm -M raspi0 -bios build/kernels/gb-none-profile/kernel.img -serial stdio`
(Pi 1 kernel, built with `PROFILE=1` too, as only those log to the serial port). QEMU cannot run the 32-bit Pi 2, 3 and 4 kernels as they are:
it does not park the extra cores or set the timer the way the Pi firmware
does, and it cannot start the Pi 3 and 4 CPUs in 32-bit mode.

Kernels go to `build/kernels/<system>-<audio>/`, one per model; each model
and option set compiles in its own directory under `build/obj/`.
`MODELS=1` builds only the Pi 1 kernel, which is quicker while working on
the code.

- Put your own defaults in `config.local.mk` (not tracked).

## Profiling

Build with `make sdcard PROFILE=1 ...`. From 30 s after boot the kernel samples
the CPU 10,000 times a second for 60 s. Only gameplay counts, so be past the
title screen and menus by then. It then
writes `profile.txt` to the SD card and blinks the LED quickly ten times. Put
the card back in the Mac and run:

```bash
node tools/profile-report.ts /Volumes/GBPI/profile.txt
```

It needs the kernel's `.elf` from the same build, by default
`build/kernels/gb-auto-profile/kernel.elf` (the Pi 1's; pass `kernel7.elf` or
`kernel7l.elf` as a second argument for a profile taken on a Pi 2/3 or 4). The serial log also shows
per-frame times for each part of the main loop every 5 s.

## Hardware

- **Models:** Raspberry Pi 1 (A, B, A+, B+), Zero and Zero W, Pi 2, Pi 3,
  Zero 2 W, Pi 4 and Pi 400. The card holds one kernel per chip family
  (`kernel.img`, `kernel7.img`, `kernel7l.img`) and the firmware for all of
  them, and the Pi starts the one it needs, so the same card works in any of
  them. The Pi 5 is not supported: Circle runs it only in 64-bit mode, and
  the Neo Geo CPU cores are 32-bit ARM assembly.
- **Display:** HDMI, or the composite (analog) out when no HDMI display is
  connected at power-on; the same kernel does both. The kernel finds out
  which one the firmware chose and sizes the framebuffer to the display's
  aspect ratio, and the GPU scales it to the whole screen with
  nearest-neighbour scaling. HDMI runs at 1280x720, where the Game Boy's
  256x144 framebuffer is exactly 5x. Composite is 4:3, NTSC by default; set
  `sdtv_mode=2` in `config.txt` for PAL. The Pi 1 B has an RCA socket;
  the A+, B+, 2, 3 and 4 have composite on the 3.5 mm jack (a TRRS cable);
  the Zero has two solder pads. The Pi 4's composite out is turned on in
  `config.txt` (`enable_tvout=1`).
- **CRT border:** on composite the picture is drawn smaller, with a black
  border of 6 % of its size on each side, so the TV's bezel does not hide
  its edges. Set `border=N` (0 to 20, percent per side) in `cmdline.txt`
  to change it; HDMI always shows the whole picture.
- **Integer scaling:** normally the picture is scaled to fit the border, so on
  composite some of its rows get more TV lines than others. With `integer=1`
  in `cmdline.txt` every row is exactly one line, and the width follows in
  proportion. The border is then what is left over, so `border` is ignored:
  the 224-row systems fill 93 % of the height, as the real consoles do, but
  the Game Boy only 60 %. `picwidth=N` (50 to 200, default 100) then sets the
  width in percent of the right one. What gets wider than the screen is cut
  off, as much on each side: at `picwidth=133` that is about a fifth of the
  picture on all but the Game Boy. The signal has 720 pixels per line, so at
  most widths some of the game's pixels get one more than others.
  `picwidth=Nx` gives each exactly N: 1 to 4 for the Game Boy, 1 or 2 for the
  others. `2x` is closest to the right proportions: 98 % of the right width
  for the Mega Drive, 89 % for the Game Boy and Neo Geo, 78 % for the SNES.
  `3x` on the Game Boy is the same as `picwidth=133`. The normal signal is
  interlaced (480i): the two fields are half a line apart, so the picture may
  flicker a little. `sdtv_mode=16` in `config.txt` gives 240p instead, where
  every field is drawn on the same lines, as the real consoles do. Use it only
  with `integer=1`: the other pictures have more than 240 rows, and would lose
  some.
- **Why the width cannot be scaled freely:** a TV line has no pixels of its
  own, since the beam sweeps across it continuously. The Pi's video output
  does: it sends 720 pixels per line at a fixed 13.5 MHz, and a pixel of the
  game can only change colour where one of them starts. At `picwidth=100` a
  Game Boy pixel should be 2.25 of them wide, so three out of four get 2 and
  the fourth gets 3, which shows as uneven columns, most of all when the
  picture scrolls. Only a whole number (`picwidth=Nx`) makes them all equal
  with sharp edges (`scaling_kernel=8` in `config.txt`). The old consoles did
  not have this problem, as each sent its pixels at a rate of its own; the
  Pi's firmware has no known setting for it.
- **Sharp and blended scaling:** `picwidth=Tns` with `integer=1` sets how long
  each pixel of the game lasts, in nanoseconds with up to one decimal, from 75
  to 400, and a picture wider than the screen is cut off here too. A SNES has
  186.2, a Mega Drive 149.0 and a Neo Geo 166.7, which also gives the Game Boy
  the right proportions. The widths are met within 1 %. The GPU resamples the
  lines through a low-pass filter at 3.5 MHz (4.3 MHz with a PAL signal), so
  the edges are softer, but less of the picture gets mixed up with the NTSC signal's colours. With
  `sharp=1` as well it only averages what each pixel of the signal covers, so
  just the ones where two of the game's pixels meet get a mixed colour. Every
  row is drawn twice: the firmware counts 480 lines even for 240p, and would
  blur the rows as well if it had to scale them. The kernel gives the filter
  to the firmware (the command `scaling_kernel`). If the firmware does not
  accept it, `log.txt` says so, and the GPU averages repeated pixels instead
  (method 2 below), which is slower.
- **Comparing the scaling methods:** `make webapp SCALETEST=1` makes a
  separate page, `build/webapp/game-card-builder-scaletest.html`, whose
  cards can change the method on composite while the game runs: hold Select
  (Backspace on a keyboard) and press right or left. The width stays the one
  the card was made with, and the lines are always exact.
  1. The nearest pixel: as `picwidth=100`.
  2. Every pixel repeated until the framebuffer is over 1.5 times as wide as
     the signal, for the GPU to shrink. That is meant to make it average.
  3. Averaged by the CPU: what 2 should look like if the firmware averages.
  4. Low-pass filter at 5 MHz, by the CPU. It leaves faint outlines next to
     sharp edges, which are lost where they would be darker than black, so a
     single bright pixel on black can vary by up to 7 % (1 % with 3).
  5. Low-pass filter at 3.5 MHz, by the CPU: softer, but less of the picture
     gets mixed up with the NTSC signal's colours.
  6. Exact pixels: as the closest `picwidth=Nx`.
  7. PPF, the GPU's normal resampling, with a bicubic filter: even columns,
     but the softest edges of the GPU's methods.
  8. PPF with every pixel repeated first, as often as fits in 1080 pixels:
     as 7, with sharper edges.
  9. As 4, by the GPU's PPF: costs the CPU nothing.
  10. As 5, by the GPU's PPF.
  11. As 9, with every row drawn twice. The firmware counts 480 lines even
      for 240p, so with 240 rows it also scales the height, and the filter
      then blurs the rows of 7 to 10.
  12. As 10, with every row drawn twice: this is `picwidth=166.6ns`,
      Blended on the builder page.
  13. As 7, with every row drawn twice.
  14. As 8, with every row drawn twice.
  15. What 2 and 3 are meant to look like, by the GPU's PPF, with every row
      drawn twice: this is `sharp=1` as well, Sharp on the builder page.

  7 to 15 change the GPU's filter while the kernel runs (the firmware
  command `scaling_kernel`) and the others change it back. The label says
  "FILTER NOT SET" if the firmware does not accept it. `log.txt` on the card
  has what the firmware answered at the start.

  The name is shown for 4 seconds, with the number of screen refreshes that
  came without a new picture since the change. On a Pi 1, 3 to 5 are too slow
  for a SNES game, and 2 is in heavy scenes.
- **Sound:** the 3.5 mm headphone jack always, and HDMI as well when the
  display is on HDMI (`AUDIO=auto`). With HDMI in use both run at 48 kHz,
  else the jack runs at 32 kHz. `AUDIO=hdmi` or `AUDIO=pwm` picks only one.
- **Input:** USB gamepad or USB keyboard (hot-pluggable).
  - Gamepad: the first time a pad is plugged in, a button setup screen
    asks for each button in turn (up, down, left, right, A, B, ..., start)
    while the game waits. Press the control you want for the one shown.
    Pressing one that is already used leaves the function unassigned, for
    pads with fewer buttons. The result is saved as
    `keymap-<system>-<vendor>-<product>.txt` in the root of the SD card,
    one file per pad model, for example `keymap-neogeo-0e8f-3013.txt`.
    Delete the file to run the setup again, or edit it: each line is
    `<function> = button N`, `axis N +` or `-`, `hat 1 up` (`down`,
    `left`, `right`) or `none`.
  - Keyboard: arrows; Z = B; X = A; Enter = Start; Right Shift or
    Backspace = Select. The SNES kernel also uses A = Y, S = X, Q = L and
    W = R; the Mega Drive's keys are [below](#mega-drive).
- **Log:** `log.txt` on the SD card. `PROFILE=1` builds also log to the serial
  port, 115200 8N1 on GPIO 14 (TX) and 15 (RX).

## Neo Geo

`make SYSTEM=neogeo sdcard` builds a Neo Geo MVS kernel instead, with
[GnGeo-Pi](https://github.com/ymartel06/GnGeo-Pi) 0.8.5 and its ARM assembly
CPU cores: Cyclone (68000) and DrZ80 (Z80). It is for personal use only (see
[Licence](#licence)).

The game is not built in. It is read from the SD card, so it can be
swapped without rebuilding:

```
neogeo/config.txt       "game = <file>": the game's zip in neogeo/ (or a full
                        SD: path); without this file, game.zip
neogeo/<game>.zip       the game: a complete, non-merged MAME-style set
neogeo/neogeo.zip       the BIOS (000-lo.lo, sfix.sfix or sfix.sfx, sp-s2.sp1)
neogeo/gngeo_data.zip   GnGeo's driver list (make sdcard copies it)
neogeo/save/            NVRAM (<game>.nv) and the memory card, created on demand
```

- The driver is detected from the CRCs of the files in the game's zip, matched
  against the 237 games GnGeo 0.8.5 knows. A clone (for example `mslugx`)
  is found the same way, as long as its set is non-merged. A separate parent
  zip next to it (`neogeo/mslug.zip`) is also used if present.
- The whole set is loaded into RAM, so games over about 400 MB do not fit.
- The machine is an MVS (arcade) with the European BIOS; the 304x224 picture
  sits in a 398x224 (16:9) framebuffer on HDMI; on composite it gets the
  CRT border (see [Hardware](#hardware)).
- The YM2610 sound runs at 32 kHz when HDMI is in use, else at 22.05 kHz.
- Controls: the gamepad's are chosen in the button setup (A, B, C, D,
  start, coin). Keyboard: Z, X, A, S = A, B, C, D; Enter = Start;
  Backspace or Right Shift = Coin. Player 2 is not connected.
- NVRAM and the memory card are written to `neogeo/save/` about a second
  after they stop changing.
- If the game cannot be loaded, the ACT LED blinks 6 times in a row and the
  reason is in `log.txt` on the SD card.

## SNES

`make SYSTEM=snes sdcard` builds a SNES kernel instead, with
[Snes9x 2002](https://github.com/libretro/snes9x2002) (Snes9x 1.39 tuned for
ARM handhelds; its ARM-optimised renderer is used, its CPU and sound cores in
C). The build copies its sources and makes their ARM inline assembly safe
for GCC 15 (`tools/snes9x-asm.ts`): as written, it changes registers it
declares as unchanged, which crashes the optimised code. It is for
personal use only (see [Licence](#licence)).

```
snes/config.txt         "rom = <file>": the ROM in snes/ (or a full SD: path);
                        without this file, game.sfc
snes/<game>.sfc         the game (.sfc or .smc, with or without the 512-byte
                        copier header)
snes/save/              cartridge RAM (<game>.srm), created on demand
```

- Cartridge games with extra chips (SA-1, Super FX, DSP-1, C4, S-RTC) run
  as far as Snes9x 2002 manages them; the Super FX ones need a fast Pi. Satellaview (BS-X) downloads
  are not; the builder page refuses them.
- The picture has the SNES's wide (8:7) pixels, so it fills a TV's width
  as on a real SNES: 256x224 in a 352x224 framebuffer on 16:9 HDMI,
  stretched by the GPU; on composite it gets the CRT border. Games
  that use 239 lines lose 7 at the top and 8 at the bottom. Hi-res modes
  (512 pixels wide) are drawn at half width.
- PAL (50 Hz) versions run at their right speed too, smoothest on a 50 Hz
  display, as with the Mega Drive.
- Sound is mixed at 32 kHz for both outputs.
- Controls: the gamepad's are chosen in the button setup (A, B, X, Y, L, R,
  start, select). Keyboard: Z, X, A, S = B, A, Y, X; Q, W = L, R; Enter =
  Start; Backspace or Right Shift = Select. Player 2 is not connected.
- The cartridge RAM is written to `snes/save/` about a second after it stops
  changing. `.srm` files from other Snes9x versions load as they are.
- Speed on the Pi 1 and Zero is not measured yet; the Pi 2 and later should
  have power to spare.

## Mega Drive

`make SYSTEM=md sdcard` builds a Mega Drive (Genesis) kernel instead, with
[PicoDrive](https://github.com/libretro/picodrive) and all its ARM assembly:
the Cyclone (68000) and DrZ80 (Z80) CPU cores, the renderer, the memory
handlers and the YM2612. It is for personal use only (see [Licence](#licence)).

```
md/config.txt           "rom = <file>": the ROM in md/ (or a full SD: path);
                        without this file, game.md
                        "pad = 6" or "pad = 3": the controller's buttons
md/<game>.md            the game (.md, .gen or .bin, or an interleaved .smd)
md/save/                cartridge RAM or EEPROM (<game>.srm), created on demand
```

- Mega Drive cartridges only, including Virtua Racing with its SVP chip
  (which wants a fast Pi: the chip is interpreted). 32X, Mega-CD, Master
  System and Sega Pico games are not supported.
- The picture is as wide as on a TV: 320x224 in a 440x224 framebuffer on
  16:9 HDMI, stretched by the GPU; on composite it gets the CRT border.
  Games and screens in the 256-pixel mode are smoothed to the same width.
  PAL games that use 240 lines lose 8 at the top and at the bottom.
- A game that has a US version in it runs as one, at 60 Hz. PAL-only games
  run at their right 50 Hz speed. The builder page makes the Pi send them at
  50 Hz (`sdtv_mode=2` or, for 288p, `18`, and `hdmi_mode=19`). On a 60 Hz
  display every sixth refresh repeats a picture, so scrolling is a little less
  smooth.
- Sound is rendered at 48 kHz when HDMI is in use, else at 32 kHz, which
  leaves more time for the game.
- Controls: the gamepad's are chosen in the button setup (A, B, C, X, Y, Z,
  start, mode). Keyboard: A, Z, X = A, B, C; Q, S, W = X, Y, Z; Enter = Start;
  Backspace or Right Shift = Mode. Player 2 is not connected.
- A few older games misread the 6-button pad. Set `pad = 3` for them.
- The cartridge RAM is written to `md/save/` about a second after it stops
  changing. `.srm` files from PicoDrive in RetroArch load as they are.
- So far tested only in QEMU with a homemade test ROM, not with commercial
  games or on a real Pi; its speed on the Pi 1 and Zero is not measured.

## Saves

Saves go to `saves/<TITLE>-<ROMCRC>.sav` on the SD card, one per game. The kernel checks
SRAM twice a second and writes about a second after the game stops changing
it. The file holds two alternating slots, each with a CRC, so pulling the
power during a write keeps the previous save.

The Pi has no real-time clock. Games with a cartridge clock (MBC3 RTC) see
the time continue only while powered.

## Test ROM

`testrom/sramtest.asm` (committed built as `testrom/sramtest.gb`) shows:

- **Row 4:** a 16-bit counter in SRAM, in binary (dark = 1). It goes up by
  one on every boot and on every press of A.
- **Row 8:** live buttons: Down Up Left Right Start Select B A.

A counter that keeps increasing across power cycles means SRAM persistence
works.

## Layout

```
Makefile, config.mk     build entry point and options
src/                    Circle kernel
  kernel.*              hardware setup and main loop
  emulator.*            gambatte setup: ROM, system, boot ROM, sound, palette combo
  gb/                   gb/config.txt reader, .incbin of the boot ROMs,
                        crc32() in place of zlib
  video.*  audio.*      framebuffer and sound output
  input.*  sram.*       USB input and save persistence
  keymapmenu.*          button setup screen
  neogeo/               GnGeo frontend (SYSTEM=neogeo): CNeoGeo, frame loop,
                        SDL and zlib stand-ins
  snes/                 Snes9x 2002 frontend (SYSTEM=snes): CSnes, and
                        snes_glue.c in place of the core's libretro glue
  md/                   PicoDrive frontend (SYSTEM=md): CMegaDrive, and
                        md_glue.c in place of the core's libretro frontend
  system.h              CONFIG_NEOGEO, CONFIG_SNES, CONFIG_MD, CONFIG_GB
bootroms/               SameBoy's boot ROMs, built (make bootroms rebuilds them)
testrom/                SRAM and input test ROM (RGBDS), source and built ROM
patches/                Pi-specific changes, applied to copies at build time: the GnGeo
                        core, and Circle's FatFs (fatfs-contiguous.patch: one SD command
                        for clusters that follow each other on the card, about 3x faster
                        Neo Geo loading)
                        (src/Makefile also rewrites DrZ80's SWP instructions, which the
                        Pi 4's ARMv8 CPU lacks)
stdlib/                 circle-stdlib built per Pi model by make setup (not tracked)
tools/                  profile-report.ts, configure-stdlib.ts, snes9x-asm.ts; webapp/,
                        the builder page
sdcard/                 config.txt and cmdline.txt for the boot partition, gb/config.txt,
                        snes/config.txt, md/config.txt
external/gambatte-speedrun  submodule (libgambatte in its gambatte_core submodule)
external/circle-stdlib  submodule, v21 (pins Circle)
external/gngeo          submodule, GnGeo-Pi (GnGeo 0.8.5 with Cyclone and DrZ80)
external/snes9x2002     submodule, libretro's Snes9x 2002
external/picodrive      submodule, libretro's PicoDrive (Cyclone and emu2413 in its own)
```

## Licence

This is a free, non-commercial project with all its source public. The source
in this repository is under the MIT licence (`LICENSE`), except the patches in
`patches/`, which change other projects' code and come under those projects'
licences, and SameBoy's boot ROMs (`bootroms/LICENSE`, also MIT).

The kernels built from it are another matter, as they link parts whose licences
conflict: Circle and circle-stdlib are GPLv3, which allows no further
restrictions, but

- **Game Boy:** libgambatte is GPL version 2 only, which cannot be combined
  with GPLv3.
- **Neo Geo:** MAME's YM2610 sound code, DrZ80 and GnGeo's copy of Cyclone are
  non-commercial. (GnGeo itself is GPLv2 or later and allows such linking.)
- **SNES:** Snes9x is non-commercial, and "freeware for PERSONAL USE only".
- **Mega Drive:** PicoDrive and DrZ80 are non-commercial.

Read strictly, no licence therefore covers passing on a finished kernel, or the
builder page, which contains them all. Building them for your own use is not
affected. Never sell them, or cards with them on.

**[LICENSES.md](LICENSES.md)** lists every part with its authors, licence and
links, and explains the conflict and how we see it.

**Do you hold rights in any of this, and object to how it is used?**
[Open an issue](https://github.com/dalton-tulou/rpi-game-card-builder/issues/new?title=Licence%20objection)
and we will act on it: see [how to object](LICENSES.md#if-you-hold-rights-and-object).
