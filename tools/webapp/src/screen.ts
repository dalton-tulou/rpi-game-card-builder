// Where the kernel puts the picture on a composite (4:3) screen, for
// the page's preview. Follows CVideo::Initialize() in src/video.cpp: change
// them together.

import type { TVOptions } from './pack.ts';

export type System = 'gb' | 'neogeo' | 'snes' | 'md';

/** The picture's width with exact lines, in percent of the right one */
export const WIDTH_PERCENT = { narrow: 75, proportional: 100, wide: 133 };

/** SCREEN_WIDTH, SCREEN_HEIGHT and SCREEN_PIXEL_W:H of src/video.h */
const SCREENS: Record<System, { width: number; height: number; pixelW: number; pixelH: number }> = {
	gb: { width: 160, height: 144, pixelW: 1, pixelH: 1 },
	neogeo: { width: 304, height: 224, pixelW: 1, pixelH: 1 },
	snes: { width: 256, height: 224, pixelW: 8, pixelH: 7 },
	md: { width: 320, height: 224, pixelW: 32, pixelH: 35 },
};

/** How long one TV pixel lasts, in ns: they are sent at 13.5 MHz */
const COLUMN_TIME = 1000 / 13.5;
/** The TV pixels per line, and the lines of one field */
const COLUMNS = 720;
const fieldLines = (pal: boolean) => (pal ? 288 : 240);

export interface Layout {
	/** The framebuffer, which the GPU stretches to the whole screen */
	fbWidth: number;
	fbHeight: number;
	/** The picture's size as a fraction of the screen's; a width over 1 is cut off at the sides */
	width: number;
	height: number;
	/** How wide things look next to the right proportions: 1 = right */
	stretch: number;
}

/** How long the game's pixels last with exact lines, in ns with one decimal:
 * what gives the width asked for */
export function pixelTime(system: System, width: keyof typeof WIDTH_PERCENT, pal = false): number {
	const s = SCREENS[system];
	const pixels = (fieldLines(pal) * 4 * s.pixelH) / (3 * s.pixelW); // of the right shape, across the screen
	const line = COLUMNS * COLUMN_TIME;
	return Math.floor(((line / pixels) * WIDTH_PERCENT[width]) / 10) / 10;
}

const roundEven = (num: number, denom: number) => Math.floor((2 * num + denom) / (2 * denom)) & ~1;

export function screenLayout(system: System, tv: TVOptions): Layout {
	const s = SCREENS[system];
	const lines = tv.picture === 'lines';
	const percent = 100 - 2 * (tv.picture === 'border' ? tv.border : 0);

	const fbHeight = lines ? fieldLines(tv.pal) : roundEven(s.height * 100, percent);
	let fbWidth: number;
	if (lines) {
		// The picture may be wider than the screen, and is then cut off. (The
		// kernel draws every row twice, which looks the same here.)
		fbWidth = roundEven(COLUMNS * COLUMN_TIME, pixelTime(system, tv.width, tv.pal));
	} else {
		fbWidth = Math.max(roundEven(fbHeight * 4 * s.pixelH, 3 * s.pixelW), s.width, roundEven(s.width * 100, percent));
		fbWidth = (fbWidth + 7) & ~7;
	}

	return {
		fbWidth,
		fbHeight,
		width: s.width / fbWidth,
		height: s.height / fbHeight,
		stretch: ((4 / 3) * fbHeight * s.pixelH) / (fbWidth * s.pixelW),
	};
}

/** What a 4:3 TV can do to the picture's height: squeeze it so a 16:9 picture
 * that fills the signal gets its right shape, or expand it so a letterboxed
 * one fills the screen. The width stays the same.
 * Philips TVs call them Compress 16:9 and Expand 4:3. */
export const TV_MODES = { normal: 1, compress: 3 / 4, expand: 4 / 3 };
export type TVMode = keyof typeof TV_MODES;

export interface OnTV {
	/** The signal's and the picture's height as a fraction of the screen's; over 1 is cut off */
	signalHeight: number;
	height: number;
	/** As in Layout */
	stretch: number;
	/** The part of the picture's rows that is cut off, top and bottom together */
	cut: number;
}

export function onTV(l: Layout, mode: TVMode): OnTV {
	const scale = TV_MODES[mode];
	const height = l.height * scale;
	return { signalHeight: scale, height, stretch: l.stretch / scale, cut: Math.max(0, 1 - 1 / height) };
}
