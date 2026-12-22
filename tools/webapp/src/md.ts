// Mega Drive cartridge header (at 0x100), in plain images and in
// interleaved .smd ones (a 512-byte header, then 16 KB blocks with the odd
// bytes first)

export interface MDHeader {
	title: string;
	/** Runs as a PAL (50 Hz) console: no US or Japanese version in it */
	pal: boolean;
	/** The header declares battery-backed RAM or an EEPROM */
	saves: boolean;
	/** An interleaved .smd image */
	interleaved: boolean;
	/** Made for an add-on or console the kernel does not emulate */
	unsupported?: '32X' | 'Pico';
}

export const MAX_MD_ROM_SIZE = 8 * 1024 * 1024; // the kernel's limit

const MD_NAME = /\.(md|gen|smd)$/i;

const latin1 = (b: Uint8Array) => String.fromCharCode(...b);

/** The first 512 bytes of the ROM, as the console sees them */
function start(rom: Uint8Array): { head: Uint8Array; interleaved: boolean } {
	const plain = rom.subarray(0, 0x200);
	if (rom.length < 0x4200 || rom.length % 0x4000 !== 0x200 || latin1(plain.subarray(0x100, 0x104)) === 'SEGA')
		return { head: plain, interleaved: false };
	const head = new Uint8Array(0x200);
	for (let i = 0; i < head.length; i++) head[i] = rom[0x200 + (i & 1 ? 0 : 0x2000) + (i >> 1)];
	return { head, interleaved: true };
}

/** As PicoDrive decides it, with the kernel's order US, Europe, Japan */
function isPAL(region: string): boolean {
	if (/^europe/i.test(region)) return true;
	let support = 0;
	for (const c of region.slice(0, 4)) {
		if (c <= ' ') continue;
		if (/j/i.test(c)) support |= 1;
		else if (/u/i.test(c)) support |= 4;
		else if (/e/i.test(c)) support |= 8;
		else support |= parseInt(c, 16) || 0;
	}
	return (support & 4) === 0 && (support & 8) !== 0;
}

/** The header, or null if this is not a Mega Drive ROM */
export function parseMDHeader(rom: Uint8Array, fileName = ''): MDHeader | null {
	if (rom.length < 0x4000) return null;
	const { head, interleaved } = start(rom);
	const system = latin1(head.subarray(0x100, 0x110));
	if (!/^ ?SEG/.test(system)) {
		// A few games lack the header: go by the name, and a reset
		// vector that points into the ROM
		const reset = ((head[5] << 16) | (head[6] << 8) | head[7]) >>> 0;
		if (!MD_NAME.test(fileName) || reset < 8 || reset >= rom.length || reset & 1) return null;
	}
	const name = (at: number) => latin1(head.subarray(at, at + 48)).replace(/[^\x20-\x7e]/g, ' ').replace(/\s+/g, ' ').trim();
	return {
		title: name(0x150) || name(0x120),
		pal: isPAL(latin1(head.subarray(0x1f0, 0x200))),
		saves: latin1(head.subarray(0x1b0, 0x1b2)) === 'RA',
		interleaved,
		...(system.startsWith('SEGA 32X') ? { unsupported: '32X' as const } : system.startsWith('SEGA PICO') ? { unsupported: 'Pico' as const } : {}),
	};
}
