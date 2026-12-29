#!/usr/bin/env node
// Writes site/screens/*.svg, the screen redraws the docs site and the README
// show. It runs site/screen.js with the firmware's FreeSansBold fonts read from
// M5GFX, so build the firmware once first. Then run it from the repository
// root, where .pio/ is:
//
//   node tools/make_site_screens.mjs
//
// The font stays out of the repository. GNU FreeFont is GPL, and only the
// rendered pixels land in the SVG files.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import vm from 'node:vm';

const FONTS = '.pio/libdeps/sticks3/M5GFX/src/lgfx/Fonts/GFXFF';
const SIZES = [12, 18, 24];
// The site sits beside this script in both trees, so it is found from here.
const SITE = fileURLToPath(new URL('../site/', import.meta.url));
const OUT = `${SITE}screens`;

// The file name, the screen, and the state it is drawn in.
const SHOTS = [
  ['launcher', 'launcher', '{ sel: 2 }'],
  ['games', 'folder', '{ folder: app("games"), sel: 0 }'],
  ['level', 'level', '{}'],
  ['analyser', 'analyser', '{}'],
  ['notes', 'notes', '{}'],
  ['divers', 'divers', '{}'],
  ['console', 'console', '{}'],
  ['console-joined', 'console', '{ phones: 1, served: 4 }'],
  ['system', 'system', '{}'],
  ['system-thermal', 'system-thermal', '{}'],
  ['system-screen', 'system-screen', '{}'],
  ['help', 'help', '{}'],
  ['divers-play', 'divers-play', '{}'],
  ['divers-over', 'divers-over', '{}'],
  ['level-protractor', 'level-protractor', '{}'],
  ['level-rotation', 'level-rotation', '{}'],
  ['notes-read', 'notes-read', '{}'],
  ['notes-big', 'notes-big', '{}'],
  ['analyser-waterfall', 'analyser-waterfall', '{}'],
  ['analyser-level', 'analyser-level', '{}'],
  ['analyser-clip', 'analyser-level', '{ clip: true }'],
  ['analyser-cal', 'analyser-cal', '{}'],
  ['mines', 'mine', '{}'],
  ['pix', 'pix', '{}'],
  ['vibration', 'vibe', '{}'],
  ['shock-log', 'shocklog', '{}'],
  ['throw', 'throw', '{}'],
  ['bus', 'i2c', '{}'],
  ['sensors', 'sensors', '{}'],
  ['mines-board', 'mine-board', '{}'],
  ['pix-board', 'pix-board', '{}'],
  ['calibration', 'calib', '{}'],
  ['calibration-mic', 'calib-mic', '{}'],
  ['calibration-speaker', 'calib-speaker', '{}'],
  ['system-settings', 'system-settings', '{}'],
  ['level-reversal', 'level-reversal', '{}'],
  ['bus-registers', 'i2c-regs', '{}'],
  ['bus-empty', 'i2c', '{ empty: true }'],
  ['shock-log-tilt', 'shocklog', '{ tilt: true }'],
  ['throw-list', 'throw-list', '{}'],
  ['sensors-qmp6988', 'sensors', '{ part: 1 }'],
  ['ruler-empty', 'ruler', '{}'],
  ['ruler-mm', 'ruler', '{ text: "mm" }'],
  ['ruler-inch', 'ruler', '{ text: "inch", hint: "A mm" }'],
];

/** Parses an Adafruit GFX font header into the shape screen.js reads. */
function gfxFont(path) {
  const src = readFileSync(path, 'utf8');
  const bitmaps = src.slice(src.indexOf('Bitmaps[]'), src.indexOf('Glyphs[]'));
  const table = src.slice(src.indexOf('Glyphs[]'), src.indexOf('const GFXfont'));
  const bits = [...bitmaps.matchAll(/0x([0-9A-Fa-f]{2})/g)].map((m) => parseInt(m[1], 16));
  const glyphs = [...table.matchAll(/\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}/g)]
    .map((m) => m.slice(1).map(Number));
  // LovyanGFX takes the metrics from every glyph but the last.
  const metric = glyphs.slice(0, -1);
  const above = Math.max(...metric.map(([, , , , , yo]) => -yo));
  const below = Math.max(...metric.map(([, , h, , , yo]) => h + yo));
  return { bits, glyphs, first: 0x20, baseline: above, height: above + below };
}

const code = [
  `const FONT_GFX = ${JSON.stringify(Object.fromEntries(SIZES.map((pt) => [pt, gfxFont(`${FONTS}/FreeSansBold${pt}pt7b.h`)])))};`,
  readFileSync(`${SITE}fonts.js`, 'utf8'),
  readFileSync(`${SITE}screen.js`, 'utf8'),
  'const app = (id) => APPS.find((a) => a.id === id);',
  `[${SHOTS.map(([file, name, st]) => `[${JSON.stringify(file)}, screenSvg(${JSON.stringify(name)}, ${st})]`).join(',')}]`,
].join('\n');

mkdirSync(OUT, { recursive: true });
for (const [file, svg] of vm.runInNewContext(code)) {
  writeFileSync(`${OUT}/${file}.svg`, svg + '\n');
  console.log(`wrote site/screens/${file}.svg  ${svg.length} bytes`);
}
