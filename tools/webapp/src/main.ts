// The Raspberry Pi Game Card Builder page

import { type BiosFile, type Candidate, extraBios, fileCandidate, findBios, readBios, REQUIRED_BIOS, zipCandidates } from './bios.ts';
import { detectDriver, type Driver, isBiosRegion } from './drivers.ts';
import { type GBHeader, MAX_ROM_SIZE, parseGBHeader } from './gb.ts';
import { MAX_MD_ROM_SIZE, type MDHeader, parseMDHeader } from './md.ts';
import { type Assets, type CardInfo, type FileSet, type GBSystem, neoGeoFileName, packGB, packMD, packNeoGeo, packSNES, type Picture, safeFileName, type TVOptions, type Width } from './pack.ts';
import { maxPixelWidth, onTV, screenLayout, type TVMode } from './screen.ts';
import { MAX_SNES_ROM_SIZE, parseSNESHeader, type SNESHeader } from './snes.ts';
import { baseName, browserInflate, isZip, ZipError, ZipReader } from './zip.ts';

type Game =
	| { kind: 'gb'; rom: Uint8Array; header: GBHeader; name: string; from: string }
	| { kind: 'neogeo'; zip: ZipReader; driver: Driver; name: string; candidates: Candidate[] }
	| { kind: 'snes'; rom: Uint8Array; header: SNESHeader; name: string; from: string }
	| { kind: 'md'; rom: Uint8Array; header: MDHeader; name: string; from: string };

let game: Game | null = null;
let biosCandidates: Candidate[] = [];
let biosMessage = '';
let busy = false;

const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;
const el = (tag: string, cls?: string, text?: string) => {
	const e = document.createElement(tag);
	if (cls) e.className = cls;
	if (text !== undefined) e.textContent = text;
	return e;
};

const drivers: Driver[] = JSON.parse($('drivers').textContent ?? '[]');

/** The value of the chosen radio button in a group */
function checked(name: string) {
	return document.querySelector<HTMLInputElement>(`input[name=${name}]:checked`)?.value;
}

function show(id: string, visible: boolean) {
	$(id).classList.toggle('hidden', !visible);
}

function status(text: string, cls = '') {
	const s = $('status');
	s.textContent = text;
	s.className = cls;
}

function mb(n: number) {
	return n >= 1048576 ? `${(n / 1048576).toFixed(1)} MB` : `${Math.ceil(n / 1024)} KB`;
}

async function readFile(f: File): Promise<Uint8Array> {
	return new Uint8Array(await f.arrayBuffer());
}

/* ---------------------------------------------------------------- the game */

class Rejected extends Error {}

