// Minimal zip reading and writing for the SD card builder.
// Reading: central directory (names, CRCs, sizes) and entry data, stored or
// deflated. Writing: stored (uncompressed) entries only, which the kernels
// read fastest. No zip64: Neo Geo sets are far below 4 GB.

const CRC_TABLE = (() => {
	const t = new Uint32Array(256);
	for (let n = 0; n < 256; n++) {
		let c = n;
		for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
		t[n] = c >>> 0;
	}
	return t;
})();

export function crc32(data: Uint8Array, crc = 0): number {
	let c = ~crc >>> 0;
	for (let i = 0; i < data.length; i++) c = CRC_TABLE[(c ^ data[i]) & 0xff] ^ (c >>> 8);
	return ~c >>> 0;
}

export type Inflate = (raw: Uint8Array, size: number) => Promise<Uint8Array>;

/** Raw deflate via the browser's DecompressionStream */
export const browserInflate: Inflate = async (raw) => {
	const stream = new Blob([raw as BlobPart]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
	return new Uint8Array(await new Response(stream).arrayBuffer());
};

export interface ZipEntry {
	name: string;
	crc: number;
	method: number;
	compressedSize: number;
	size: number;
	localOffset: number;
}

export class ZipError extends Error {}

const le16 = (b: Uint8Array, p: number) => b[p] | (b[p + 1] << 8);
const le32 = (b: Uint8Array, p: number) => (b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (b[p + 3] << 24)) >>> 0;

export function isZip(data: Uint8Array): boolean {
	return data.length >= 4 && le32(data, 0) === 0x04034b50;
}

export class ZipReader {
	readonly entries: ZipEntry[] = [];
	private readonly data: Uint8Array;

	constructor(data: Uint8Array) {
		this.data = data;
		let end = -1;
		for (let i = data.length - 22; i >= Math.max(0, data.length - 22 - 0xffff); i--) {
			if (le32(data, i) === 0x06054b50) {
				end = i;
				break;
			}
		}
		if (end < 0) throw new ZipError('not a zip file');
		const count = le16(data, end + 10);
		let p = le32(data, end + 16);
		const decoder = new TextDecoder();
		for (let i = 0; i < count; i++) {
			if (p + 46 > data.length || le32(data, p) !== 0x02014b50) throw new ZipError('damaged zip directory');
			const nameLen = le16(data, p + 28);
			this.entries.push({
				method: le16(data, p + 10),
				crc: le32(data, p + 16),
				compressedSize: le32(data, p + 20),
				size: le32(data, p + 24),
				localOffset: le32(data, p + 42),
				name: decoder.decode(data.subarray(p + 46, p + 46 + nameLen)),
			});
			p += 46 + nameLen + le16(data, p + 30) + le16(data, p + 32);
		}
	}

	/** Files only, without directories */
	get files(): ZipEntry[] {
		return this.entries.filter((e) => !e.name.endsWith('/'));
	}

	find(name: string): ZipEntry | undefined {
		const lower = name.toLowerCase();
		return this.files.find((e) => baseName(e.name).toLowerCase() === lower);
	}

	/** The entry's data, checked against its CRC */
	async read(entry: ZipEntry, inflate: Inflate): Promise<Uint8Array> {
		const p = entry.localOffset;
		if (le32(this.data, p) !== 0x04034b50) throw new ZipError(`${entry.name}: damaged zip entry`);
		const start = p + 30 + le16(this.data, p + 26) + le16(this.data, p + 28);
		const raw = this.data.subarray(start, start + entry.compressedSize);
		let out: Uint8Array;
		if (entry.method === 0) out = raw;
		else if (entry.method === 8) out = await inflate(raw, entry.size);
		else throw new ZipError(`${entry.name}: unsupported compression (method ${entry.method})`);
		if (out.length !== entry.size || crc32(out) !== entry.crc) throw new ZipError(`${entry.name}: data is damaged (CRC mismatch)`);
		return out;
	}
}

export function baseName(path: string): string {
	return path.slice(path.lastIndexOf('/') + 1);
}

/** Writes a zip of stored entries. Data is kept by reference until blob(). */
export class ZipWriter {
	private parts: Uint8Array[] = [];
	private central: Uint8Array[] = [];
	private offset = 0;
	private count = 0;
	private readonly encoder = new TextEncoder();
	// 2026-01-01 00:00 in DOS format; the date is not important
	private readonly dosTime = 0;
	private readonly dosDate = ((2026 - 1980) << 9) | (1 << 5) | 1;

	add(name: string, data: Uint8Array, crc = crc32(data)): void {
		const nameBytes = this.encoder.encode(name);
		const local = new Uint8Array(30 + nameBytes.length);
		const lv = new DataView(local.buffer);
		lv.setUint32(0, 0x04034b50, true);
		lv.setUint16(4, 10, true); // version needed
		lv.setUint16(6, 0x0800, true); // UTF-8 names
		lv.setUint16(8, 0, true); // stored
		lv.setUint16(10, this.dosTime, true);
		lv.setUint16(12, this.dosDate, true);
		lv.setUint32(14, crc, true);
		lv.setUint32(18, data.length, true);
		lv.setUint32(22, data.length, true);
		lv.setUint16(26, nameBytes.length, true);
		local.set(nameBytes, 30);

		const cen = new Uint8Array(46 + nameBytes.length);
		const cv = new DataView(cen.buffer);
		cv.setUint32(0, 0x02014b50, true);
		cv.setUint16(4, 0x031e, true); // made by: Unix, 3.0
		cv.setUint16(6, 10, true);
		cv.setUint16(8, 0x0800, true);
		cv.setUint16(10, 0, true);
		cv.setUint16(12, this.dosTime, true);
		cv.setUint16(14, this.dosDate, true);
		cv.setUint32(16, crc, true);
		cv.setUint32(20, data.length, true);
		cv.setUint32(24, data.length, true);
		cv.setUint16(28, nameBytes.length, true);
		cv.setUint32(38, (0o100644 << 16) >>> 0, true); // -rw-r--r--
		cv.setUint32(42, this.offset, true);
		cen.set(nameBytes, 46);

		this.parts.push(local, data);
		this.central.push(cen);
		this.offset += local.length + data.length;
		this.count++;
		if (this.offset > 0xffffffff || this.count > 0xffff) throw new ZipError('the zip would be too large');
	}

	/** Every part of the finished zip, in order */
	finish(): Uint8Array[] {
		const size = this.central.reduce((n, c) => n + c.length, 0);
		const end = new Uint8Array(22);
		const ev = new DataView(end.buffer);
		ev.setUint32(0, 0x06054b50, true);
		ev.setUint16(8, this.count, true);
		ev.setUint16(10, this.count, true);
		ev.setUint32(12, size, true);
		ev.setUint32(16, this.offset, true);
		return [...this.parts, ...this.central, end];
	}
}
