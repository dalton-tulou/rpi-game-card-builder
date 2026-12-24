// Where the kernel puts the picture on a composite (NTSC, 4:3) screen, for
// the page's preview. Follows CVideo::Initialize() in src/video.cpp: change
// them together.

import { type TVOptions, WIDTH_PERCENT } from './pack.ts';

export type System = 'gb' | 'neogeo' | 'snes' | 'md';

/** SCREEN_WIDTH, SCREEN_HEIGHT and SCREEN_PIXEL_W:H of src/video.h */
const SCREENS: Record<System, { width: number; height: number; pixelW: number; pixelH: number }> = {
	gb: { width: 160, height: 144, pixelW: 1, pixelH: 1 },
	neogeo: { width: 304, height: 224, pixelW: 1, pixelH: 1 },
	snes: { width: 256, height: 224, pixelW: 8, pixelH: 7 },
	md: { width: 320, height: 224, pixelW: 32, pixelH: 35 },
};

/** The TV pixels per line, and the lines of one field */
const COLUMNS = 720;
const FIELD_LINES = 240;

export interface Layout {
	/** The framebuffer, which the GPU stretches to the whole screen */
	fbWidth: number;
	fbHeight: number;
	/** The picture's size as a fraction of the screen's */
	width: number;
	height: number;
	/** How wide things look next to the right proportions: 1 = right */
	stretch: number;
}

/** How many TV pixels wide the game's pixels can be */
export const maxPixelWidth = (system: System) => Math.floor(COLUMNS / SCREENS[system].width);

const roundEven = (num: number, denom: number) => Math.floor((2 * num + denom) / (2 * denom)) & ~1;

export function screenLayout(system: System, tv: TVOptions): Layout {
	const s = SCREENS[system];
	const lines = tv.picture === 'lines';
	const exact = lines && tv.width === 'exact';
	const widthPercent = lines && tv.width !== 'exact' ? WIDTH_PERCENT[tv.width] : 100;
	const percent = 100 - 2 * (tv.picture === 'border' ? tv.border : 0);

	const fbHeight = lines ? FIELD_LINES : roundEven(s.height * 100, percent);
	let fbWidth = roundEven(fbHeight * 4 * s.pixelH * 100, 3 * s.pixelW * widthPercent);
	if (exact) fbWidth = Math.floor(COLUMNS / Math.min(tv.pixelWidth, maxPixelWidth(system)));
	fbWidth = Math.max(fbWidth, s.width, roundEven(s.width * 100, percent));
	if (!exact) fbWidth = (fbWidth + (lines ? 4 : 7)) & ~7;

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