async function identify(file: File): Promise<Game> {
	const data = await readFile(file);
	if (!isZip(data)) {
		const header = parseGBHeader(data, file.name);
		if (header) return gbGame(data, header, file.name, file.name);
		// Before the SNES: its header is easier to tell
		const md = parseMDHeader(data, file.name);
		if (md) return mdGame(data, md, file.name, file.name);
		const snes = parseSNESHeader(data, file.name);
		if (snes) return snesGame(data, snes, file.name, file.name);
		throw new Rejected(`${file.name} is not a Game Boy, SNES or Mega Drive ROM, nor a zip file.`);
	}

	const zip = new ZipReader(data);
	const crcs = new Set(zip.files.map((e) => e.crc));
	const found = detectDriver(drivers, crcs);
	if (found.driver) {
		return {
			kind: 'neogeo',
			zip,
			driver: found.driver,
			name: neoGeoFileName(file.name, found.driver),
			candidates: zipCandidates(zip, file.name),
		};
	}

	// A zipped Game Boy ROM
	const gbEntries = zip.files.filter((e) => /\.(gb|gbc|cgb|sgb)$/i.test(e.name)).sort((a, b) => b.size - a.size);
	if (gbEntries.length > 0) {
		const e = gbEntries[0];
		if (e.size > MAX_ROM_SIZE) throw new Rejected(`${e.name} is too large for a Game Boy ROM.`);
		const rom = await zip.read(e, browserInflate);
		const header = parseGBHeader(rom, e.name);
		if (!header) throw new Rejected(`${e.name} in ${file.name} is not a Game Boy ROM.`);
		return gbGame(rom, header, baseName(e.name), `${baseName(e.name)} from ${file.name}`);
	}

	// A zipped SNES ROM
	const snesEntries = zip.files.filter((e) => /\.(sfc|smc|swc|fig)$/i.test(e.name)).sort((a, b) => b.size - a.size);
	if (snesEntries.length > 0) {
		const e = snesEntries[0];
		if (e.size > MAX_SNES_ROM_SIZE) throw new Rejected(`${e.name} is too large for a SNES ROM.`);
		const rom = await zip.read(e, browserInflate);
		const header = parseSNESHeader(rom, e.name);
		if (!header) throw new Rejected(`${e.name} in ${file.name} is not a SNES ROM.`);
		return snesGame(rom, header, baseName(e.name), `${baseName(e.name)} from ${file.name}`);
	}

	// A zipped Mega Drive ROM. Other files are named .bin (and .md) too, so
	// the first one with the header counts.
	const mdEntries = zip.files.filter((e) => /\.(md|gen|smd|bin)$/i.test(e.name) && e.size <= MAX_MD_ROM_SIZE).sort((a, b) => b.size - a.size);
	for (const e of mdEntries) {
		const rom = await zip.read(e, browserInflate);
		const header = parseMDHeader(rom, e.name);
		if (header) return mdGame(rom, header, baseName(e.name), `${baseName(e.name)} from ${file.name}`);
	}

	if (findBios(REQUIRED_BIOS, zipCandidates(zip, file.name)).size > 0 && zip.files.length < 40) {
		throw new Rejected(`${file.name} looks like the Neo Geo BIOS. Drop a game first; the BIOS goes in the second box.`);
	}
	if (found.closest && found.missing) {
		const names = found.missing.map((r) => r.file).join(', ');
		throw new Rejected(
			`${file.name} looks like ${found.closest.longName} (${found.closest.name}), but lacks ${found.missing.length} ` +
				`of its files: ${names}. It needs a complete, non-merged set (a clone set must also hold its parent's files).`,
		);
	}
	throw new Rejected(`${file.name} is not a Neo Geo game GnGeo knows, and holds no Game Boy, SNES or Mega Drive ROM.`);
}

function gbGame(rom: Uint8Array, header: GBHeader, name: string, from: string): Game {
	if (rom.length > MAX_ROM_SIZE) throw new Rejected(`${name} is too large for a Game Boy ROM.`);
	let safe = safeFileName(name, 'game.gb');
	if (safe.toLowerCase() === 'config.txt') safe = 'game.gb';
	return { kind: 'gb', rom, header, name: safe, from };
}

function snesGame(rom: Uint8Array, header: SNESHeader, name: string, from: string): Game {
	if (rom.length > MAX_SNES_ROM_SIZE) throw new Rejected(`${name} is too large for a SNES ROM.`);
	if (header.satellaview) {
		throw new Rejected(`${name} is a Satellaview (BS-X) game, which Snes9x 2002 cannot run: only cartridge games work.`);
	}
	let safe = safeFileName(name, 'game.sfc');
	if (safe.toLowerCase() === 'config.txt') safe = 'game.sfc';
	return { kind: 'snes', rom, header, name: safe, from };
}

function mdGame(rom: Uint8Array, header: MDHeader, name: string, from: string): Game {
	if (rom.length > MAX_MD_ROM_SIZE) throw new Rejected(`${name} is too large for a Mega Drive ROM.`);
	if (header.unsupported) throw new Rejected(`${name} is a ${header.unsupported} game: only Mega Drive cartridges work.`);
	let safe = safeFileName(name, 'game.md');
	if (safe.toLowerCase() === 'config.txt') safe = 'game.md';
	return { kind: 'md', rom, header, name: safe, from };
}

