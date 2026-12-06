// GnGeo's driver database (rom/*.drv in gngeo_data.zip), as the kernel reads
// it in neo_glue.c: parse_drv() and detect_driver().

export interface DriverRom {
	file: string;
	region: number;
	crc: number;
	size: number;
}

export interface Driver {
	name: string;
	parent: string;
	longName: string;
	year: number;
	roms: DriverRom[];
}

/** Region numbers of BIOS files, which come from neogeo.zip (roms.h) */
export const BIOS_REGIONS = [0, 5, 7];

export function isBiosRegion(region: number): boolean {
	return BIOS_REGIONS.includes(region);
}

function cString(b: Uint8Array, start: number, len: number): string {
	let end = start;
	while (end < start + len && b[end] !== 0) end++;
	return new TextDecoder('latin1').decode(b.subarray(start, end));
}

export function parseDrv(b: Uint8Array): Driver | null {
	const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
	if (b.length < 32 + 32 + 128 + 4 + 40 + 4) return null;
	let p = 0;
	const name = cString(b, p, 32); p += 32;
	const parent = cString(b, p, 32); p += 32;
	const longName = cString(b, p, 128); p += 128;
	const year = v.getUint32(p, true); p += 4;
	p += 40; // romsize[10]
	const count = v.getUint32(p, true); p += 4;
	if (count > 32) return null;
	const roms: DriverRom[] = [];
	for (let i = 0; i < count; i++) {
		if (p + 32 + 1 + 16 > b.length) return null;
		const file = cString(b, p, 32); p += 32;
		const region = b[p++];
		p += 8; // src, dest
		const size = v.getUint32(p, true); p += 4;
		const crc = v.getUint32(p, true); p += 4;
		roms.push({ file, region, crc, size });
	}
	return { name, parent, longName, year, roms };
}

export interface Detection {
	/** The driver the kernel will pick, if any */
	driver?: Driver;
	/** Without a complete match: the closest driver and the files it lacks */
	closest?: Driver;
	missing?: DriverRom[];
}

/** The kernel's rule: every non-BIOS file present; most files wins */
export function detectDriver(drivers: Driver[], crcs: Set<number>): Detection {
	let best: Driver | undefined;
	let bestTotal = 0;
	let closest: Driver | undefined;
	let closestScore = 0;
	let closestMissing: DriverRom[] = [];
	for (const d of drivers) {
		if (d.name === 'neogeo') continue; // the BIOS's own entry, not a game
		const game = d.roms.filter((r) => !isBiosRegion(r.region));
		if (game.length === 0) continue;
		const missing = game.filter((r) => !crcs.has(r.crc));
		if (missing.length === 0) {
			if (game.length > bestTotal) {
				best = d;
				bestTotal = game.length;
			}
		} else {
			const score = (game.length - missing.length) / game.length;
			if (score > closestScore) {
				closest = d;
				closestScore = score;
				closestMissing = missing;
			}
		}
	}
	if (best) return { driver: best };
	if (closest && closestScore >= 0.5) return { closest, missing: closestMissing };
	return {};
}
