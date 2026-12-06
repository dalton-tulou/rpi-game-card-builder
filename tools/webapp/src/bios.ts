// Neo Geo BIOS files, as the kernel loads them from neogeo.zip
// (roms.c: 000-lo.lo, sfix.sfx or sfix.sfix, sp-s2.sp1 for the MVS BIOS)

import { type Driver, isBiosRegion } from './drivers.ts';
import { baseName, crc32, type Inflate, ZipReader } from './zip.ts';

export interface BiosFile {
	/** The name it gets in neogeo.zip */
	name: string;
	crc: number;
	what: string;
}

export const REQUIRED_BIOS: BiosFile[] = [
	{ name: '000-lo.lo', crc: 0x5a86cff2, what: 'zoom table' },
	{ name: 'sfix.sfix', crc: 0xc2ea0cfd, what: 'fix layer graphics' },
	{ name: 'sp-s2.sp1', crc: 0x9036d879, what: 'MVS BIOS (Europe)' },
];

/** A file that may be a BIOS file: a zip entry or a loose file */
export interface Candidate {
	name: string;
	/** Where it came from, for messages */
	from: string;
	crc: number;
	read: (inflate: Inflate) => Promise<Uint8Array>;
}

export function zipCandidates(zip: ZipReader, from: string): Candidate[] {
	return zip.files.map((e) => ({
		name: baseName(e.name),
		from,
		crc: e.crc,
		read: (inflate: Inflate) => zip.read(e, inflate),
	}));
}

export function fileCandidate(name: string, data: Uint8Array): Candidate {
	const crc = crc32(data);
	return { name, from: name, crc, read: async () => data };
}

/** The first candidate for each wanted file, matched by CRC */
export function findBios(files: BiosFile[], candidates: Candidate[]): Map<BiosFile, Candidate> {
	const found = new Map<BiosFile, Candidate>();
	for (const f of files) {
		const c = candidates.find((c) => c.crc === f.crc);
		if (c) found.set(f, c);
	}
	return found;
}

/** BIOS-region files a driver lists besides the required ones (a few games
 * have their own audio BIOS or the like) */
export function extraBios(driver: Driver): BiosFile[] {
	const required = new Set(REQUIRED_BIOS.map((f) => f.crc));
	const seen = new Set<number>();
	const out: BiosFile[] = [];
	for (const r of driver.roms) {
		if (!isBiosRegion(r.region) || required.has(r.crc) || seen.has(r.crc)) continue;
		seen.add(r.crc);
		out.push({ name: r.file, crc: r.crc, what: 'needed by this game' });
	}
	return out;
}

/** Reads every found file and checks its data against the CRC */
export async function readBios(found: Map<BiosFile, Candidate>, inflate: Inflate): Promise<Map<BiosFile, Uint8Array>> {
	const out = new Map<BiosFile, Uint8Array>();
	for (const [f, c] of found) {
		const data = await c.read(inflate);
		if (crc32(data) !== f.crc) throw new Error(`${c.name} in ${c.from} is damaged (CRC mismatch)`);
		out.set(f, data);
	}
	return out;
}