async function dropGame(file: File) {
	status('');
	show('after', false);
	try {
		game = await identify(file);
		if (game.kind === 'gb') {
			const cgb = game.header.cgb;
			const pick = cgb === 'none' ? 'dmg' : 'cgb';
			for (const r of document.querySelectorAll<HTMLInputElement>('input[name=gb-system]')) {
				r.checked = r.value === pick;
				r.disabled = r.value === 'dmg' && cgb === 'only';
			}
		}
		$<HTMLInputElement>('file-name').value = game.name;
	} catch (e) {
		game = null;
		const msg = e instanceof Rejected || e instanceof ZipError ? e.message : `Could not read ${file.name}: ${e}`;
		render();
		status(msg, 'bad');
		return;
	}
	render();
}

/* ---------------------------------------------------------------- the BIOS */

async function dropBios(files: File[]) {
	const added: Candidate[] = [];
	biosMessage = '';
	for (const f of files) {
		const data = await readFile(f);
		if (isZip(data)) {
			try {
				added.push(...zipCandidates(new ZipReader(data), f.name));
			} catch (e) {
				biosMessage = `${f.name}: ${e instanceof Error ? e.message : e}`;
			}
		} else if (data.length <= 1024 * 1024) {
			added.push(fileCandidate(f.name, data));
		}
	}
	// The newest drop comes first
	biosCandidates = [...added, ...biosCandidates];
	if (added.length > 0 && findBios([...REQUIRED_BIOS], added).size === 0 && !biosMessage) {
		biosMessage = `No BIOS files found in ${files.map((f) => f.name).join(', ')}.`;
	}
	render();
}

function wantedBios(driver: Driver): BiosFile[] {
	return [...REQUIRED_BIOS, ...extraBios(driver)];
}

function allBiosCandidates(): Candidate[] {
	return game?.kind === 'neogeo' ? [...biosCandidates, ...game.candidates] : biosCandidates;
}

/* ---------------------------------------------------------------- page */

function render() {
	show('game-panel', game !== null);
	show('options-panel', game !== null);
	show('build-panel', game !== null);
	show('bios-panel', game?.kind === 'neogeo');
	show('gb-system-option', game?.kind === 'gb');
	if (game) {
		// As wide as fits differs between the systems; two is closest to the
		// right proportions on all of them
		const max = maxPixelWidth(game.kind);
		const field = $<HTMLInputElement>('pixel-width');
		field.max = String(max);
		if (!field.checkValidity()) field.value = '2';
		$('pixel-max').textContent = String(max);
	}
	updatePreview();
	if (!game) return;

	const details = $('game-details');
	details.replaceChildren();
	if (game.kind === 'gb') {
		const h = game.header;
		$('game-system').textContent =
			h.cgb === 'only' ? 'Game Boy Color game' : h.cgb === 'enhanced' ? 'Game Boy game with Game Boy Color colours' : 'Game Boy game';
		$('game-title').textContent = h.title || game.name;
		details.append(el('div', 'muted', `${game.from} · ${mb(game.rom.length)}`));
		if (!h.checksumOK) details.append(el('div', 'warn', 'The header checksum is wrong: the boot logo may hang on this ROM.'));
		$('cgb-note').textContent =
			h.cgb === 'none'
				? 'Colour picked by the boot ROM, as when the game is put in a real Game Boy Color'
				: 'Full colour, as the game was made for';
		$('file-name-note').textContent = `Saved as gb/${game.name}; gb/config.txt names it.`;
	} else if (game.kind === 'snes') {
		const h = game.header;
		$('game-system').textContent = 'SNES game';
		$('game-title').textContent = h.title || game.name;
		const saves = h.sramSize > 0 ? `saves (${mb(h.sramSize)})` : 'no saves';
		details.append(el('div', 'muted', `${game.from} · ${mb(game.rom.length)} · ${h.hiROM ? 'HiROM' : 'LoROM'} · ${saves}`));
		if (h.pal) details.append(el('div', 'warn', 'A PAL (50 Hz) version: it runs at 60 Hz, about 20% fast. An NTSC version plays at the right speed.'));
		$('file-name-note').textContent = `Saved as snes/${game.name}; snes/config.txt names it.`;
	} else if (game.kind === 'md') {
		const h = game.header;
		$('game-system').textContent = 'Mega Drive game';
		$('game-title').textContent = h.title || game.name;
		details.append(el('div', 'muted', `${game.from} · ${mb(game.rom.length)} · ${h.pal ? 'PAL (50 Hz)' : 'NTSC (60 Hz)'}${h.saves ? ' · saves' : ''}`));
		if (h.pal) details.append(el('div', 'muted', 'Runs at its right speed on a 60 Hz display too, a little less smoothly than a 60 Hz version.'));
		$('file-name-note').textContent = `Saved as md/${game.name}; md/config.txt names it.`;
	} else {
		const d = game.driver;
		$('game-system').textContent = 'Neo Geo game';
		$('game-title').textContent = d.longName;
		const parent = d.parent && d.parent !== 'neogeo' ? `, a version of ${d.parent}` : '';
		const romCount = new Set(d.roms.filter((r) => !isBiosRegion(r.region)).map((r) => r.crc)).size;
		details.append(el('div', 'muted', `${d.name}${parent} · ${d.year} · all ${romCount} game files present · ${mb(game.zip.files.reduce((n, e) => n + e.size, 0))} unpacked`));
		details.append(el('div', 'muted', 'Repacked uncompressed on the card, which loads much faster.'));
		$('file-name-note').textContent = 'In neogeo/; neogeo/config.txt names it.';
		renderBios(d);
	}
	updateBuild();
}

