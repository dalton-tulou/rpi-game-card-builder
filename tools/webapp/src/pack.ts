// Puts together the SD card zip. Everything is stored uncompressed: the
// kernels read stored zips (the Neo Geo game) much faster, and the output
// is unzipped once onto the card anyway.

import type { BiosFile } from './bios.ts';
import type { Driver } from './drivers.ts';
import { type Inflate, ZipReader, ZipWriter } from './zip.ts';

/** Files by their name on the card */
export type FileSet = Record<string, Uint8Array>;

export interface Assets {
	/** Firmware for every Pi model (bootcode.bin, start.elf, start4.elf, ...) */
	boot: FileSet;
	configTxt: Uint8Array;
	/** One kernel per Pi model (kernel.img, kernel7.img, kernel7l.img) */
	kernels: { gb: FileSet; neogeo: FileSet; snes: FileSet; md: FileSet };
	gngeoData: Uint8Array;
}

export type GBSystem = 'dmg' | 'cgb';

/** Overscan border percentage the kernel gets in cmdline.txt */
export const BORDER_PERCENT = 6;

const enc = new TextEncoder();

/** How the picture is drawn on composite video:
 * border: shrunk to fit inside a CRT's visible area
 * lines: every row as the same whole number of TV lines
 * full: over the whole screen */
export type Picture = 'border' | 'lines' | 'full';

export interface TVOptions {
	picture: Picture;
}

function cmdline(tv: TVOptions): Uint8Array {
	return enc.encode(`logdev=ttyS1 loglevel=4 overscan=${tv.picture === 'border' ? BORDER_PERCENT : 0} integer=${tv.picture === 'lines' ? 1 : 0}\n`);
}

function addCommon(zip: ZipWriter, a: Assets, kernels: FileSet, tv: TVOptions): void {
	for (const [name, data] of Object.entries(a.boot)) zip.add(name, data);
	zip.add('config.txt', a.configTxt);
	zip.add('cmdline.txt', cmdline(tv));
	for (const [name, data] of Object.entries(kernels)) zip.add(name, data);
}

/** A name that is safe on FAT and in the kernels' config files */
export function safeFileName(name: string, fallback: string): string {
	let s = name.replace(/^.*[\\/]/, '').replace(/[\x00-\x1f"*:<>?|#;=]/g, '_').trim();
	s = s.replace(/^\.+/, '');
	if (s.length > 100) {
		const dot = s.lastIndexOf('.');
		const ext = dot > 0 && s.length - dot <= 5 ? s.slice(dot) : '';
		s = s.slice(0, 100 - ext.length) + ext;
	}
	return s === '' ? fallback : s;
}

export interface GBOptions extends TVOptions {
	rom: Uint8Array;
	romName: string;
	system: GBSystem;
}

export function packGB(a: Assets, o: GBOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, a.kernels.gb, o);
	const config =
		'# Game Boy settings, read at power-on (made by the Raspberry Pi Game Card Builder).\n' +
		'# See README.md for the other settings (system sgb/gba, palette).\n\n' +
		`rom = ${o.romName}\n` +
		`system = ${o.system}\n` +
		'palette = auto\n';
	zip.add('gb/config.txt', enc.encode(config));
	zip.add(`gb/${o.romName}`, o.rom);
	return zip.finish();
}

export interface SNESOptions extends TVOptions {
	rom: Uint8Array;
	romName: string;
}

export function packSNES(a: Assets, o: SNESOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, a.kernels.snes, o);
	zip.add('snes/config.txt', enc.encode(`# The game in this folder (made by the Raspberry Pi Game Card Builder)\nrom = ${o.romName}\n`));
	zip.add(`snes/${o.romName}`, o.rom);
	return zip.finish();
}

export interface MDOptions extends TVOptions {
	rom: Uint8Array;
	romName: string;
}

export function packMD(a: Assets, o: MDOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, a.kernels.md, o);
	const config =
		'# Mega Drive settings, read at power-on (made by the Raspberry Pi Game Card Builder).\n' +
		'# pad: 6 or 3 buttons; set 3 if an older game misreads the controls.\n\n' +
		`rom = ${o.romName}\n` +
		'pad = 6\n';
	zip.add('md/config.txt', enc.encode(config));
	zip.add(`md/${o.romName}`, o.rom);
	return zip.finish();
}

/** Files the kernel puts in SD:/neogeo itself, which the game must not replace */
const NEOGEO_RESERVED = ['neogeo.zip', 'gngeo_data.zip', 'config.txt'];

export function neoGeoFileName(name: string, driver: Driver): string {
	let s = safeFileName(name, `${driver.name}.zip`);
	if (!/\.zip$/i.test(s)) s += '.zip';
	if (NEOGEO_RESERVED.includes(s.toLowerCase())) s = `${driver.name}.zip`;
	return s;
}

export interface NeoGeoOptions extends TVOptions {
	game: ZipReader;
	gameName: string;
	bios: Map<BiosFile, Uint8Array>;
	/** Called with the fraction done while the game is repacked */
	progress?: (done: number) => void;
}

export async function packNeoGeo(a: Assets, o: NeoGeoOptions, inflate: Inflate): Promise<Uint8Array[]> {
	const zip = new ZipWriter();
	addCommon(zip, a, a.kernels.neogeo, o);
	zip.add('neogeo/config.txt', enc.encode(`# The game in this folder (made by the Raspberry Pi Game Card Builder)\ngame = ${o.gameName}\n`));
	zip.add('neogeo/gngeo_data.zip', await repackStored(new ZipReader(a.gngeoData), inflate));

	const bios = new ZipWriter();
	for (const [f, data] of o.bios) bios.add(f.name, data, f.crc);
	zip.add('neogeo/neogeo.zip', concat(bios.finish()));

	zip.add(`neogeo/${o.gameName}`, await repackStored(o.game, inflate, o.progress));
	return zip.finish();
}

/** A copy of the zip with every file stored uncompressed, which GnGeo reads
 * much faster on the Pi. Each file is checked against its CRC on the way.
 * Directory entries are dropped. */
export async function repackStored(src: ZipReader, inflate: Inflate, progress?: (done: number) => void): Promise<Uint8Array> {
	const out = new ZipWriter();
	const files = src.files;
	const total = files.reduce((n, e) => n + e.size, 0) || 1;
	let done = 0;
	for (const e of files) {
		out.add(e.name, await src.read(e, inflate), e.crc);
		done += e.size;
		progress?.(done / total);
	}
	// A nested zip: its parts become the outer entry's data in one piece
	return concat(out.finish());
}

export function concat(parts: Uint8Array[]): Uint8Array {
	const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
	let pos = 0;
	for (const p of parts) {
		out.set(p, pos);
		pos += p.length;
	}
	return out;
}
