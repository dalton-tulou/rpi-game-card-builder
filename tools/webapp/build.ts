// Builds the Raspberry Pi Game Card Builder: one HTML file with the page's script, GnGeo's
// driver list and every file the card needs (zstd, base64) inside it.
//
//   node tools/webapp/build.ts --src tools/webapp --out <html>   (make webapp)
//                  --gb-kernels <dir> --neogeo-kernels <dir> --snes-kernels <dir>
//                  --md-kernels <dir>  (kernel*.img in each)
//                  --boot <firmware dir> --boot-files "<names>"
//                  --config-txt <file> --gngeo-data <zip> --root <repository>
//                  [--scaletest 1]  (says how the test kernels are used)
//
// The kernels' licences conflict when they are passed on, and so when this file is: see
// LICENSES.md. Their texts go with them, as LICENSES.txt (licences.ts).

import { build } from 'esbuild';
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import { constants, inflateRawSync, zstdCompressSync } from 'zlib';
import { parseDrv, type Driver } from './src/drivers.ts';
import { crc32, ZipReader } from './src/zip.ts';
import { licenceText, sourceVersion } from './licences.ts';

/** For the page with the kernels of SCALETEST=1 */
const SCALETEST_NOTE = `	<p class="panel"><strong>Test build.</strong> On composite video, hold Select and press left or right in the game
	(Backspace and the arrow keys on a keyboard) to change the horizontal scaling method. Its name is shown for a few
	seconds, with how many screen refreshes came without a new picture since the change. The picture is always drawn
	with exact lines, at the width chosen here.</p>
`;

function args(): Record<string, string> {
	const out: Record<string, string> = {};
	const a = process.argv.slice(2);
	for (let i = 0; i < a.length; i += 2) {
		if (!a[i].startsWith('--') || a[i + 1] === undefined) throw new Error(`bad argument ${a[i]}`);
		out[a[i].slice(2)] = a[i + 1];
	}
	for (const k of ['src', 'out', 'gb-kernels', 'neogeo-kernels', 'snes-kernels', 'md-kernels', 'boot', 'boot-files', 'config-txt', 'gngeo-data', 'root'])
		if (!out[k]) throw new Error(`missing --${k}`);
	return out;
}

async function drivers(gngeoData: Uint8Array): Promise<Driver[]> {
	const zip = new ZipReader(gngeoData);
	const out: Driver[] = [];
	// Zip order, as the kernel walks it (the first of equal matches wins)
	const files = zip.files.filter((e) => /^rom\/.*\.drv$/.test(e.name)).sort((x, y) => x.localOffset - y.localOffset);
	for (const e of files) {
		const d = parseDrv(await zip.read(e, async (raw) => inflateRawSync(raw)));
		if (d) out.push(d);
	}
	if (out.length < 100) throw new Error(`only ${out.length} drivers in gngeo_data.zip`);
	return out;
}

function escapeScript(s: string): string {
	return s.replace(/<\/script/gi, '<\\/script').replace(/<!--/g, '<\\!--');
}

/** All files in one zstd frame: the kernels have much code in common, which is then stored once.
 * The same Pi model's kernels go next to each other, as they are the most alike. */
function packAssets(contents: [string, Uint8Array][]): string {
	const key = ([id]: [string, Uint8Array]) => id.replace(/^(gb|neogeo|snes|md):(.*)$/, '0 $2 $1');
	const sorted = [...contents].sort((x, y) => (key(x) < key(y) ? -1 : 1));
	const all = Buffer.concat(sorted.map(([, data]) => data));
	const packed = zstdCompressSync(all, {
		params: {
			[constants.ZSTD_c_compressionLevel]: 22,
			[constants.ZSTD_c_windowLog]: 25, // the most that fzstd can unpack
			[constants.ZSTD_c_enableLongDistanceMatching]: 1,
		},
	});
	const index = { files: sorted.map(([id, data]) => [id, data.length]), crc: crc32(all) };
	return `<script type="application/json" id="asset-index">${JSON.stringify(index)}</script>\n` +
		`<script type="application/octet-stream" id="assets">${packed.toString('base64')}</script>\n`;
}

async function main() {
	const a = args();
	const srcDir = a.src;

	// By <group>:<file name on the card>
	const files: Record<string, string> = {
		'config:config.txt': a['config-txt'],
		'data:gngeo_data.zip': a['gngeo-data'],
	};
	for (const name of a['boot-files'].split(/\s+/).filter(Boolean)) files[`boot:${name}`] = join(a.boot, name);
	for (const system of ['gb', 'neogeo', 'snes', 'md']) {
		const dir = a[`${system}-kernels`];
		const kernels = readdirSync(dir).filter((f) => /^kernel.*\.img$/.test(f));
		if (kernels.length === 0) throw new Error(`no kernel*.img in ${dir}`);
		for (const k of kernels) files[`${system}:${k}`] = join(dir, k);
	}
	const version = sourceVersion(a.root);
	const contents = Object.entries(files).map(([id, path]): [string, Uint8Array] => [id, readFileSync(path)]);
	contents.push(['data:LICENSES.txt', new TextEncoder().encode(licenceText(a.root, version))]);
	const assets = packAssets(contents);
	console.log(`kernels: ${Object.keys(files).filter((k) => /^(gb|neogeo|snes|md):/.test(k)).join(', ')}`);

	const driverList = await drivers(readFileSync(a['gngeo-data']));

	const script = await build({
		entryPoints: [join(srcDir, 'src', 'main.ts')],
		bundle: true,
		format: 'iife',
		target: 'es2022',
		minify: true,
		write: false,
		logLevel: 'warning',
	});

	const template = readFileSync(join(srcDir, 'src', 'page.html'), 'utf8');
	const now = new Date();
	const pad = (n: number) => String(n).padStart(2, '0');
	const stamp = `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())} ${pad(now.getHours())}:${pad(now.getMinutes())}`;
	const html = template
		.replace('<!--BUILT-->', stamp)
		.replace('<!--VERSION-->', version.replace(/^[0-9a-f]{40}/, (c) => `<a href="https://github.com/dalton-tulou/rpi-game-card-builder/tree/${c}">${c.slice(0, 7)}</a>`))
		.replace('<!--NOTE-->\n', a.scaletest === '1' ? SCALETEST_NOTE : '')
		.replace('<!--ASSETS-->', () => assets +
			`<script type="application/json" id="drivers">${escapeScript(JSON.stringify(driverList))}</script>`)
		.replace('<!--SCRIPT-->', () => `<script>${escapeScript(script.outputFiles[0].text)}</script>`);

	mkdirSync(dirname(a.out), { recursive: true });
	writeFileSync(a.out, html);
	console.log(`source: ${version}`);
	console.log(`${a.out}: ${(html.length / 1048576).toFixed(1)} MB, ${driverList.length} Neo Geo drivers`);
}

main().catch((e) => {
	console.error(e instanceof Error ? e.message : e);
	process.exit(1);
});