function renderBios(driver: Driver) {
	const list = $('bios-files');
	list.replaceChildren();
	const found = findBios(wantedBios(driver), allBiosCandidates());
	for (const f of wantedBios(driver)) {
		const c = found.get(f);
		const required = REQUIRED_BIOS.includes(f);
		const li = el('li');
		li.append(el('span', c ? 'ok' : required ? 'bad' : 'warn', c ? '✓ ' : required ? '✗ ' : '! '));
		li.append(el('code', '', f.name));
		li.append(document.createTextNode(` ${f.what} · `));
		li.append(el('span', 'muted', c ? `found in ${c.from}` : required ? 'missing' : 'missing; the game may not run right without it'));
		list.append(li);
	}
	if (biosMessage) list.append(el('li', 'warn', biosMessage));
	const complete = REQUIRED_BIOS.every((f) => found.has(f));
	$('bios-drop').querySelector('strong')!.textContent = complete ? 'BIOS complete' : 'Drop the BIOS here';
	$('bios-drop').querySelector('span')!.textContent = complete
		? 'Drop another BIOS to use it instead'
		: 'neogeo.zip, or the BIOS files themselves';
}

/** The label of the number field in use that has no valid value, if any */
function invalidTVField(): string | undefined {
	const id = checked('picture') === 'border' ? 'border-size' : checked('width') === 'exact' ? 'pixel-width' : null;
	if (id === null || $<HTMLInputElement>(id).checkValidity()) return undefined;
	return document.querySelector(`label[for=${id}]`)?.textContent?.toLowerCase();
}

function ready(): boolean {
	if (!game || busy) return false;
	if (game.kind === 'neogeo') {
		const found = findBios(REQUIRED_BIOS, allBiosCandidates());
		if (found.size < REQUIRED_BIOS.length) return false;
	}
	if (invalidTVField()) return false;
	return $<HTMLInputElement>('file-name').value.trim() !== '';
}

function updateBuild() {
	$<HTMLButtonElement>('build').disabled = !ready();
}

/* ---------------------------------------------------------------- build */

async function decodeAsset(el: Element): Promise<Uint8Array> {
	const b64 = el.textContent ?? '';
	const bin = atob(b64);
	const gz = new Uint8Array(bin.length);
	for (let i = 0; i < bin.length; i++) gz[i] = bin.charCodeAt(i);
	const stream = new Blob([gz]).stream().pipeThrough(new DecompressionStream('gzip'));
	return new Uint8Array(await new Response(stream).arrayBuffer());
}

