// Tests for the Game Card Builder's logic, in Node (no browser needed):
//
//   node tools/webapp/test.ts <repo>/build/webapp <out dir> <Game Boy ROM> <Neo Geo game zip> <neogeo.zip>
//
// The Neo Geo zips may be fake sets with the right CRCs. Writes the SD card
// zips it makes to <out dir> and checks them with unzip -t.

import { execFileSync } from 'child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'fs';
import { join } from 'path';
import { fileURLToPath } from 'url';
import { inflateRawSync } from 'zlib';
import { fileCandidate, findBios, readBios, REQUIRED_BIOS, zipCandidates } from './src/bios.ts';
import { detectDriver, type Driver, parseDrv } from './src/drivers.ts';
import { parseGBHeader } from './src/gb.ts';
import { parseMDHeader } from './src/md.ts';
import { licenceText } from './licences.ts';
import { type Assets, concat, HOME_PAGE, type Picture, type Width, neoGeoFileName, packGB, packMD, packNeoGeo, packSNES, safeFileName } from './src/pack.ts';
import { onTV, pixelTime, screenLayout, type System } from './src/screen.ts';
import { parseSNESHeader } from './src/snes.ts';
import { crc32, type Inflate, ZipReader } from './src/zip.ts';

const inflate: Inflate = async (raw) => inflateRawSync(raw);
let failures = 0;

