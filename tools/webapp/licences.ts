// Writes LICENSES.txt, which goes with the kernels on the builder page and on every card: the
// notices and licence texts of all that is linked into them, taken from the sources they are
// built from. A missing file or notice stops the build.

import { execFileSync } from 'child_process';
import { readFileSync } from 'fs';
import { join } from 'path';

const REPOSITORY = 'https://github.com/dalton-tulou/rpi-game-card-builder';

interface Part {
	title: string;
	url?: string;
	/** Files with the whole text */
	texts?: string[];
	/** Source files whose opening comment is the notice */
	notices?: string[];
	note?: string;
}

const CIRCLE = 'external/circle-stdlib/libs/circle';
const NEWLIB = 'external/circle-stdlib/libs/circle-newlib';
const GNGEO = 'external/gngeo/gngeo';
const PICO = 'external/picodrive';
const SNES9X = 'external/snes9x2002';

const PARTS: Part[] = [
	{ title: 'Raspberry Pi Game Card Builder', url: REPOSITORY, texts: ['LICENSE'] },
	{
		title: 'All kernels: Circle and circle-stdlib',
		url: 'https://github.com/rsta2/circle and https://github.com/smuehlst/circle-stdlib',
		notices: [`${CIRCLE}/lib/sysinit.cpp`],
		note: 'Circle: Copyright (C) R. Stange and contributors. circle-stdlib: Copyright (C) Stephan Mühlstrasser and\ncontributors. Under the GNU General Public License version 3, whose text follows.',
		texts: [`${CIRCLE}/LICENSE`],
	},
	{ title: 'All kernels: SD card driver, in Circle', notices: [`${CIRCLE}/addon/SDCard/emmc.cpp`] },
	{ title: 'All kernels: FatFs, in Circle (changed: see patches/fatfs-contiguous.patch)', texts: [`${CIRCLE}/addon/fatfs/LICENSE.txt`] },
	{
		title: 'All kernels: newlib and libgloss, for Circle',
		url: 'https://github.com/smuehlst/circle-newlib',
		texts: [`${NEWLIB}/COPYING.NEWLIB`, `${NEWLIB}/COPYING.LIBGLOSS`],
	},
	{
		title: 'All kernels: libgcc and libstdc++, from GCC',
		url: 'https://gcc.gnu.org',
		note: 'Copyright (C) Free Software Foundation, Inc. Under the GNU General Public License version 3 or later (its\ntext is above) with the GCC Runtime Library Exception: https://www.gnu.org/licenses/gcc-exception-3.1.html',
	},
	{
		title: 'Game Boy kernel: libgambatte, from gambatte-speedrun',
		url: 'https://github.com/pokemon-speedrunning/gambatte-speedrun',
		notices: ['external/gambatte-speedrun/gambatte_core/libgambatte/src/gambatte.cpp'],
		texts: ['external/gambatte-speedrun/gambatte_core/COPYING'],
	},
	{ title: "Game Boy kernel: SameBoy's boot ROMs", texts: ['bootroms/LICENSE'] },
	{
		title: 'SNES kernel: Snes9x 2002 (changed: see tools/snes9x-asm.ts)',
		url: 'https://github.com/libretro/snes9x2002',
		notices: [`${SNES9X}/src/spc700.c`, `${SNES9X}/libretro/libretro-common/streams/memory_stream.c`],
	},
	{
		title: 'Mega Drive kernel: PicoDrive',
		url: 'https://github.com/libretro/picodrive',
		notices: [`${PICO}/pico/pico.c`],
		texts: [`${PICO}/COPYING`, `${PICO}/AUTHORS`],
	},
	{ title: 'Mega Drive kernel: Cyclone 68000, in PicoDrive (used under the MAME licence)', texts: [`${PICO}/cpu/cyclone/License.txt`] },
	{ title: 'Mega Drive kernel: DrZ80, in PicoDrive', notices: [`${PICO}/cpu/DrZ80/drz80.S`] },
	{ title: 'Mega Drive kernel: SH-2 core by Juergen Buchmueller, in PicoDrive', notices: [`${PICO}/cpu/sh2/mame/sh2.c`] },
	{ title: 'Mega Drive kernel: SVP emulation, in PicoDrive', notices: [`${PICO}/pico/carthw/svp/ssp16.c`] },
	{
		title: 'Mega Drive kernel: code from Genesis Plus GX, in PicoDrive',
		notices: [`${PICO}/pico/cd/gfx.c`, `${PICO}/pico/cd/cdc.c`, `${PICO}/pico/cd/cdd.c`, `${PICO}/pico/carthw/eeprom_spi.c`],
	},
	{ title: 'Mega Drive kernel: emu2413, in PicoDrive', texts: [`${PICO}/pico/sound/emu2413/LICENSE`] },
	{ title: 'Mega Drive kernel: zlib, in PicoDrive', notices: [`${PICO}/zlib/zlib.h`] },
	{
		title: "Neo Geo kernel: GnGeo, with MAME's YM2610 code, Cyclone and DrZ80 (changed: see patches/gngeo-core.patch)",
		url: 'https://github.com/ymartel06/GnGeo-Pi',
		notices: [`${GNGEO}/src/video.c`, `${GNGEO}/src/ym2610/ym2610.c`, `${GNGEO}/src/cyclone/Cyclone.s`, `${GNGEO}/src/drz80/DrZ80.s`],
		texts: [`${GNGEO}/COPYING`, `${GNGEO}/AUTHORS`],
	},
	{
		title: 'On the card: Raspberry Pi firmware',
		url: 'https://github.com/raspberrypi/firmware',
		texts: [`${CIRCLE}/boot/LICENCE.broadcom`],
	},
	{ title: 'On the builder page: fzstd', url: 'https://github.com/101arrowz/fzstd', texts: ['tools/webapp/node_modules/fzstd/LICENSE'] },
	{ title: 'On the card: Pi 4 ARM stub', notices: [`${CIRCLE}/boot/armstub/armstub7.S`] },
	{
		title: 'On the card: device trees (*.dtb), from the Linux kernel',
		url: 'https://github.com/raspberrypi/linux',
		note: 'Under the GNU General Public License version 2, whose text is above, with libgambatte.',
	},
];

