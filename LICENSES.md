# Licences

Raspberry Pi Game Card Builder is a free, non-commercial hobby project, and all
its source is public. It is built on other people's work. This page lists that
work and its licences, says openly where those licences conflict, and tells
rights holders [how to object](#if-you-hold-rights-and-object).

## This project's own code

The source in this repository is under the [MIT licence](LICENSE), except:

- `patches/`: changes to other projects' code, under those projects' licences.
- `bootroms/`: SameBoy's boot ROMs, under the [Expat (MIT) licence](bootroms/LICENSE).

The other projects are git submodules, fetched from their own repositories.

## What the kernels are built from

The links to licences go to the exact versions used here. The full texts and
notices go with the kernels, as `LICENSES.txt` on every card, and can be read on
the builder page (`tools/webapp/licences.ts` collects them).

| Part | Used in | Authors | Licence |
|---|---|---|---|
| [Circle](https://github.com/rsta2/circle) | all kernels | R. Stange and contributors | [GPL version 3 or later](https://github.com/rsta2/circle/blob/7a81e1b480fe7d19fc1fc695b89bff0a0848f44b/LICENSE); some parts have their own, such as the SD card driver (John Cronin, MIT) and [FatFs](https://github.com/rsta2/circle/blob/7a81e1b480fe7d19fc1fc695b89bff0a0848f44b/addon/fatfs/LICENSE.txt) (ChaN, BSD-style) |
| [circle-stdlib](https://github.com/smuehlst/circle-stdlib) | all kernels | S. Mühlstrasser and contributors | [GPL version 3](https://github.com/smuehlst/circle-stdlib/blob/4fbab627a86f2bfba1697c1b4d3f310c48be27aa/LICENSE) |
| [newlib, for Circle](https://github.com/smuehlst/circle-newlib) | all kernels | many | [several permissive licences](https://github.com/smuehlst/circle-newlib/blob/5b9ff4ce0c0b2ba6e16a206de4d6891ad6efae22/COPYING.NEWLIB) |
| [libgcc and libstdc++](https://gcc.gnu.org) | all kernels | Free Software Foundation | GPL version 3 or later, with the [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html) |
| [gambatte-speedrun](https://github.com/pokemon-speedrunning/gambatte-speedrun) (libgambatte) | Game Boy | sinamas and contributors | [GPL version 2 only](https://github.com/pokemon-speedrunning/gambatte-speedrun/blob/c931353a3ee8dd464feadbae9806b5c14acfab33/COPYING) |
| [SameBoy](https://github.com/LIJI32/SameBoy) boot ROMs | Game Boy | Lior Halphon | [Expat (MIT)](bootroms/LICENSE) |
| [Snes9x 2002](https://github.com/libretro/snes9x2002) | SNES | Gary Henderson, Jerremy Koot, Ivar, zsKnight, \_Demo\_, Daniel De Matteis and others | [Snes9x licence](https://github.com/libretro/snes9x2002/blob/6ffbf9ef4f0063e1f1b78a40d10c50fc52f2524c/src/copyright.h): non-commercial, "freeware for PERSONAL USE only" |
| [PicoDrive](https://github.com/libretro/picodrive) | Mega Drive | fDave, notaz, irixxxx and [others](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/AUTHORS) | [MAME licence](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/COPYING): non-commercial |
| SH-2 core, in PicoDrive | Mega Drive (linked in, not used) | Juergen Buchmueller | [non-commercial](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/cpu/sh2/mame/sh2.c) |
| SVP emulation, in PicoDrive | Mega Drive | notaz | [BSD, 3 clauses](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/pico/carthw/svp/ssp16.c) |
| Code from Genesis Plus GX, in PicoDrive | Mega Drive | Eke-Eke | [MAME licence](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/pico/cd/gfx.c): non-commercial |
| zlib, in PicoDrive | Mega Drive | Jean-loup Gailly, Mark Adler | [zlib licence](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/zlib/zlib.h) |
| [emu2413](https://github.com/digital-sound-antiques/emu2413), in PicoDrive | Mega Drive (linked in, not used) | Mitsutaka Okazaki | MIT |
| [GnGeo-Pi](https://github.com/ymartel06/GnGeo-Pi) | Neo Geo | Mathieu Peponas and [others](https://github.com/ymartel06/GnGeo-Pi/blob/b94571c6097b67cfc9db5eaffb98cdc8bcb55c6e/gngeo/AUTHORS) | [GPL version 2 or later, with an exception](https://github.com/ymartel06/GnGeo-Pi/blob/b94571c6097b67cfc9db5eaffb98cdc8bcb55c6e/gngeo/COPYING) that allows linking with independent modules under other licences |
| YM2610 sound code from MAME, in GnGeo | Neo Geo | Jarek Burczynski, Tatsuyuki Satoh, MAME development | [MAME licence](https://github.com/ymartel06/GnGeo-Pi/blob/b94571c6097b67cfc9db5eaffb98cdc8bcb55c6e/gngeo/COPYING): non-commercial |
| Cyclone 68000 | Mega Drive, Neo Geo | Dave (fDave), notaz | in PicoDrive: [GPL version 2 or the MAME licence](https://github.com/irixxxx/cyclone68000/blob/3ac7cf1bdeecb60e2414980e8dc72ff092f69769/License.txt), as you choose; the older copy in GnGeo: "free for non-commercial use" |
| DrZ80 | Mega Drive, Neo Geo | Reesy, FluBBa, irixxxx | ["free for non-commercial use"](https://github.com/libretro/picodrive/blob/dbdec263599e9aed2a845899ee7e2c32ee74ef0c/cpu/DrZ80/drz80.S) |

An SD card also holds these files, which are separate from the kernel:

| Part | Authors | Licence |
|---|---|---|
| [Raspberry Pi firmware](https://github.com/raspberrypi/firmware) (`bootcode.bin`, `start*.elf`, `fixup*.dat`) | Broadcom, Raspberry Pi Ltd | [Broadcom licence](https://github.com/raspberrypi/firmware/blob/master/boot/LICENCE.broadcom): may be passed on unmodified, for use with a Raspberry Pi. The text is on the card as `LICENCE.broadcom` |
| Device trees (`*.dtb`) | Linux kernel contributors | [GPL version 2, as the Linux kernel](https://github.com/raspberrypi/firmware/blob/master/boot/COPYING.linux) |
| Pi 4 ARM stub (`armstub7-rpi4.bin`), changed by Circle | Raspberry Pi Ltd | BSD, 3 clauses |
| `gngeo_data.zip`: GnGeo's list of games (Neo Geo only) | GnGeo's authors | comes with GnGeo |

The builder page itself uses [fzstd](https://github.com/101arrowz/fzstd) (Arjun
Barrett, MIT) to unpack all this.

No games and no console makers' BIOS files are included.

## The problem

Each part may be used in a free, non-commercial project like this one. The
trouble comes when they are linked into one kernel and that kernel is passed on:
its licences then ask for things that cannot all be met.

- **All kernels** contain Circle and circle-stdlib. Under GPL version 3 the
  whole kernel must be passed on under that licence, with no further
  restrictions.
- **Game Boy:** libgambatte is under GPL version 2 *only*, which cannot be
  combined with version 3.
- **SNES:** Snes9x does not allow commercial use. That is a further restriction,
  which GPL version 3 does not accept.
- **Mega Drive:** the same goes for PicoDrive, its SH-2 core and DrZ80.
- **Neo Geo:** GnGeo itself allows the combination, but the YM2610 code, DrZ80 and
  its copy of Cyclone are non-commercial, with the same result.

So, read strictly, **no licence covers passing on the finished kernels**, or the
builder page that contains them. Being non-commercial, publishing the source and
crediting everyone does not change that. Building them for your own use is not
affected.

## How we see it

We believe this use is in the spirit in which these projects were shared: it is
free, nothing is sold, all the source is public, and the authors are credited. That
is our own view, and the basis on which the builder page, with the kernels in it,
is offered on the project's website. None of the projects or authors listed here has approved or
endorsed it, and it is not legal advice. If you pass a kernel on, you do so on
your own responsibility.

Whatever you do with the kernels, do not sell them, or cards or devices with them
on: the non-commercial licences forbid it.

## If you hold rights and object

If you hold rights in any of this work and do not want it used this way, tell
us and we will act on it. You do not need a lawyer or a formal notice.

1. [Open an issue](https://github.com/dalton-tulou/rpi-game-card-builder/issues/new?title=Licence%20objection)
   in this project's repository, with "Licence objection" in the title.
2. Say which work it is about, your connection to it, and what you want: for
   example that we stop using it, stop offering a kernel that contains it, or
   correct a credit or a licence.
3. Issues are public. If you would rather talk in private, just write that in
   the issue, without details, and we will arrange another way.

We will take down what you object to while we sort it out, rather than argue
first.

Permissions are just as welcome. If you hold rights in Circle, circle-stdlib or
any of the emulators and are willing to allow this combination, an issue saying
so would help solve the problem above. So are corrections to this page.