function check(what: string, ok: boolean, detail = '') {
	console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}${detail ? ` (${detail})` : ''}`);
	if (!ok) failures++;
}

async function rejects(p: Promise<unknown>): Promise<boolean> {
	try {
		await p;
		return false;
	} catch {
		return true;
	}
}

function unzipTest(path: string): boolean {
	try {
		execFileSync('unzip', ['-tq', path], { stdio: 'pipe' });
		return true;
	} catch (e) {
		console.log(String((e as { stdout?: Buffer }).stdout ?? e));
		return false;
	}
}

/** A minimal SNES ROM with a valid header (LoROM at 0x7FC0, HiROM at 0xFFC0) */
function snesRom(o: { hiROM?: boolean; country?: number; sram?: number; satellaview?: boolean; size?: number } = {}): Uint8Array {
	const rom = new Uint8Array(o.size ?? (o.hiROM ? 0x10000 : 0x8000));
	const base = o.hiROM ? 0xffc0 : 0x7fc0;
	const title = (o.satellaview ? 'BS TEST GAME' : 'TEST GAME').padEnd(o.satellaview ? 16 : 21, ' ');
	for (let i = 0; i < title.length; i++) rom[base + i] = title.charCodeAt(i);
	if (o.satellaview) {
		rom[base + 0x18] = o.hiROM ? 0x21 : 0x20;
		rom[base + 0x1a] = 0x33;
	} else {
		rom[base + 0x15] = o.hiROM ? 0x21 : 0x20;
		rom[base + 0x16] = o.sram ? 0x02 : 0x00;
		rom[base + 0x17] = 0x08;
		rom[base + 0x18] = o.sram ?? 0;
		rom[base + 0x19] = o.country ?? 1;
		rom[base + 0x1a] = 0x33;
	}
	rom[base + 0x3c] = 0x00;
	rom[base + 0x3d] = 0x80; // reset vector $8000
	let sum = 0;
	for (const b of rom) sum = (sum + b) & 0xffff;
	sum = (sum + 0x1fe) & 0xffff; // complement + checksum add 0x1FE once written
	rom[base + 0x1c] = (sum ^ 0xffff) & 0xff;
	rom[base + 0x1d] = (sum ^ 0xffff) >> 8;
	rom[base + 0x1e] = sum & 0xff;
	rom[base + 0x1f] = sum >> 8;
	return rom;
}

/** A minimal Mega Drive ROM: a reset vector and a header */
function mdRom(o: { region?: string; saves?: boolean; system?: string } = {}): Uint8Array {
	const rom = new Uint8Array(0x8000);
	const put = (at: number, s: string) => rom.set(new TextEncoder().encode(s), at);
	rom[6] = 0x02; // reset vector 0x200
	put(0x100, (o.system ?? 'SEGA MEGA DRIVE').padEnd(16));
	put(0x120, 'HEMMATEST'.padEnd(48));
	put(0x150, 'TEST   GAME'.padEnd(48));
	put(0x1b0, o.saves ? 'RA' : '  ');
	put(0x1f0, (o.region ?? 'JUE').padEnd(16));
	return rom;
}

/** The same ROM as an interleaved .smd image */
function smd(rom: Uint8Array): Uint8Array {
	const out = new Uint8Array(0x200 + rom.length);
	for (let i = 0; i < rom.length; i++) out[0x200 + (i & ~0x3fff) + (i & 1 ? 0 : 0x2000) + ((i & 0x3fff) >> 1)] = rom[i];
	return out;
}

async function main() {
	const [webapp, out, gbPath, gamePath, biosPath] = process.argv.slice(2);
	mkdirSync(out, { recursive: true });
	const root = join(webapp, '..', '..'); // build/webapp in the repository
	const boot = join(root, 'external', 'circle-stdlib', 'libs', 'circle', 'boot');
	const gngeoData = readFileSync(join(root, 'external', 'gngeo', 'gngeo', 'gngeo.dat', 'gngeo_data.zip'));
	const files = (dir: string, names: string[]) => Object.fromEntries(names.map((n) => [n, readFileSync(join(dir, n))]));
	const kernelNames = ['kernel.img', 'kernel7.img', 'kernel7l.img'];
	const assets: Assets = {
		boot: files(boot, ['bootcode.bin', 'start.elf', 'fixup.dat', 'start4.elf', 'fixup4.dat', 'armstub7-rpi4.bin', 'LICENCE.broadcom']),
		configTxt: readFileSync(join(root, 'sdcard', 'config.txt')),
		kernels: {
			gb: files(join(root, 'build', 'kernels', 'gb-auto'), kernelNames),
			neogeo: files(join(root, 'build', 'kernels', 'neogeo-auto'), kernelNames),
			snes: files(join(root, 'build', 'kernels', 'snes-auto'), kernelNames),
			md: files(join(root, 'build', 'kernels', 'md-auto'), kernelNames),
		},
		gngeoData,
		licences: new TextEncoder().encode(licenceText(root, 'test')),
	};

	// crc32 against zlib's well-known value
	check('crc32', crc32(new TextEncoder().encode('123456789')) === 0xcbf43926);

	// Game Boy header
	const rom = new Uint8Array(readFileSync(gbPath));
	const h = parseGBHeader(rom, 'x.bin');
	check('Game Boy header', h !== null && h.checksumOK && h.logoOK, JSON.stringify(h));
	const bad = rom.slice();
	bad[0x104] ^= 0xff;
	check('bad logo, no .gb name: rejected', parseGBHeader(bad, 'x.bin') === null);
	check('random data rejected', parseGBHeader(new Uint8Array(0x8000).fill(0x55), 'x.gb') === null);
	const cgbOnly = rom.slice();
	cgbOnly[0x143] = 0xc0;
	check('CGB-only flag', parseGBHeader(cgbOnly, 'x.gb')?.cgb === 'only');

	// File names
	check('safe name', safeFileName('a/b:c?.gb', 'x') === 'b_c_.gb');
	check('empty name falls back', safeFileName('  ', 'game.gb') === 'game.gb');

	const info = { title: 'TEST TITLE', made: '2026-01-02 03:04', builder: '2026-01-01 00:00' };
	const card = async (r: ZipReader) => new TextDecoder().decode(await r.read(r.entries.find((e) => e.name === 'game-card.txt')!, inflate));
	const licences = async (r: ZipReader) => new TextDecoder().decode(await r.read(r.entries.find((e) => e.name === 'LICENSES.txt')!, inflate));
	const says = (text: string, ...lines: string[]) => lines.every((l) => text.split('\n').some((t) => t.replace(/: +/, ': ') === l));
	const soft = new ZipReader(concat(packSNES(assets, { info, rom: snesRom(), romName: 'x.sfc', picture: 'lines', border: 6, width: 'proportional', blended: true, progressive: false, pal: false })));
	const tcmd = new TextDecoder().decode(await soft.read(soft.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	check('cmdline.txt with exact lines, blended', tcmd.includes('border=0 integer=1 picwidth=190.4ns\n'));
	check('game-card.txt with blended scaling', says(await card(soft), 'Width: proportional', 'Scaling: blended (190.4 ns per pixel)'));

	// Game Boy card
	const gbZip = join(out, 'sdcard-gb.zip');
	writeFileSync(gbZip, concat(packGB(assets, { info, rom, romName: 'test rom.gb', system: 'cgb', picture: 'lines', border: 6, width: 'wide', blended: false, progressive: true, pal: false })));
	check('Game Boy card zip passes unzip -t', unzipTest(gbZip));
	const gbr = new ZipReader(readFileSync(gbZip));
	check('card has the firmware and every kernel', ['bootcode.bin', 'start.elf', 'fixup.dat', 'start4.elf', 'fixup4.dat', 'armstub7-rpi4.bin', 'kernel.img', 'kernel7.img', 'kernel7l.img', 'cmdline.txt'].every((n) => gbr.entries.some((e) => e.name === n)));
	const gbCfg = new TextDecoder().decode(await gbr.read(gbr.entries.find((e) => e.name === 'gb/config.txt')!, inflate));
	check('gb/config.txt', /^rom = test rom\.gb$/m.test(gbCfg) && /^system = cgb$/m.test(gbCfg));
	const cmd = new TextDecoder().decode(await gbr.read(gbr.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	const bootCfg = async (r: ZipReader) => new TextDecoder().decode(await r.read(r.entries.find((e) => e.name === 'config.txt')!, inflate));
	const baseCfg = new TextDecoder().decode(assets.configTxt);
	const cfg240 = await bootCfg(gbr);
	check('config.txt with 240p: only sdtv_mode changed', (cfg240.match(/^sdtv_mode=.*$/gm) ?? []).join() === 'sdtv_mode=16' &&
		cfg240.replace(/^# 16 = .*\nsdtv_mode=16$/m, '#sdtv_mode=2') === baseCfg);
	check('cmdline.txt with exact lines, wide', cmd.includes('border=0 integer=1 picwidth=221.6ns sharp=1\n'));
	const gcard = await card(gbr);
	check('game-card.txt', says(gcard, HOME_PAGE, 'Title: TEST TITLE', 'System: Game Boy Color', 'File: gb/test rom.gb', `CRC-32: ${crc32(rom).toString(16).padStart(8, '0')}`,
		'Picture: exact lines', 'Width: wide (133 %)', 'Signal: 240p', 'Made: 2026-01-02 03:04'), `\n${gcard}`);

	// SNES header
	const lo = parseSNESHeader(snesRom({ sram: 1 }), 'x.bin');
	check('SNES LoROM header', lo !== null && !lo.hiROM && !lo.pal && lo.sramSize === 2048 && lo.title === 'TEST GAME', JSON.stringify(lo));
	const hi = parseSNESHeader(snesRom({ hiROM: true, country: 2 }), 'x.sfc');
	check('SNES HiROM PAL header', hi !== null && hi.hiROM && hi.pal && hi.sramSize === 0, JSON.stringify(hi));
	const copier = concat([new Uint8Array(512), snesRom()]);
	const ch = parseSNESHeader(copier, 'x.smc');
	check('SNES copier header skipped', ch !== null && ch.copierHeader && !ch.hiROM, JSON.stringify(ch));
	check('Satellaview game flagged', parseSNESHeader(snesRom({ satellaview: true }), 'x.smc')?.satellaview === true);
	check('Game Boy ROM is not SNES', parseSNESHeader(rom, 'x.gb') === null);
	check('zeros are not SNES', parseSNESHeader(new Uint8Array(0x8000), 'x.sfc') === null);

	// SNES card
	const snesZip = join(out, 'sdcard-snes.zip');
	writeFileSync(snesZip, concat(packSNES(assets, { info, rom: snesRom(), romName: 'test game.sfc', picture: 'border', border: 9, width: 'wide', blended: false, progressive: true, pal: false })));
	check('SNES card zip passes unzip -t', unzipTest(snesZip));
	const sr = new ZipReader(readFileSync(snesZip));
	const sk = await sr.read(sr.entries.find((e) => e.name === 'kernel.img')!, inflate);
	check('SNES card has the SNES kernel', Buffer.from(sk).includes('Snes9x 2002'));
	const sCfg = new TextDecoder().decode(await sr.read(sr.entries.find((e) => e.name === 'snes/config.txt')!, inflate));
	const scmd = new TextDecoder().decode(await sr.read(sr.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	check('config.txt unchanged with border, 240p ignored', (await bootCfg(sr)) === baseCfg);
	check('cmdline.txt with border', scmd.includes('border=9 integer=0 picwidth=100\n'));
	check('game-card.txt with border, 240p ignored', says(await card(sr), 'System: SNES', 'Picture: resize to fit', 'Border: 9 %', 'Signal: 480i') && !(await card(sr)).includes('Width:'));
	check('snes/config.txt', /^rom = test game\.sfc$/m.test(sCfg) && sr.entries.some((e) => e.name === 'snes/test game.sfc'));

	// Mega Drive header
	const md = parseMDHeader(mdRom({ saves: true }), 'x.bin');
	check('Mega Drive header', md !== null && md.title === 'TEST GAME' && !md.pal && md.saves && !md.interleaved && !md.unsupported, JSON.stringify(md));
	check('Mega Drive PAL-only regions', ['E', 'Europe', '8'].every((region) => parseMDHeader(mdRom({ region }), 'x.md')?.pal === true));
	check('Mega Drive NTSC regions', ['U', 'J', 'UE', 'F', '4', ''].every((region) => parseMDHeader(mdRom({ region }), 'x.md')?.pal === false));
	const ms = parseMDHeader(smd(mdRom()), 'x.bin');
	check('interleaved .smd', ms !== null && ms.interleaved && ms.title === 'TEST GAME', JSON.stringify(ms));
	check('32X game flagged', parseMDHeader(mdRom({ system: 'SEGA 32X' }), 'x.md')?.unsupported === '32X');
	check('no header: by name only', parseMDHeader(mdRom({ system: '' }), 'x.gen') !== null && parseMDHeader(mdRom({ system: '' }), 'x.bin') === null);
	check('other ROMs are not Mega Drive', [rom, snesRom(), copier].every((r) => parseMDHeader(r, 'x.bin') === null));
	check('Mega Drive ROMs are not SNES or Game Boy', [mdRom(), smd(mdRom())].every((r) => parseSNESHeader(r, 'x.bin') === null && parseGBHeader(r, 'x.bin') === null));

	// Mega Drive card
	const mdZip = join(out, 'sdcard-md.zip');
	writeFileSync(mdZip, concat(packMD(assets, { info, rom: mdRom(), romName: 'test game.md', picture: 'lines', border: 6, width: 'narrow', blended: false, progressive: false, pal: false })));
	check('Mega Drive card zip passes unzip -t', unzipTest(mdZip));
	const mr = new ZipReader(readFileSync(mdZip));
	const mk = await mr.read(mr.entries.find((e) => e.name === 'kernel.img')!, inflate);
	check('Mega Drive card has the Mega Drive kernel', Buffer.from(mk).includes('PicoDrive'));
	const mCfg = new TextDecoder().decode(await mr.read(mr.entries.find((e) => e.name === 'md/config.txt')!, inflate));
	const mcmd = new TextDecoder().decode(await mr.read(mr.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	check('config.txt unchanged with 480i', (await bootCfg(mr)) === baseCfg);
	check('cmdline.txt with exact lines, narrow', mcmd.includes('border=0 integer=1 picwidth=114.2ns sharp=1\n'));
	check('Mega Drive game-card.txt', says(await card(mr), 'System: Mega Drive', 'File: md/test game.md', 'Width: narrow (75 %)', 'Scaling: sharp (114.2 ns per pixel)'));
	check('md/config.txt', /^rom = test game\.md$/m.test(mCfg) && mr.entries.some((e) => e.name === 'md/test game.md'));

	// PAL games: a 50 Hz signal, on composite and HDMI
	const modes = (cfg: string) => (cfg.match(/^(sdtv|hdmi)_mode=.*$/gm) ?? []).join(' ');
	const palCard = async (picture: Picture, progressive: boolean) => {
		const r = new ZipReader(concat(packMD(assets, { info, rom: mdRom({ region: 'E' }), romName: 'x.md', picture, border: 6, width: 'proportional', blended: true, progressive, pal: true })));
		const line = new TextDecoder().decode(await r.read(r.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
		return { modes: modes(await bootCfg(r)), line, card: await card(r) };
	};
	const p288 = await palCard('lines', true);
	check('PAL game: 288p, HDMI at 50 Hz', p288.modes === 'hdmi_mode=19 sdtv_mode=18', p288.modes);
	check('PAL game: pixel time', p288.line.includes('integer=1 picwidth=126.9ns\n'), p288.line);
	check('PAL game: game-card.txt', says(p288.card, 'Region: PAL: 50 Hz, on HDMI too', 'Scaling: blended (126.9 ns per pixel)', 'Signal: 288p'), p288.card);
	const p576 = [await palCard('lines', false), await palCard('border', true)];
	check('PAL game: 576i', p576.every((p) => p.modes === 'hdmi_mode=19 sdtv_mode=2' && says(p.card, 'Signal: 576i')), p576.map((p) => p.modes).join());
	check('NTSC game: 60 Hz', modes(cfg240) === 'hdmi_mode=4 sdtv_mode=16' && modes(baseCfg) === 'hdmi_mode=4' && !gcard.includes('Region'));

	// The kernel never sees an option whose name Circle uses itself
	const repo = fileURLToPath(new URL('../..', import.meta.url));
	const names = (path: string, re: RegExp) => new Set([...readFileSync(join(repo, path), 'utf8').matchAll(re)].map((m) => m[1]));
	const circle = names('external/circle-stdlib/libs/circle/lib/koptions.cpp', /strcmp \(pOption, "(\w+)"\)/g);
	const kernel = names('src/kernel.cpp', /GetAppOption\w+ \("(\w+)"/g);
	const clash = [...kernel].filter((n) => circle.has(n));
	check("the kernel's options are not Circle's", circle.has('logdev') && kernel.has('border') && clash.length === 0, clash.join());
	const unread = [cmd, tcmd, scmd, readFileSync(join(repo, 'sdcard/cmdline.txt'), 'utf8')].flatMap((c) => c.trim().split(' ')).map((o) => o.split('=')[0]).filter((n) => !kernel.has(n) && n !== 'logdev' && n !== 'loglevel');
	check('every option in cmdline.txt is read', unread.length === 0, unread.join());

	const html = readFileSync(join(repo, 'tools/webapp/src/page.html'), 'utf8');
	const preset = [...html.matchAll(/name="(picture|width|scaling|signal)" value="(\w+)" checked/g)].map((m) => `${m[1]}=${m[2]}`).join(' ');
	check('what is chosen from the start', preset === 'picture=lines width=proportional scaling=blended signal=240p', preset);
	check('no exact pixels on the page', !/pixel-width|value="exact"/.test(html));

	// The preview's geometry: framebuffer sizes that src/video.cpp gives
	const fb = (system: System, picture: Picture, border: number, width: Width, blended = false) => {
		const l = screenLayout(system, { picture, border, width, blended, progressive: false, pal: false });
		return `${l.fbWidth}x${l.fbHeight}`;
	};
	const systems: System[] = ['gb', 'neogeo', 'snes', 'md'];
	const sizes = (picture: Picture, border: number, width: Width) => systems.map((s) => fb(s, picture, border, width)).join(' ');
	check('preview: resize to fit', sizes('border', 6, 'proportional') === '224x164 344x254 296x254 376x254', sizes('border', 6, 'proportional'));
	check('preview: border 0', sizes('border', 0, 'proportional') === '192x144 304x224 264x224 328x224', sizes('border', 0, 'proportional'));
	check('preview: proportional width', sizes('lines', 6, 'proportional') === '320x240 320x240 280x240 350x240', sizes('lines', 6, 'proportional'));
	check('preview: narrow', sizes('lines', 6, 'narrow') === '426x240 426x240 372x240 466x240', sizes('lines', 6, 'narrow'));
	check('preview: wide', sizes('lines', 6, 'wide') === '240x240 240x240 210x240 262x240', sizes('lines', 6, 'wide'));

	const widths = ['narrow', 'proportional', 'wide'] as const;
	const times = widths.map((w) => systems.map((s) => pixelTime(s, w)).join(' ')).join(', ');
	check('pixel times', times === '125 125 142.8 114.2, 166.6 166.6 190.4 152.3, 221.6 221.6 253.3 202.6', times);
	const right = systems.map((s) => pixelTime(s, 'proportional'));
	check('technical description: pixel times', right[0] === right[1] && html.replace(/\s+/g, ' ').includes(`${right[0]} ns for the Game Boy and Neo Geo, ${right[2]} ns for the SNES and ${right[3]} ns for the Mega Drive`));
	// As wide as without
	const off = systems.flatMap((system) => widths.filter((width) => {
		const layout = (blended: boolean) => screenLayout(system, { picture: 'lines', border: 6, width, blended, progressive: false, pal: false });
		const l = layout(true);
		return Math.abs(l.stretch / layout(false).stretch - 1) > 0.015;
	}).map((width) => `${system} ${width}`));
	check('preview: blended is as wide as sharp', off.length === 0, off.join());
	check('preview: resize to fit ignores blended', fb('gb', 'border', 6, 'proportional', true) === '224x164');
	const over = (['proportional', 'wide'] as const).map((w) => systems.map((s) => [false, true].map((blended) =>
		Math.round(100 * screenLayout(s, { picture: 'lines', border: 6, width: w, blended, progressive: false, pal: false }).width)).join('/')).join(' ')).join(', ');
	check('preview: only wide goes outside the screen', over === '50/50 95/95 91/91 91/91, 67/67 127/127 122/122 122/122', over);

	const seen = (system: System, width: Width, mode: 'normal' | 'compress' | 'expand') => {
		const t = onTV(screenLayout(system, { picture: 'lines', border: 6, width, blended: false, progressive: false, pal: false }), mode);
		return [t.height, t.stretch, t.cut].map((x) => x.toFixed(2)).join(' ');
	};
	const pal = (['snes', 'md'] as const).map((x) => {
		const l = screenLayout(x, { picture: 'lines', border: 6, width: 'proportional', blended: true, progressive: true, pal: true });
		return `${l.fbWidth}x${l.fbHeight} ${l.width.toFixed(2)} ${l.height.toFixed(2)} ${l.stretch.toFixed(2)}`;
	}).join(', ');
	check('preview: PAL', pal === '336x288 0.76 0.78 1.00, 420x288 0.76 0.78 1.00', pal);
	check('TV mode normal', seen('gb', 'proportional', 'normal') === '0.60 1.00 0.00');
	check('TV mode compressed: narrow is right', seen('gb', 'narrow', 'compress') === '0.45 1.00 0.00', seen('gb', 'narrow', 'compress'));
	check('TV mode expanded: wide is right', seen('gb', 'wide', 'expand') === '0.80 1.00 0.00', seen('gb', 'wide', 'expand'));
	check('TV mode expanded: 224 rows are cut to 180', seen('snes', 'proportional', 'expand') === '1.24 0.75 0.20', seen('snes', 'proportional', 'expand'));

	// Driver list
	const dz = new ZipReader(gngeoData);
	const drivers: Driver[] = [];
	for (const e of dz.files.filter((e) => /^rom\/.*\.drv$/.test(e.name)).sort((a, b) => a.localOffset - b.localOffset)) {
		const d = parseDrv(await dz.read(e, inflate));
		if (d) drivers.push(d);
	}
	check('driver list', drivers.length > 200, `${drivers.length}`);

	// Neo Geo detection
	const gameData = new Uint8Array(readFileSync(gamePath));
	const game = new ZipReader(gameData);
	const det = detectDriver(drivers, new Set(game.files.map((e) => e.crc)));
	check('Neo Geo game detected', det.driver !== undefined, det.driver?.name);
	const partial = new Set(game.files.slice(1).map((e) => e.crc));
	const det2 = detectDriver(drivers, partial);
	check('incomplete set: closest and missing', det2.driver === undefined && det2.closest?.name === det.driver?.name && (det2.missing?.length ?? 0) >= 1,
		`${det2.closest?.name}, missing ${det2.missing?.map((r) => r.file)}`);
	check('BIOS zip is not a game', detectDriver(drivers, new Set(new ZipReader(readFileSync(biosPath)).files.map((e) => e.crc))).driver === undefined);
	check('reserved names avoided', neoGeoFileName('neogeo.zip', det.driver!) === `${det.driver!.name}.zip`);
	check('.zip added', neoGeoFileName('my game', det.driver!) === 'my game.zip');

	// BIOS
	const biosZip = new ZipReader(readFileSync(biosPath));
	const found = findBios(REQUIRED_BIOS, zipCandidates(biosZip, 'neogeo.zip'));
	check('BIOS found', found.size === REQUIRED_BIOS.length);
	check('no BIOS in the game zip', findBios(REQUIRED_BIOS, zipCandidates(game, 'game')).size === 0);
	const loose = await biosZip.read(biosZip.find('sp-s2.sp1')!, inflate);
	check('loose BIOS file', findBios(REQUIRED_BIOS, [fileCandidate('renamed.bin', loose)]).size === 1);
	const bad1 = Uint8Array.from(loose); // a copy (Buffer.slice is a view)
	bad1[5] ^= 1;
	const damaged = { ...fileCandidate('x', Uint8Array.from(loose)), read: async () => bad1 };
	check('damaged BIOS data rejected', await rejects(readBios(findBios(REQUIRED_BIOS, [damaged]), inflate)));

	// Neo Geo card, from a deflated copy of the game (as most sets come)
	const defParts: Uint8Array[] = [];
	for (const e of game.files) defParts.push(await game.read(e, inflate));
	const tmpDir = join(out, 'deflate');
	mkdirSync(tmpDir, { recursive: true });
	for (const [i, e] of game.files.entries()) writeFileSync(join(tmpDir, e.name), defParts[i]);
	const deflatedPath = join(out, 'deflated.zip');
	execFileSync('rm', ['-f', deflatedPath]);
	execFileSync('zip', ['-q', '-9', '-j', deflatedPath, ...game.files.map((e) => join(tmpDir, e.name))]);
	const dgame = new ZipReader(readFileSync(deflatedPath));
	check('deflated copy is deflated', dgame.files.some((e) => e.method === 8));

	const bios = await readBios(findBios(REQUIRED_BIOS, zipCandidates(biosZip, 'neogeo.zip')), inflate);
	const name = neoGeoFileName(gamePath.replace(/^.*\//, ''), det.driver!);
	let last = 0;
	const neoZip = join(out, 'sdcard-neogeo.zip');
	writeFileSync(neoZip, concat(await packNeoGeo(assets, { info, game: dgame, gameName: name, setName: det.driver!.name, bios, picture: 'border', border: 0, width: 'proportional', blended: false, progressive: false, pal: false, progress: (f) => (last = f) }, inflate)));
	check('progress reaches 100%', last === 1);
	check('Neo Geo card zip passes unzip -t', unzipTest(neoZip));
	const nr = new ZipReader(readFileSync(neoZip));
	const inner = await nr.read(nr.entries.find((e) => e.name === `neogeo/${name}`)!, inflate);
	const innerPath = join(out, 'inner.zip');
	writeFileSync(innerPath, inner);
	check('repacked game passes unzip -t', unzipTest(innerPath));
	const ig = new ZipReader(inner);
	check('repacked game is stored', ig.files.every((e) => e.method === 0) && ig.files.length === game.files.length);
	const ncfg = new TextDecoder().decode(await nr.read(nr.entries.find((e) => e.name === 'neogeo/config.txt')!, inflate));
	check('neogeo/config.txt', ncfg.includes(`game = ${name}\n`));
	const nb = new ZipReader(await nr.read(nr.entries.find((e) => e.name === 'neogeo/neogeo.zip')!, inflate));
	const gd = new ZipReader(await nr.read(nr.entries.find((e) => e.name === 'neogeo/gngeo_data.zip')!, inflate));
	check('gngeo_data.zip is stored, all files kept', gd.files.every((e) => e.method === 0) && gd.files.length === dz.files.length,
		`${gd.files.length} files`);
	check('every Neo Geo zip is stored', nb.files.every((e) => e.method === 0));
	check('neogeo.zip names', ['000-lo.lo', 'sfix.sfix', 'sp-s2.sp1'].every((n) => nb.find(n)));
	const ncmd = new TextDecoder().decode(await nr.read(nr.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	check('cmdline.txt with border 0', ncmd.includes('border=0 integer=0 picwidth=100\n'));
	const texts = await Promise.all([gbZip, snesZip, mdZip, neoZip].map((z) => licences(new ZipReader(readFileSync(z)))));
	const wanted = ['Version 3, 29 June 2007', 'Version 2, June 1991', 'Jerremy Koot', 'Copyright 2004 Reesy', 'Juergen Buchmueller',
		'Jarek Burczynski', 'Eke-Eke', 'Mitsutaka Okazaki', 'Jean-loup Gailly', 'John Cronin', 'ChaN', 'Lior Halphon', 'Red Hat',
		'Broadcom Corporation', 'sinamas'];
	const lacking = wanted.filter((w) => !texts.every((t) => t.includes(w)));
	check('LICENSES.txt on every card, with every notice', lacking.length === 0, lacking.join());
	check('Neo Geo game-card.txt', says(await card(nr), 'System: Neo Geo', `Set: ${det.driver!.name}`, `File: neogeo/${name}`, 'Border: 0 % (fills the screen)'));

	console.log(failures === 0 ? 'all passed' : `${failures} failed`);
	process.exit(failures === 0 ? 0 : 1);
}

main().catch((e) => {
	console.error(e);
	process.exit(1);
});