/** The embedded files: <script id="asset-<group>:<name>"> */
async function loadAssets(): Promise<Assets> {
	const groups: Record<string, FileSet> = { boot: {}, config: {}, data: {}, gb: {}, neogeo: {}, snes: {}, md: {} };
	for (const el of document.querySelectorAll('script[id^="asset-"]')) {
		const [group, name] = el.id.slice(6).split(':');
		groups[group][name] = await decodeAsset(el);
	}
	return {
		boot: groups.boot,
		configTxt: groups.config['config.txt'],
		kernels: { gb: groups.gb, neogeo: groups.neogeo, snes: groups.snes, md: groups.md },
		gngeoData: groups.data['gngeo_data.zip'],
	};
}

function tvOptions(): TVOptions {
	return {
		picture: checked('picture') as Picture,
		border: $<HTMLInputElement>('border-size').valueAsNumber,
		width: checked('width') as Width,
		pixelWidth: $<HTMLInputElement>('pixel-width').valueAsNumber,
		progressive: checked('signal') === '240p',
	};
}

/** The section's summary, and the preview: the whole 4:3 screen (400 x 300 units), the picture in it,
 * and a circle in the game next to a perfect one of the same height */
function updatePreview() {
	const tv = tvOptions();
	const invalid = invalidTVField();
	// What is chosen, for when the section is closed
	const chosen = (name: string) => document.querySelector(`input[name=${name}]:checked`)?.nextSibling?.textContent?.trim();
	$('tv-summary').textContent = invalid
		? `Check the ${invalid}`
		: tv.picture === 'border'
			? `${chosen('picture')}, ${tv.border} % border`
			: `${chosen('picture')}, ${chosen('width')?.toLowerCase()}${tv.width === 'exact' ? ` (${tv.pixelWidth})` : ' width'}, ${chosen('signal')}`;
	$('tv-summary').className = invalid ? 'warn' : 'muted';
	if (!game || invalid) return;
	const l = screenLayout(game.kind, tv);
	const seen = onTV(l, $<HTMLSelectElement>('tv-mode').value as TVMode);
	const set = (id: string, attrs: Record<string, number>) => {
		for (const [k, v] of Object.entries(attrs)) $(id).setAttribute(k, v.toFixed(2));
	};
	const w = 400 * l.width;
	const h = 300 * seen.height;
	const r = 0.36 * Math.min(h, 300);
	const signal = 300 * seen.signalHeight;
	set('preview-signal', { y: (300 - signal) / 2, height: signal });
	set('preview-picture', { x: (400 - w) / 2, y: (300 - h) / 2, width: w, height: h });
	set('preview-circle', { rx: r * seen.stretch, ry: r });
	set('preview-reference', { r });

	const percent = (x: number) => `${Math.round(100 * x)} %`;
	const off = Math.round(100 * seen.stretch) - 100;
	const shape = off === 0 ? 'Circles in the game are round' : `Circles in the game are ${Math.abs(off)} % too ${off < 0 ? 'narrow' : 'wide'}`;
	const cut = seen.cut > 0 ? `${percent(seen.cut / 2)} of the picture is cut off at the top, and as much at the bottom. ` : '';
	$('preview-text').textContent = `The picture fills ${percent(l.width)} of the screen's width and ${percent(Math.min(seen.height, 1))} of its height. ${cut}${shape}.`;
}

function cardInfo(g: Game): CardInfo {
	const now = new Date();
	const pad = (n: number) => String(n).padStart(2, '0');
	return {
		title: g.kind === 'neogeo' ? g.driver.longName : g.header.title,
		made: `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())} ${pad(now.getHours())}:${pad(now.getMinutes())}`,
		builder: $('built').textContent ?? '',
	};
}

