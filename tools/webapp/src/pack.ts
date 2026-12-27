// Puts together the SD card zip. Everything is stored uncompressed: the
// kernels read stored zips (the Neo Geo game) much faster, and the output
// is unzipped once onto the card anyway.

import type { BiosFile } from './bios.ts';
import type { Driver } from './drivers.ts';
import { pixelTime, type System, WIDTH_PERCENT } from './screen.ts';
import { crc32, type Inflate, ZipReader, ZipWriter } from './zip.ts';

/** Files by their name on the card */
export type FileSet = Record<string, Uint8Array>;

export interface Assets {
	/** Firmware for every Pi model (bootcode.bin, start.elf, start4.elf, ...) */
	boot: FileSet;
	configTxt: Uint8Array;
	/** One kernel per Pi model (kernel.img, kernel7.img, kernel7l.img) */
	kernels: { gb: FileSet; neogeo: FileSet; snes: FileSet; md: FileSet };
	gngeoData: Uint8Array;
	/** The licences of the kernels and the firmware, which must go with them */
	licences: Uint8Array;
}

export type GBSystem = 'dmg' | 'cgb';

const enc = new TextEncoder();

/** How the picture is drawn on composite video:
 * border: as large as fits inside a border, for a CRT's visible area
 * lines: every row as exactly one TV line */
export type Picture = 'border' | 'lines';

/** The picture's width with exact lines */
export type Width = keyof typeof WIDTH_PERCENT;

export interface TVOptions {
	picture: Picture;
	/** Percent of the picture's size on each side, 0 (fills the screen) to 20; not used with exact lines */
	border: number;
	/** Only used with exact lines */
	width: Width;
	/** Run the lines through a low-pass filter, instead of only mixing the colours in the TV pixels where two of the game's meet; only used with exact lines */
	blended: boolean;
	/** 240p instead of 480i (for a PAL game, 288p instead of 576i); only used with exact lines, as the other pictures have more than 240 rows */
	progressive: boolean;
	/** The game is a PAL (50 Hz) one: the display gets 50 Hz too, on HDMI as well */
	pal: boolean;
}

