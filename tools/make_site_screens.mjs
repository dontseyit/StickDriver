#!/usr/bin/env node
// Writes site/screens/*.svg, the screen redraws the docs site and the README
// show. It runs site/screen.js with the firmware's FreeSansBold fonts read from
// M5GFX, so build the firmware once first. Then run:
//
//   node tools/make_site_screens.mjs
//
// The font stays out of the repository. GNU FreeFont is GPL, and only the
// rendered pixels land in the SVG files.
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import vm from 'node:vm';

const FONTS = '.pio/libdeps/sticks3/M5GFX/src/lgfx/Fonts/GFXFF';
const SIZES = [12, 18, 24];
const OUT = 'site/screens';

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
  ['audio', 'folder', '{ folder: app("audio"), sel: 0 }'],
  ['notes-read', 'notes-read', '{}'],
  ['notes-big', 'notes-big', '{}'],
  ['analyser-waterfall', 'analyser-waterfall', '{}'],
  ['analyser-level', 'analyser-level', '{}'],
  ['analyser-clip', 'analyser-level', '{ clip: true }'],
  ['analyser-cal', 'analyser-cal', '{}'],
  ['splash', 'splash', '{}'],
  ['mines', 'mine', '{}'],
  ['pix', 'pix', '{}'],
  ['shake', 'folder', '{ folder: app("shake"), sel: 0 }'],
  ['vibration', 'vibe', '{}'],
  ['shock-log', 'shocklog', '{}'],
  ['throw', 'throw', '{}'],
  ['port', 'folder', '{ folder: app("port"), sel: 0 }'],
  ['bus', 'i2c', '{}'],
  ['sensors', 'sensors', '{}'],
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
  readFileSync('site/fonts.js', 'utf8'),
  readFileSync('site/screen.js', 'utf8'),
  'const app = (id) => APPS.find((a) => a.id === id);',
  `[${SHOTS.map(([file, name, st]) => `[${JSON.stringify(file)}, screenSvg(${JSON.stringify(name)}, ${st})]`).join(',')}]`,
].join('\n');

mkdirSync(OUT, { recursive: true });
for (const [file, svg] of vm.runInNewContext(code)) {
  writeFileSync(`${OUT}/${file}.svg`, svg + '\n');
  console.log(`wrote ${OUT}/${file}.svg  ${svg.length} bytes`);
}
