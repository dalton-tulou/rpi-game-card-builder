// Game Boy cartridge header (0x100-0x14F)

const LOGO = [
	0xce, 0xed, 0x66, 0x66, 0xcc, 0x0d, 0x00, 0x0b, 0x03, 0x73, 0x00, 0x83, 0x00, 0x0c, 0x00, 0x0d,
	0x00, 0x08, 0x11, 0x1f, 0x88, 0x89, 0x00, 0x0e, 0xdc, 0xcc, 0x6e, 0xe6, 0xdd, 0xdd, 0xd9, 0x99,
	0xbb, 0xbb, 0x67, 0x63, 0x6e, 0x0e, 0xec, 0xcc, 0xdd, 0xdc, 0x99, 0x9f, 0xbb, 0xb9, 0x33, 0x3e,
];

export type CGBSupport = 'none' | 'enhanced' | 'only';

export interface GBHeader {
	title: string;
	cgb: CGBSupport;
	sgb: boolean;
	/** Header checksum is right (the boot ROM refuses the game otherwise) */
	checksumOK: boolean;
	logoOK: boolean;
}

export const MAX_ROM_SIZE = 8 * 1024 * 1024; // the kernel's limit

/** The header, or null if this is not a Game Boy ROM */
export function parseGBHeader(rom: Uint8Array, fileName = ''): GBHeader | null {
	if (rom.length < 0x150) return null;
	const logoOK = LOGO.every((b, i) => rom[0x104 + i] === b);
	let x = 0;
	for (let i = 0x134; i <= 0x14c; i++) x = (x - rom[i] - 1) & 0xff;
	const checksumOK = x === rom[0x14d];
	const gbName = /\.(gb|gbc|cgb|sgb|dmg)$/i.test(fileName);
	if (!logoOK && !(checksumOK && gbName)) return null;

	const flag = rom[0x143];
	const cgb: CGBSupport = flag === 0xc0 ? 'only' : flag & 0x80 ? 'enhanced' : 'none';
	const titleEnd = cgb === 'none' ? 0x144 : 0x13f;
	let title = '';
	for (let i = 0x134; i < titleEnd && rom[i] !== 0; i++) {
		const c = rom[i];
		title += c >= 0x20 && c < 0x7f ? String.fromCharCode(c) : '';
	}
	return { title: title.trim(), cgb, sgb: rom[0x146] === 0x03, checksumOK, logoOK };
}