/** config.txt, with the firmware's video modes for the game's region and a progressive signal if asked for */
function configTxt(base: Uint8Array, tv: TVOptions): Uint8Array {
	const progressive = tv.picture === 'lines' && tv.progressive;
	if (!progressive && !tv.pal) return base;
	let text = new TextDecoder().decode(base);
	const set = (line: RegExp, to: string) => {
		if (!line.test(text)) throw new Error(`config.txt has no line like ${line}`);
		text = text.replace(line, to);
	};
	const sdtv = tv.pal ? (progressive ? '# 18 = progressive PAL (288p)\nsdtv_mode=18' : 'sdtv_mode=2') : '# 16 = progressive NTSC (240p)\nsdtv_mode=16';
	set(/^#sdtv_mode=.*$/m, sdtv);
	if (tv.pal) set(/^hdmi_mode=4$/m, '# 19 = 1280x720 @ 50 Hz, for a PAL game\nhdmi_mode=19');
	return enc.encode(text);
}

/** What the composite signal is called */
export function signalName(progressive: boolean, pal: boolean): string {
	return pal ? (progressive ? '288p' : '576i') : progressive ? '240p' : '480i';
}

function cmdline(tv: TVOptions, system: System): Uint8Array {
	const lines = tv.picture === 'lines';
	const width = !lines ? 100 : `${pixelTime(system, tv.width, tv.pal).toFixed(1)}ns${tv.blended ? '' : ' sharp=1'}`;
	return enc.encode(
		`logdev=ttyS1 loglevel=4 border=${tv.picture === 'border' ? tv.border : 0} ` +
			`integer=${lines ? 1 : 0} picwidth=${width}\n`,
	);
}

export const HOME_PAGE = 'https://dalton-tulou.github.io/rpi-game-card-builder/';

/** What game-card.txt says besides the settings */
export interface CardInfo {
	/** The game's title, from its header or GnGeo's driver list */
	title: string;
	/** When the card was made, and when the builder page was built */
	made: string;
	builder: string;
}

/** game-card.txt: which game and settings the card was made with, for people. No kernel reads it. */
function cardInfo(o: TVOptions & { info: CardInfo }, kind: System, system: string, game: [string, string][]): Uint8Array {
	const lines = o.picture === 'lines';
	const widths = { narrow: 'narrow (75 %)', proportional: 'proportional', wide: 'wide (133 %)' };
	const picture: [string, string][] = lines
		? [['Picture', 'exact lines'], ['Width', widths[o.width]], ['Scaling', `${o.blended ? 'blended' : 'sharp'} (${pixelTime(kind, o.width, o.pal).toFixed(1)} ns per pixel)`], ['Signal', signalName(o.progressive, o.pal)]]
		: [['Picture', 'resize to fit'], ['Border', o.border === 0 ? '0 % (fills the screen)' : `${o.border} %`], ['Signal', signalName(false, o.pal)]];
	const table = (rows: [string, string][]) => rows.filter(([, v]) => v !== '').map(([k, v]) => `${`${k}:`.padEnd(10)}${v}\n`).join('');
	return enc.encode(
		'Raspberry Pi Game Card\n' +
			`${HOME_PAGE}\n\n` +
			'GAME\n' +
			table([['Title', o.info.title], ['System', system], ['Region', o.pal ? 'PAL: 50 Hz, on HDMI too' : ''], ...game]) +
			'\nANALOG VIDEO (HDMI is not affected)\n' +
			table(picture) +
			'\nCARD\n' +
			table([['Made', o.info.made], ['Builder', `built ${o.info.builder}`]]) +
			'\nThis file only describes the card as it was made: changing it changes\nnothing. The settings are in cmdline.txt, config.txt and the game\'s folder.\n',
	);
}

/** The lines about a ROM file */
function romInfo(folder: string, name: string, rom: Uint8Array): [string, string][] {
	return [
		['File', `${folder}/${name}`],
		['Size', `${rom.length} bytes`],
		['CRC-32', crc32(rom).toString(16).padStart(8, '0')],
	];
}

function addCommon(zip: ZipWriter, a: Assets, system: System, tv: TVOptions, info: Uint8Array): void {
	zip.add('game-card.txt', info);
	zip.add('LICENSES.txt', a.licences);
	for (const [name, data] of Object.entries(a.boot)) zip.add(name, data);
	zip.add('config.txt', configTxt(a.configTxt, tv));
	zip.add('cmdline.txt', cmdline(tv, system));
	for (const [name, data] of Object.entries(a.kernels[system])) zip.add(name, data);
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
	info: CardInfo;
}

export function packGB(a: Assets, o: GBOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, 'gb', o, cardInfo(o, 'gb', o.system === 'cgb' ? 'Game Boy Color' : 'Game Boy', romInfo('gb', o.romName, o.rom)));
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
	info: CardInfo;
}

export function packSNES(a: Assets, o: SNESOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, 'snes', o, cardInfo(o, 'snes', 'SNES', romInfo('snes', o.romName, o.rom)));
	zip.add('snes/config.txt', enc.encode(`# The game in this folder (made by the Raspberry Pi Game Card Builder)\nrom = ${o.romName}\n`));
	zip.add(`snes/${o.romName}`, o.rom);
	return zip.finish();
}

export interface MDOptions extends TVOptions {
	rom: Uint8Array;
	romName: string;
	info: CardInfo;
}

export function packMD(a: Assets, o: MDOptions): Uint8Array[] {
	const zip = new ZipWriter();
	addCommon(zip, a, 'md', o, cardInfo(o, 'md', 'Mega Drive', romInfo('md', o.romName, o.rom)));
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
	/** GnGeo's name for the game */
	setName: string;
	info: CardInfo;
	bios: Map<BiosFile, Uint8Array>;
	/** Called with the fraction done while the game is repacked */
	progress?: (done: number) => void;
}

export async function packNeoGeo(a: Assets, o: NeoGeoOptions, inflate: Inflate): Promise<Uint8Array[]> {
	const zip = new ZipWriter();
	addCommon(zip, a, 'neogeo', o, cardInfo(o, 'neogeo', 'Neo Geo', [['Set', o.setName], ['File', `neogeo/${o.gameName}`]]));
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