function read(path: string): string {
	const data = readFileSync(path);
	try {
		return new TextDecoder('utf-8', { fatal: true }).decode(data).replace(/\r\n/g, '\n');
	} catch {
		return new TextDecoder('latin1').decode(data).replace(/\r\n/g, '\n');
	}
}

/** The comments that open a source file, up to its first line of code (a few assembler
 * directives may come before the notice) */
export function openingComment(source: string): string {
	const out: string[] = [];
	let block = false;
	for (const line of source.split('\n')) {
		const t = line.trim();
		if (block || t.startsWith('/*')) block = !t.includes('*/', block ? 0 : 2);
		else if (/^\.(text|data|align)\b/i.test(t) && !/copyright/i.test(out.join())) continue;
		else if (t !== '' && !/^(\/\/|;@|@)/.test(t)) break;
		out.push(line.trimEnd());
	}
	return out.join('\n').trim();
}

/** The commit the page is built from; "+ local changes" if the sources differ from it */
export function sourceVersion(root: string): string {
	const git = (...a: string[]) => execFileSync('git', ['-C', root, ...a], { encoding: 'utf8' }).trim();
	try {
		const dirty = git('status', '--porcelain', '--', '.', ':!docs') !== '';
		return git('rev-parse', 'HEAD') + (dirty ? ' + local changes' : '');
	} catch {
		return 'unknown';
	}
}

export function licenceText(root: string, version: string): string {
	const rule = '='.repeat(78);
	let out = `LICENCES OF THE RASPBERRY PI GAME CARD BUILDER AND ITS KERNELS

This is a free, non-commercial project. Do not sell the kernels, or cards or
devices with them on: licences below forbid it.

Source code: ${REPOSITORY}
Built from commit: ${version}
The other projects' sources are its git submodules, at the versions that
commit names, and README.md there says how to build everything.

These licences conflict when the parts are linked together and passed on: GPL
version 3 (Circle) cannot be combined with GPL version 2 only (libgambatte),
nor with non-commercial terms (Snes9x, PicoDrive, DrZ80, MAME's YM2610 code).
None of the authors below has approved or endorsed this use. More about this:
${REPOSITORY}/blob/main/LICENSES.md

If you hold rights in any of this and object to how it is used, open an issue
and we will act on it:
${REPOSITORY}/issues

CONTENTS

${PARTS.map((p) => `- ${p.title}`).join('\n')}
`;
	for (const p of PARTS) {
		out += `\n\n${rule}\n${p.title}\n${p.url ? `${p.url}\n` : ''}${rule}\n`;
		for (const f of p.notices ?? []) {
			const notice = openingComment(read(join(root, f)));
			if (!/copyright|\(c\)/i.test(notice)) throw new Error(`no copyright notice at the top of ${f}`);
			out += `\n${notice}\n`;
		}
		if (p.note) out += `\n${p.note}\n`;
		for (const f of p.texts ?? []) out += `\n${read(join(root, f)).replace(/^\n+|\s+$/g, '')}\n`;
	}
	return out;
}
