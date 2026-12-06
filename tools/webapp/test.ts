// Tests for the Game Card Builder's logic, in Node (no browser needed):
//
//   node tools/webapp/test.ts <repo>/build/webapp <out dir> <Game Boy ROM> <Neo Geo game zip> <neogeo.zip>
//
// The Neo Geo zips may be fake sets with the right CRCs. Writes the SD card
// zips it makes to <out dir> and checks them with unzip -t.

import { execFileSync } from 'child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'fs';
import { join } from 'path';
import { inflateRawSync } from 'zlib';
import { fileCandidate, findBios, readBios, REQUIRED_BIOS, zipCandidates } from './src/bios.ts';
import { detectDriver, type Driver, parseDrv } from './src/drivers.ts';
import { parseGBHeader } from './src/gb.ts';
import { type Assets, concat, neoGeoFileName, packGB, packNeoGeo, safeFileName } from './src/pack.ts';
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
		},
		gngeoData,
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

	// Game Boy card
	const gbZip = join(out, 'sdcard-gb.zip');
	writeFileSync(gbZip, concat(packGB(assets, { rom, romName: 'test rom.gb', system: 'cgb', border: true })));
	check('Game Boy card zip passes unzip -t', unzipTest(gbZip));
	const gbr = new ZipReader(readFileSync(gbZip));
	check('card has the firmware and every kernel', ['bootcode.bin', 'start.elf', 'fixup.dat', 'start4.elf', 'fixup4.dat', 'armstub7-rpi4.bin', 'kernel.img', 'kernel7.img', 'kernel7l.img', 'cmdline.txt'].every((n) => gbr.entries.some((e) => e.name === n)));
	const gbCfg = new TextDecoder().decode(await gbr.read(gbr.entries.find((e) => e.name === 'gb/config.txt')!, inflate));
	check('gb/config.txt', /^rom = test rom\.gb$/m.test(gbCfg) && /^system = cgb$/m.test(gbCfg));
	const cmd = new TextDecoder().decode(await gbr.read(gbr.entries.find((e) => e.name === 'cmdline.txt')!, inflate));
	check('cmdline.txt with border', cmd.includes('overscan=6'));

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
	writeFileSync(neoZip, concat(await packNeoGeo(assets, { game: dgame, gameName: name, bios, border: false, progress: (f) => (last = f) }, inflate)));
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
	check('cmdline.txt without border', ncmd.includes('overscan=0'));

	console.log(failures === 0 ? 'all passed' : `${failures} failed`);
	process.exit(failures === 0 ? 0 : 1);
}

main().catch((e) => {
	console.error(e);
	process.exit(1);
});
