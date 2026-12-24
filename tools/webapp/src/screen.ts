// The systems' screens on composite video. Follows src/video.h.

export type System = 'gb' | 'neogeo' | 'snes' | 'md';

/** SCREEN_WIDTH of src/video.h */
const SCREEN_WIDTH: Record<System, number> = { gb: 160, neogeo: 304, snes: 256, md: 320 };

/** The TV pixels per line */
const COLUMNS = 720;

/** How many TV pixels wide the game's pixels can be */
export const maxPixelWidth = (system: System) => Math.floor(COLUMNS / SCREEN_WIDTH[system]);