async function buildZip() {
	if (!ready() || !game) return;
	busy = true;
	updateBuild();
	show('after', false);
	const tv = tvOptions();
	const info = cardInfo(game);
	const typed = $<HTMLInputElement>('file-name').value;
	try {
		status('Preparing…');
		const assets = await loadAssets();
		let parts: Uint8Array[];
		let label: string;
		if (game.kind === 'gb') {
			let name = safeFileName(typed, game.name);
			if (name.toLowerCase() === 'config.txt') name = game.name;
			const system = checked('gb-system') as GBSystem;
			parts = packGB(assets, { rom: game.rom, romName: name, system, info, ...tv });
			label = name;
		} else if (game.kind === 'snes') {
			let name = safeFileName(typed, game.name);
			if (name.toLowerCase() === 'config.txt') name = game.name;
			parts = packSNES(assets, { rom: game.rom, romName: name, info, ...tv });
			label = name;
		} else if (game.kind === 'md') {
			let name = safeFileName(typed, game.name);
			if (name.toLowerCase() === 'config.txt') name = game.name;
			parts = packMD(assets, { rom: game.rom, romName: name, info, ...tv });
			label = name;
		} else {
			const name = neoGeoFileName(typed, game.driver);
			const found = findBios(wantedBios(game.driver), allBiosCandidates());
			status('Checking the BIOS…');
			const bios = await readBios(found, browserInflate);
			parts = await packNeoGeo(
				assets,
				{ game: game.zip, gameName: name, setName: game.driver.name, info, bios, ...tv, progress: (f) => status(`Repacking the game… ${Math.floor(f * 100)}%`) },
				browserInflate,
			);
			label = name;
		}
		const blob = new Blob(parts as BlobPart[], { type: 'application/zip' });
		const a = document.createElement('a');
		a.href = URL.createObjectURL(blob);
		a.download = `sdcard-${label.replace(/\.[^.]*$/, '')}.zip`;
		document.body.append(a);
		a.click();
		a.remove();
		setTimeout(() => URL.revokeObjectURL(a.href), 60_000);
		status(`Saved ${a.download} (${mb(blob.size)}).`, 'ok');
		show('after', true);
	} catch (e) {
		status(e instanceof Error ? e.message : String(e), 'bad');
	} finally {
		busy = false;
		updateBuild();
	}
}

/* ---------------------------------------------------------------- wiring */

function dropZone(zoneId: string, inputId: string, handle: (files: File[]) => void) {
	const zone = $(zoneId);
	const input = $<HTMLInputElement>(inputId);
	input.addEventListener('change', () => {
		if (input.files && input.files.length > 0) handle([...input.files]);
		input.value = '';
	});
	zone.addEventListener('dragover', (e) => {
		e.preventDefault();
		e.stopPropagation();
		zone.classList.add('over');
	});
	zone.addEventListener('dragleave', () => zone.classList.remove('over'));
	zone.addEventListener('drop', (e) => {
		e.preventDefault();
		e.stopPropagation();
		zone.classList.remove('over');
		const files = [...(e.dataTransfer?.files ?? [])];
		if (files.length > 0) handle(files);
	});
}

// A drop that misses the boxes must not open the file in the tab
window.addEventListener('dragover', (e) => e.preventDefault());
window.addEventListener('drop', (e) => e.preventDefault());

dropZone('game-drop', 'game-input', (files) => void dropGame(files[0]));
dropZone('bios-drop', 'bios-input', (files) => void dropBios(files));
$('build').addEventListener('click', () => void buildZip());
$('file-name').addEventListener('input', updateBuild);
$('tv-mode').addEventListener('change', updatePreview);
for (const id of ['border-size', 'pixel-width']) {
	$(id).addEventListener('input', () => {
		updatePreview();
		updateBuild();
	});
}
function pictureChanged() {
	show('border-option', checked('picture') === 'border');
	show('width-option', checked('picture') === 'lines');
	show('signal-option', checked('picture') === 'lines');
	show('pixel-option', checked('picture') === 'lines' && checked('width') === 'exact');
	updatePreview();
	updateBuild();
}
for (const r of document.querySelectorAll('input[name=picture], input[name=width], input[name=signal]')) r.addEventListener('change', pictureChanged);
pictureChanged(); // the browser may have kept the choice over a reload
render();
