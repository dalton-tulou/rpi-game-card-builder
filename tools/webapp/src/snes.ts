// SNES cartridge header (at 0x7FC0 in LoROM games, 0xFFC0 in HiROM games,
// after a 512-byte copier header if the file has one)

export interface SNESHeader {
	title: string;
	hiROM: boolean;
	/** A PAL (50 Hz) game: it runs at the display's 60 Hz, a little fast */
	pal: boolean;
	/** Battery-backed cartridge RAM in bytes (0: no saves) */
	sramSize: number;
	/** The file starts with a 512-byte copier header */
	copierHeader: boolean;
	/** A Satellaview (BS-X) download, which Snes9x 2002 cannot run */
	satellaview: boolean;
}

export const MAX_SNES_ROM_SIZE = 8 * 1024 * 1024; // the kernel's limit

const SNES_NAME = /\.(sfc|smc|swc|fig)$/i;

/** How much a header candidate at `base` looks like the real one */
function score(rom: Uint8Array, base: number, hiROM: boolean): number {
	if (base + 0x40 > rom.length) return -1;
	let s = 0;
	const complement = rom[base + 0x1c] | (rom[base + 0x1d] << 8);
	const checksum = rom[base + 0x1e] | (rom[base + 0x1f] << 8);
	if ((complement ^ checksum) === 0xffff) s += 4;
	const map = rom[base + 0x15] & 0xef; // ignore the FastROM bit
	if (map === (hiROM ? 0x21 : 0x20) || (hiROM && map === 0x25)) s += 2;
	// Satellaview headers keep the map mode three bytes on
	if (isSatellaview(rom, base)) s += 2;
	let printable = 0;
	for (let i = 0; i < 21; i++) {
		const c = rom[base + i];
		if (c >= 0x20 && c < 0x7f) printable++;
	}
	if (printable >= 16) s += 1;
	// The reset vector points into ROM ($8000-$FFFF)
	if (rom[base + 0x3d] >= 0x80) s += 1;
	return s;
}

function isSatellaview(rom: Uint8Array, base: number): boolean {
	const m = rom[base + 0x18];
	return rom[base + 0x1a] === 0x33 && (m === 0x20 || m === 0x21 || m === 0x30 || m === 0x31) &&
		((rom[base + 0x1c] | (rom[base + 0x1d] << 8)) ^ (rom[base + 0x1e] | (rom[base + 0x1f] << 8))) === 0xffff;
}

/** The header, or null if this is not a SNES ROM */
export function parseSNESHeader(rom: Uint8Array, fileName = ''): SNESHeader | null {
	const copierHeader = rom.length % 1024 === 512;
	const off = copierHeader ? 512 : 0;
	if (rom.length - off < 0x8000) return null;
	const lo = score(rom, off + 0x7fc0, false);
	const hi = score(rom, off + 0xffc0, true);
	const hiROM = hi > lo;
	const best = Math.max(lo, hi);
	// A file named as a SNES ROM needs less proof
	if (best < (SNES_NAME.test(fileName) ? 3 : 6)) return null;

	const base = off + (hiROM ? 0xffc0 : 0x7fc0);
	const satellaview = isSatellaview(rom, base);
	let title = '';
	for (let i = 0; i < (satellaview ? 16 : 21); i++) {
		const c = rom[base + i];
		title += c >= 0x20 && c < 0x7f ? String.fromCharCode(c) : ' ';
	}
	const sram = satellaview ? 0 : rom[base + 0x18];
	return {
		title: title.replace(/\s+/g, ' ').trim(),
		hiROM,
		// As Snes9x 2002 decides it
		pal: !satellaview && rom[base + 0x19] >= 2,
		sramSize: sram > 0 && sram <= 7 ? 1024 << sram : 0,
		copierHeader,
		satellaview,
	};
}
