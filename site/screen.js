// Redraws StickDriver screens from the firmware's draw code, as SVG. Colours pass through RGB565 as the panel shows them. Needs fonts.js
// loaded first. Font 0 is Font0, 2 is Font2, and 12, 18 and 24 are FreeSansBold
// at that size. tools/make_site_screens.mjs loads those as FONT_GFX; without
// them the browser stands in.

const T = {
  bg: '#0A0C10', surface: '#161A22', line: '#2A313D', text: '#E6EDF3',
  dim: '#7D8590', faint: '#4A525E', amber: '#FFB300', cyan: '#39C5CF',
  ok: '#3FB950', warn: '#D29922', err: '#F85149',
  blue: '#5A9CFF',
};

/** Rounds a colour to RGB565 and back, as the ST7789 receives it. */
function q565(hex) {
  const n = parseInt(hex.slice(1), 16);
  const r = (n >> 16) & 0xf8, g = (n >> 8) & 0xfc, b = n & 0xf8;
  return '#' + ((r | r >> 5) << 16 | (g | g >> 6) << 8 | (b | b >> 5)).toString(16).padStart(6, '0');
}

/**
 * Picks kText or kBg for text on a fill, as readableOn() in mathx/Contrast.h
 * does: the luma of the RGB565 colour, and dark text from 100 up.
 */
function readableOn(hex) {
  const n = parseInt(hex.slice(1), 16);
  const r = (((n >> 19) & 0x1f) * 255 / 31) | 0, g = (((n >> 10) & 0x3f) * 255 / 63) | 0, b = (((n >> 3) & 0x1f) * 255 / 31) | 0;
  return (r * 54 + g * 183 + b * 19) >> 8 >= 100 ? T.bg : T.text;
}

class Scr {
  /** Draws a w x h panel through `ctx`, which needs fillStyle and fillRect. */
  constructor(ctx, w, h) {
    this.c = ctx;
    this.w = w; this.h = h;
  }
  rect(x, y, w, h, col) { this.c.fillStyle = q565(col); this.c.fillRect(x, y, w, h); }
  px(x, y, col) { this.rect(x, y, 1, 1, col); }
  hline(x, y, w, col) { this.rect(x, y, w, 1, col); }
  vline(x, y, h, col) { this.rect(x, y, 1, h, col); }
  clear() { this.rect(0, 0, this.w, this.h, T.bg); }
  frame(x, y, w, h, col) {
    this.hline(x, y, w, col); this.hline(x, y + h - 1, w, col);
    this.vline(x, y, h, col); this.vline(x + w - 1, y, h, col);
  }
  /** Fills a circle with the midpoint steps of LovyanGFX fillCircle, so the same pixels light. */
  fillCircle(cx, cy, r, col) {
    this.hline(cx - r, cy, r * 2 + 1, col);
    if (r <= 0) return;
    let f = 1 - r, ddFy = -(r << 1), ddFx = 1, i = 0;
    do {
      let len = 0;
      while (f < 0) { f += (ddFx += 2); len++; }
      i += len;
      f += (ddFy += 2);
      if (len) this.rect(cx - r, cy + i - len + 1, r * 2 + 1, len, col);
      this.hline(cx - i, cy + r, i * 2 + 1, col);
      this.hline(cx - i, cy - r, i * 2 + 1, col);
      if (len) this.rect(cx - r, cy - i, r * 2 + 1, len, col);
    } while (i < --r);
  }
  circle(cx, cy, r, col) {
    let x = r, y = 0, e = 1 - r;
    while (x >= y) {
      for (const [a, b] of [[x, y], [y, x], [-y, x], [-x, y], [-x, -y], [-y, -x], [y, -x], [x, -y]])
        this.px(cx + a, cy + b, col);
      y++;
      if (e < 0) e += 2 * y + 1; else { x--; e += 2 * (y - x) + 1; }
    }
  }
  /** Fills a rounded rectangle with the steps of LovyanGFX fillRoundRect, corner pixel for corner pixel. */
  roundRect(x, y, w, h, r, col) {
    const y2 = y + r, y1 = y + h - r - 1, x0 = x + r;
    let ddFy = -(r << 1), f = 1 - r, ddFx = 1, len = 0;
    const delta = w + ddFy;
    this.rect(x, y2, w, h + ddFy, col);
    for (let i = 0; i <= r; i++) {
      len++;
      if (f >= 0) {
        this.rect(x0 - r, y2 - i, (r << 1) + delta, len, col);
        this.rect(x0 - r, y1 + i - len + 1, (r << 1) + delta, len, col);
        if (i === r) break;
        len = 0;
        this.hline(x0 - i, y1 + r, (i << 1) + delta, col);
        ddFy += 2;
        f += ddFy;
        this.hline(x0 - i, y2 - r, (i << 1) + delta, col);
        r--;
      }
      ddFx += 2;
      f += ddFx;
    }
  }
  bitmap(x, y, rows, w, col) {
    rows.forEach((bits, r) => {
      for (let i = 0; i < w; i++) if (bits & (0x80 >> i)) this.px(x + i, y + r, col);
    });
  }

  width(str, font) {
    if (font === 0) return str.length * 6;
    if (font === 2) return [...str].reduce((s, ch) => s + glyph2(ch)[0], 0);
    const gfx = gfxFont(font);
    if (gfx) return [...str].reduce((s, ch) => s + glyphGfx(gfx, ch)[3], 0);
    const m = document.createElement('canvas').getContext('2d');
    m.font = bigFont(font);
    return Math.round(m.measureText(str).width);
  }

  /** Draws text with M5GFX datums: 'tl', 'ml', 'mc', 'mr'. */
  text(x, y, str, col, font = 0, datum = 'ml') {
    str = String(str);
    const w = this.width(str, font);
    const h = font === 0 ? 8 : font === 2 ? 16 : null;
    if (datum[1] === 'c') x -= w >> 1;
    if (datum[1] === 'r') x -= w;
    if (h === null) {
      const gfx = gfxFont(font);
      return gfx ? this.gfxText(x, y, str, col, gfx, datum) : this.bigText(x, y, str, col, font, datum);
    }
    if (datum[0] === 'm') y -= h >> 1;
    for (const ch of str) {
      if (font === 0) {
        const cols = FONT0[(ch.charCodeAt(0) - 32)] || FONT0[31];
        cols.forEach((bits, cx) => {
          for (let r = 0; r < 8; r++) if (bits & (1 << r)) this.px(x + cx, y + r, col);
        });
        x += 6;
      } else {
        const [gw, bitsW, rows] = glyph2(ch);
        rows.forEach((bits, r) => {
          for (let i = 0; i < gw; i++) if (bits & (1 << (bitsW - 1 - i))) this.px(x + i, y + r, col);
        });
        x += gw;
      }
    }
  }

  /** Draws Font0 at an integer scale, centred on (x, y), as setTextSize does. */
  textScaled(x, y, str, col, k) {
    x -= (str.length * 6 - 1) * k >> 1;
    y -= 4 * k;
    for (const ch of str) {
      FONT0[ch.charCodeAt(0) - 32].forEach((bits, cx) => {
        for (let r = 0; r < 8; r++) if (bits & (1 << r)) this.rect(x + cx * k, y + r * k, k, k, col);
      });
      x += 6 * k;
    }
  }

  /** Draws a GFX font with the metrics LovyanGFX takes from it. */
  gfxText(x, y, str, col, f, datum) {
    if (datum[0] === 'm') y -= f.height >> 1;
    for (const ch of str) {
      const [off, w, h, adv, xo, yo] = glyphGfx(f, ch);
      for (let i = 0; i < w * h; i++)
        if (f.bits[off + (i >> 3)] & (0x80 >> (i & 7))) this.px(x + xo + i % w, y + f.baseline + yo + (i / w | 0), col);
      x += adv;
    }
  }

  /** Stands in for FreeSansBold in the browser: draws with the browser, then drops the anti-aliasing. */
  bigText(x, y, str, col, font, datum) {
    const tmp = document.createElement('canvas');
    tmp.width = this.w; tmp.height = this.h;
    const t = tmp.getContext('2d');
    t.font = bigFont(font);
    t.textBaseline = datum[0] === 'm' ? 'middle' : 'top';
    t.fillStyle = '#fff';
    t.fillText(str, x, y + 1);
    const img = t.getImageData(0, 0, this.w, this.h).data;
    for (let i = 3; i < img.length; i += 4)
      if (img[i] > 110) this.px((i >> 2) % this.w, Math.floor((i >> 2) / this.w), col);
  }
}

function gfxFont(pt) {
  return typeof FONT_GFX !== 'undefined' ? FONT_GFX[pt] : undefined;
}

function glyphGfx(f, ch) {
  return f.glyphs[ch.charCodeAt(0) - f.first] || f.glyphs[0];
}

function glyph2(ch) {
  const c = ch.charCodeAt(0);
  return FONT2[(c >= 32 && c < 128 ? c : 63) - 32];
}
// GFX fonts are converted at 141 dpi, so 12 pt is about 24 px to the em.
function bigFont(pt) { return `bold ${Math.round(pt * 141 / 72)}px Arimo, "Liberation Sans", Arial, Helvetica, sans-serif`; }

// -- chrome, from ui/Widgets.cpp ---------------------------------------------

function statusBar(s, title, accent, badge, badgeCol, batt = 78, lib = false) {
  s.rect(0, 0, s.w, 14, T.surface);
  s.hline(0, 14, s.w, accent);
  s.text(4, 7, title, T.amber);
  let right = s.w - 3;
  const bx = right - 18, by = 3;
  s.frame(bx, by, 18, 8, T.dim);
  s.vline(bx + 18, by + 2, 4, T.dim);
  s.rect(bx + 2, by + 2, Math.floor(14 * batt / 100), 4, T.dim);
  right = bx - 5;
  // Each tag ends at `right` and moves it left, as drawChip does. LIB comes first.
  const chip = (text, col) => {
    const tw = text.length * 6;
    s.roundRect(right - tw - 5, 2, tw + 6, 10, 2, col);
    s.text(right - tw - 2, 7, text, readableOn(col));
    right -= tw + 9;
  };
  if (lib) chip('LIB', T.warn);
  if (badge) chip(badge, badgeCol);
}

function footer(s, a, b) {
  const y = s.h - 12;
  s.hline(0, y, s.w, T.line);
  if (a) s.text(4, y + 7, a, T.dim);
  if (b) s.text(s.w - 4, y + 7, b, T.dim, 0, 'mr');
}

/** The first row a list draws, as mathx/ListWindow.h picks it from the last one. */
function listWindowTop(sel, count, visible, top) {
  if (count <= 0 || visible <= 0) return 0;
  sel = Math.max(0, Math.min(sel, count - 1));
  if (sel < top) top = sel;
  if (sel >= top + visible) top = sel - visible + 1;
  return Math.max(0, Math.min(top, count - visible));
}

/** Draws a list as ui::ListMenu does. `st.top` keeps the window between draws. */
function listMenu(s, top, bot, items, sel, accent, st = {}) {
  const visible = Math.floor((bot - top) / 26);
  const first = st.top = listWindowTop(sel, items.length, visible, st.top ?? 0);
  for (let row = 0; row < visible && first + row < items.length; row++) {
    const it = items[first + row], y = top + row * 26, on = first + row === sel;
    if (on) {
      s.roundRect(2, y + 1, s.w - 4, 24, 3, T.surface);
      s.rect(2, y + 1, 3, 24, it.accent || accent);
    }
    s.text(10, y + (it.sub ? 9 : 13), it.title, on ? T.text : T.dim, 2);
    if (it.sub) s.text(10, y + 19, it.sub, on ? T.dim : T.faint);
  }
  if (items.length > visible) {
    const trackH = bot - top - 4, barH = Math.max(6, trackH * visible / items.length | 0);
    s.rect(s.w - 3, top + 2, 1, trackH, T.line);
    s.rect(s.w - 4, top + 2 + (trackH * first / items.length | 0), 3, barH, accent);
  }
}

// -- apps, in launcher order (AppInfo.order) ---------------------------------

const APPS = [
  { id: 'console', title: 'CONSOLE', sub: 'this device, on a phone', accent: T.amber },
  { id: 'games', title: 'GAMES', sub: 'tiny little games', accent: T.ok,
    children: [{ id: 'divers', title: 'DIVERS', sub: 'tilt to fly', accent: T.cyan },
      { id: 'mine', title: 'MINES', sub: 'minesweeper, aimed by wrist', accent: T.ok },
      { id: 'pix', title: 'PIX', sub: 'fill-a-pix, no guessing', accent: T.cyan }] },
  { id: 'level', title: 'LEVEL', sub: 'inclinometer + protractor', accent: T.cyan },
  { id: 'audio', title: 'AUDIO', sub: 'sound tools', accent: T.warn,
    children: [{ id: 'analyser', title: 'ANALYSER', sub: 'spectrum, waterfall, dBA', accent: T.cyan }] },
  { id: 'shake', title: 'SHAKE', sub: 'accelerometer tools', accent: T.amber,
    children: [{ id: 'shocklog', title: 'SHOCK LOG', sub: 'peak g logger / tilt alarm', accent: T.err },
      { id: 'vibe', title: 'VIBRATION', sub: 'find what a machine is shaking at', accent: T.cyan }] },
  { id: 'throw', title: 'THROW', sub: 'how high did that go', accent: T.amber },
  { id: 'notes', title: 'NOTES', sub: 'read what you wrote', accent: T.amber },
  { id: 'port', title: 'PORT', sub: 'expansion port tools', accent: T.cyan,
    children: [{ id: 'i2c', title: 'BUS', sub: 'what is on the bus', accent: T.cyan },
      { id: 'sensors', title: 'SENSORS', sub: 'read what is plugged in', accent: T.ok }] },
  { id: 'system', title: 'SYSTEM', sub: 'board vitals', accent: T.cyan },
  { id: 'help', title: 'HELP', sub: 'what each tool is for', accent: T.cyan },
];

// CONSOLE, from src/web/ConsoleApp.cpp onDraw. Paste the constant and the helper
// above SCREENS, and the entry inside it.

// The QR modules for the example network StickDriver with key EXAMPLE2, row by
// row, 1 for dark. qr_matrix.cpp builds them with mathx/WifiQr and M5GFX's
// encoder: WIFI:T:WPA;S:StickDriver;P:EXAMPLE2;; at ECC low, version 3.
const CONSOLE_QR = [
  '11111110110001100011101111111',
  '10000010000001101110101000001',
  '10111010100111111010101011101',
  '10111010110100001100101011101',
  '10111010111101110111001011101',
  '10000010010010101101101000001',
  '11111110101010101010101111111',
  '00000000010101110100100000000',
  '11110010100001100100010011101',
  '10100100110000000101101010110',
  '01111111100000101000101011110',
  '11101100100111100010000001000',
  '01001110110100010000100111100',
  '11100001101101001111010000000',
  '01100110110010101001001111111',
  '10111100011011011010101001000',
  '11000011110100010000110011101',
  '01110101110011000111110000001',
  '10111111111110010110100110000',
  '00101001111010000101100100111',
  '01100110101111000010111110111',
  '00000000110011111010100010100',
  '11111110011111001111101010010',
  '10000010011000000010100010011',
  '10111010000010100000111111000',
  '10111010110110101011010101101',
  '10111010100101000001000100101',
  '10000010111100110010111011010',
  '11111110101010100111110101110',
];

/**
 * Draws a QR as M5GFX qrcode() does with margin on: a white w x w box, and the
 * modules centred in it at w / size px, with at least four modules of margin.
 */
function qrBox(s, x, y, w, rows) {
  const n = rows.length;
  let t = Math.floor(w / n), off = (w - n * t) >> 1;
  if (off < t * 4) { t = Math.floor((w - t * 8) / n); off = (w - n * t) >> 1; }
  s.rect(x, y, w, w, '#FFFFFF');
  rows.forEach((row, iy) => {
    for (let ix = 0; ix < n; ix++) if (row[ix] === '1') s.rect(x + off + ix * t, y + off + iy * t, t, t, '#000000');
  });
}

// SYSTEM and HELP redraws for site/screen.js.
// Put `wrapped` beside the chrome helpers and the entries inside SCREENS.

/**
 * Draws Font0 text word-wrapped, like ui::drawWrapped, and returns the y below
 * the last line. Font0 advances six pixels a glyph, so width is length * 6.
 */
function wrapped(s, x, y, w, maxY, lineH, text, col) {
  const lines = [];
  let line = '';
  for (const word of text.split(' ').filter(Boolean)) {
    const cand = line ? line + ' ' + word : word;
    if (line && cand.length * 6 > w) { lines.push(line); line = word; } else line = cand;
  }
  if (line) lines.push(line);
  for (const l of lines) {
    if (y + lineH > maxY) return y + lineH;
    s.text(x, y, l, col, 0, 'tl');
    y += lineH;
  }
  return y;
}

// -- helpers: put these above `const SCREENS` in site/screen.js ---------------

/**
 * Fills a triangle as LovyanGFX fillTriangle does: both edges walk down with
 * Bresenham error terms, and each row is one line between them.
 */
function fillTriangle(s, x0, y0, x1, y1, x2, y2, col) {
  if (y0 > y1) [x0, y0, x1, y1] = [x1, y1, x0, y0];
  if (y1 > y2) [x1, y1, x2, y2] = [x2, y2, x1, y1];
  if (y0 > y1) [x0, y0, x1, y1] = [x1, y1, x0, y0];
  if (y0 === y2) return s.hline(Math.min(x0, x1, x2), y0, Math.max(x0, x1, x2) - Math.min(x0, x1, x2) + 1, col);
  if ((x1 - x0) * (y2 - y0) === (x2 - x0) * (y1 - y0)) return drawLine(s, x0, y0, x2, y2, col);
  // The start error of an edge, by the side of the triangle it is on.
  const start = (dx, dy, lead) => (Math.max(dx, dy) >> 1) + (lead ? Math.min(dx, dy) : dx);
  let dy1 = y1 - y0, dy2 = y2 - y0;
  const change = (x1 - x0) * dy2 > (x2 - x0) * dy1;
  let dx1 = Math.abs(x1 - x0), dx2 = Math.abs(x2 - x0);
  let step1 = x1 < x0 ? -1 : 1, step2 = x2 < x0 ? -1 : 1;
  let a = x0, b = x0;
  if (change) [dx1, dx2, dy1, dy2, step1, step2] = [dx2, dx1, dy2, dy1, step2, step1];
  let err1 = start(dx1, dy1, step1 < 0), err2 = start(dx2, dy2, step2 > 0);
  if (y0 !== y1) {
    do {
      err1 -= dx1;
      while (err1 < 0) { err1 += dy1; a += step1; }
      err2 -= dx2;
      while (err2 < 0) { err2 += dy2; b += step2; }
      s.hline(a, y0, b - a + 1, col);
    } while (++y0 < y1);
  }
  if (change) {
    b = x1; step2 = x2 < x1 ? -1 : 1; dx2 = Math.abs(x2 - x1); dy2 = y2 - y1;
    err2 = start(dx2, dy2, step2 > 0);
  } else {
    a = x1; step1 = x2 < x1 ? -1 : 1; dx1 = Math.abs(x2 - x1); dy1 = y2 - y1;
    err1 = start(dx1, dy1, step1 < 0);
  }
  do {
    err1 -= dx1;
    while (err1 < 0) { err1 += dy1; a += step1; if (a === x2) break; }
    err2 -= dx2;
    while (err2 < 0) { err2 += dy2; b += step2; if (b === x2) break; }
    s.hline(a, y0, b - a + 1, col);
  } while (++y0 <= y2);
}

/** Draws a line with the Bresenham steps LovyanGFX drawLine takes. */
function drawLine(s, x0, y0, x1, y1, col) {
  const steep = Math.abs(y1 - y0) > Math.abs(x1 - x0);
  if (steep) [x0, y0, x1, y1] = [y0, x0, y1, x1];
  if (x0 > x1) [x0, y0, x1, y1] = [x1, y1, x0, y0];
  const dx = x1 - x0, dy = Math.abs(y1 - y0), step = y0 < y1 ? 1 : -1;
  let err = dx >> 1;
  for (; x0 <= x1; x0++) {
    if (steep) s.px(y0, x0, col); else s.px(x0, y0, col);
    err -= dy;
    if (err < 0) { err += dx; y0 += step; }
  }
}

// DIVERS sprites and colours, from apps/games/DiversApp.cpp.
const DV = {
  drone: [0x24, 0x3c, 0x66, 0xff, 0xbd, 0xa5, 0x24],
  escort: [0x18, 0x3c, 0x7e, 0xdb, 0xff, 0x66, 0xc3],
  flag: [0x18, 0x3c, 0x7e, 0xff, 0xdb, 0xbd, 0x24],
  ship: [0x18, 0x18, 0x3c, 0x3c, 0x7e, 0xff, 0xe7, 0x81],
  pip: [0x20, 0x70, 0xf8],
  capsule: [0x7c, 0x82, 0xba, 0xba, 0xba, 0x82, 0x7c],
  purple: '#B08BFF',
  // Two of the six shapes in mathx/Divers.h.
  WEDGE: ['....FF....', '..RRRRRR..', '.PPPPPPPP.', 'BBBBBBBBBB', 'BBBBBBBBBB', '..........'],
  TWIN: ['FF......FF', 'RRR....RRR', 'PPPP..PPPP', 'BBBB..BBBB', 'BBBB..BBBB', '..........'],
};

/** Draws one alien centred on (x, y), as drawAliens does. */
function diversAlien(s, kind, x, y) {
  const sprite = { F: DV.flag, R: DV.escort, P: DV.escort, B: DV.drone }[kind];
  const col = { F: T.amber, R: T.err, P: DV.purple, B: T.blue }[kind];
  s.bitmap(Math.trunc(x - 4), Math.trunc(y - 3.5), sprite, 8, col);
}

/** Draws the formation at a sway offset, leaving out the slots in `gone` ("row,col"). */
function diversFormation(s, shape, sway, gone) {
  shape.forEach((row, r) => [...row].forEach((k, c) => {
    if (k !== '.' && !gone.includes(`${r},${c}`))
      diversAlien(s, k, 7.5 + c * 12 + 6 + sway, 30 + r * 13);
  }));
}

/** Draws the 24 stars `t` seconds after start, from onStart and stepStars. */
function diversStars(s, t) {
  for (let i = 0; i < 24; i++) {
    const v = 10 + (i % 3) * 14;
    let y = (i * 91 + 7) % 240 + v * t;
    while (y >= 240) y -= 230;
    s.px((i * 47 + 13) % 135, Math.trunc(y), v > 30 ? T.text : v > 18 ? T.dim : T.faint);
  }
}

/** Draws the 10 px HUD: score, wave and one pip per life. */
function diversHud(s, score, wave, lives) {
  s.rect(0, 0, s.w, 10, T.bg);
  s.hline(0, 10, s.w, T.line);
  s.text(2, 5, String(score), T.text, 0, 'ml');
  s.text(s.w >> 1, 5, `W${wave}`, T.cyan, 0, 'mc');
  for (let i = 0; i < lives; i++) s.bitmap(s.w - 6 - i * 7, 2, DV.pip, 5, T.cyan);
}

// NOTES and ANALYSER redraws for public/site/screen.js.
//
// Part 1 holds data and helpers. Paste them above `const SCREENS`.
// Part 2 holds SCREENS entries. `notes` and `analyser` replace the existing
// entries; the rest are new.

// -- part 1: data and helpers ------------------------------------------------


/** Draws `str` in FontTr at text size `k`. Datums as Scr.text: 'tl', 'ml', 'mc', 'mr'. */
function trText(s, x, y, str, col, k = 1, datum = 'tl') {
  const chars = [...String(str)];
  const w = chars.length * 8 * k;
  if (datum[1] === 'c') x -= w >> 1;
  if (datum[1] === 'r') x -= w;
  if (datum[0] === 'm') y -= 8 * k;
  for (const ch of chars) {
    const hex = FONT_TR[ch.codePointAt(0)] || FONT_TR[63];
    for (let r = 0; r < 16; r++) {
      const bits = parseInt(hex.substr(r * 2, 2), 16);
      for (let i = 0; i < 8; i++) if (bits & (0x80 >> i)) s.rect(x + i * k, y + r * k, k, k, col);
    }
    x += 8 * k;
  }
}

/**
 * Port of ui::drawWrapped for FontTr at size `k`. Returns the y below the last
 * line and the index where drawing stopped. A null `col` measures only.
 */
function trWrap(s, x, y, w, maxY, lineH, text, col, k = 1) {
  const width = (t) => [...t].length * 8 * k;
  const put = (t) => { if (col) trText(s, x, y, t, col, k); };
  let line = '', p = 0, lineStart = 0;
  for (;;) {
    while (text[p] === ' ') p++;
    if (text[p] === '\n') {
      if (y + lineH > maxY) return { end: y + lineH, stop: lineStart };
      put(line); y += lineH; line = ''; p++; lineStart = p;
      continue;
    }
    if (p >= text.length) break;
    const from = p;
    while (p < text.length && text[p] !== ' ' && text[p] !== '\n') p++;
    const word = text.slice(from, p);
    if (!line) {
      lineStart = from;
      if (width(word) > w) {
        let fit = word.length - 1;
        while (fit > 1 && width(word.slice(0, fit)) > w) fit--;
        if (y + lineH > maxY) return { end: y + lineH, stop: lineStart };
        put(word.slice(0, fit)); y += lineH; p = from + fit; lineStart = p;
        continue;
      }
    }
    const cand = line ? line + ' ' + word : word;
    if (line && width(cand) > w) {
      if (y + lineH > maxY) return { end: y + lineH, stop: lineStart };
      put(line); y += lineH; line = word; lineStart = from;
    } else line = cand;
  }
  if (line) {
    if (y + lineH > maxY) return { end: y + lineH, stop: lineStart };
    put(line); y += lineH;
  }
  return { end: y, stop: p };
}

/** listMenu with the title in FontTr, as NotesApp passes &ui::FontTr. */
function trListMenu(s, top, bot, items, sel, accent, st = {}) {
  const visible = Math.floor((bot - top) / 26);
  const first = st.top = listWindowTop(sel, items.length, visible, st.top ?? 0);
  for (let row = 0; row < visible && first + row < items.length; row++) {
    const it = items[first + row], y = top + row * 26, on = first + row === sel;
    if (on) {
      s.roundRect(2, y + 1, s.w - 4, 24, 3, T.surface);
      s.rect(2, y + 1, 3, 24, accent);
    }
    trText(s, 10, y + (it.sub ? 9 : 13), it.title, on ? T.text : T.dim, 1, 'ml');
    if (it.sub) s.text(10, y + 19, it.sub, on ? T.dim : T.faint);
  }
  if (items.length > visible) {
    const trackH = bot - top - 4, barH = Math.max(6, trackH * visible / items.length | 0);
    s.rect(s.w - 3, top + 2, 1, trackH, T.line);
    s.rect(s.w - 4, top + 2 + (trackH * first / items.length | 0), 3, barH, accent);
  }
}

// Example notes, newest first. The list row shows the first line and the size
// in bytes, as NoteStore::describe writes them.
const NOTES = [
  'Gate code\n4417#',
  'Shelf: 1840 x 320\nBoards 18 mm birch ply.\nSides 2 x 1840, top and base 2 x 284.\n' +
    'Shelves 4 x 284 x 300, pins at 32 mm pitch.\nBack 6 mm ply in an 8 mm rebate.\n' +
    'Fix to the studs at 400 mm centres, 4 plugs a side.\nEdge band the fronts only.',
  'Kapı şifresi\n2580*',
  'Ask about the I2C pull-ups\n4k7 on the board already. A second set on the sensor breakout makes 2k35.',
];
const noteBytes = (t) => encodeURIComponent(t).replace(/%../g, 'x').length;
const noteRow = (t) => ({ title: t.split('\n')[0], sub: `${noteBytes(t)} bytes` });

/** Start index of each page of `text` in the read view, as measurePages walks it. */
function notePages(s, text) {
  const starts = [];
  let p = 0;
  while (p < text.length && starts.length < 99) {
    starts.push(p);
    const { stop } = trWrap(s, 6, 18, s.w - 12, s.h - 14, 16, text.slice(p), null);
    if (stop === 0) break;
    p += stop;
  }
  return starts.length ? starts : [0];
}

// ANALYSER's log axis: the FFT bin each column reads, 1024 points at 16 kHz.
const FFT_BIN_HZ = 16000 / 1024;
function axisBin(x) {
  const f = Math.pow(10, Math.log10(40) + Math.log10(200) * x / 239);
  return Math.min(511, Math.max(3, Math.floor(f / FFT_BIN_HZ + 0.5)));
}

/** AnalyserApp::heat, black to blue, cyan, green, yellow and red, as hex. */
function heat(v) {
  const hex = (r, g, b) => '#' + ((r << 16) | (g << 8) | b).toString(16).padStart(6, '0');
  if (v < 51) return hex(0, 0, v * 5);
  if (v < 102) return hex(0, (v - 51) * 5, 255);
  if (v < 153) return hex(0, 255, 255 - (v - 102) * 5);
  if (v < 204) return hex((v - 153) * 5, 255, 0);
  return hex(255, 255 - (v - 204) * 5, 0);
}

/** AnalyserApp::drawFreqAxis on the line at `y`. */
function freqAxis(s, y) {
  for (const [hz, label] of [[50, '50'], [100, '100'], [300, '300'], [1000, '1k'], [3000, '3k'], [8000, '8k']]) {
    const x = Math.log10(hz / 40) / Math.log10(200) * (s.w - 1) | 0;
    s.vline(x, y - 2, 2, T.line);
    s.text(x > s.w - 12 ? s.w - 12 : x < 10 ? 10 : x, y + 4, label, T.faint, 0, 'mc');
  }
}

/**
 * Invented waterfall data in dBFS for bin `b`, `row` frames ago: a steady
 * 120 Hz hum, a tone drifting from 1200 Hz down to 900 Hz, and a 3.15 kHz
 * whine that comes and goes. The noise is a fixed hash, so every run matches.
 */
function fallDb(row, b) {
  const f = b * FFT_BIN_HZ;
  const n = Math.sin(row * 12.9898 + b * 78.233) * 43758.5453;
  let db = -78 - 10 * Math.log10(f / 80) + 8 * (n - Math.floor(n)) - 4;
  const tone = (hz, gain) => gain * Math.exp(-Math.pow(Math.log(f / hz) * 14, 2));
  db += tone(120, 38);
  db += tone(1200 - 4 * row, 40);
  if (Math.floor(row / 9) % 3 === 0) db += tone(3150, 42);
  return db;
}

const SCREENS = {
  launcher: { w: 135, h: 240, draw(s, st) {
    s.clear();
    statusBar(s, 'STICKDRIVER', T.amber);
    listMenu(s, 17, 226, APPS, st.sel ?? 2, T.amber, st);
    footer(s, 'A open', 'B next');
  } },

  folder: { w: 240, h: 135, draw(s, st) {
    const f = st.folder;
    s.clear();
    statusBar(s, f.title, f.accent);
    listMenu(s, 17, 121, f.children, st.sel ?? 0, f.accent, st);
    footer(s, 'A open', 'B next');
  } },

  level: { w: 240, h: 135, draw(s) {
    const top = 16, r = 44, cx = 4 + r, cy = top + 46;
    s.clear();
    statusBar(s, 'LEVEL', T.cyan);
    // The vial at +/-5 deg, reading +1.42 / -0.58.
    s.fillCircle(cx, cy, r, T.surface);
    s.circle(cx, cy, r, T.line);
    s.circle(cx, cy, r >> 1, T.line);
    s.circle(cx, cy, r >> 2, T.line);
    s.hline(cx - r, cy, r * 2, T.line);
    s.vline(cx, cy - r, r * 2, T.line);
    s.circle(cx, cy, 3, T.faint);
    const px = cx + Math.round(1.42 / 5 * (r - 8)), py = cy + Math.round(0.58 / 5 * (r - 8));
    s.fillCircle(px, py, 7, T.cyan);
    s.circle(px, py, 7, T.bg);
    s.text(cx, cy + r + 8, '+/-5 deg', T.faint, 0, 'mc');
    const nx = 106;
    s.text(nx, top + 8, 'L-R', T.cyan);
    s.text(nx + 22, top + 12, '+1.42', T.text, 12);
    s.circle(s.w - 8, top + 5, 2, T.text);
    s.text(nx, top + 36, 'U-D', T.cyan);
    s.text(nx + 22, top + 40, '-0.58', T.text, 12);
    s.circle(s.w - 8, top + 33, 2, T.text);
    s.hline(nx, top + 56, s.w - nx - 4, T.line);
    s.text(nx, top + 66, 'tilt 1.53 deg', T.dim);
    s.text(nx, top + 78, '     26.8 mm/m', T.dim);
    s.fillCircle(nx + 3, top + 92, 3, T.ok);
    s.text(nx + 11, top + 92, 'STABLE', T.ok);
    s.text(s.w - 4, top + 92, 'FLAT', T.faint, 0, 'mr');
    footer(s, 'A zero', 'B mode  A+B menu');
  } },



  divers: { w: 135, h: 240, draw(s) {
    const top = 15;
    const drone = [0x24, 0x3c, 0x66, 0xff, 0xbd, 0xa5, 0x24];
    const flag = [0x18, 0x3c, 0x7e, 0xff, 0xdb, 0xbd, 0x24];
    s.clear();
    statusBar(s, 'DIVERS', T.cyan);
    for (let i = 0; i < 5; i++) s.bitmap(20 + i * 20, top + 14, i === 2 ? flag : drone, 8, i === 2 ? T.amber : T.blue);
    s.text(s.w >> 1, top + 44, 'TILT TO FLY', T.text, 2, 'mc');
    s.text(s.w >> 1, top + 62, 'the gun fires itself', T.dim, 0, 'mc');
    s.hline(12, top + 76, s.w - 24, T.line);
    s.text(s.w >> 1, top + 92, '4870', T.cyan, 2, 'mc');
    s.text(s.w >> 1, top + 108, 'best, wave 4', T.faint, 0, 'mc');
    s.text(s.w >> 1, top + 134, 'A re-centres', T.dim, 0, 'mc');
    s.text(s.w >> 1, top + 146, 'hold A pauses', T.dim, 0, 'mc');
    footer(s, 'play', null);
  } },

  // The boot screen draws the text-block mark as Font0 pixels at 3x, without chrome.
  splash: { w: 135, h: 240, draw(s) {
    s.clear();
    s.textScaled(67, 92, 'STICK', T.amber, 3);
    s.textScaled(67, 124, 'DRIVER', T.amber, 3);
  } },



  // The chrome is off on this screen. Pass phones and served for the joined state.
  console: { w: 240, h: 135, draw(s, st) {
    const box = 111, col = 6 + box + 9;
    const n = st.phones ?? 0, served = st.served ?? 0;
    s.clear();
    qrBox(s, 6, 12, box, CONSOLE_QR);
    s.text(col, 24, 'SCAN TO JOIN', T.dim);
    s.text(col, 44, 'StickDriver', T.amber, 2);
    s.text(col, 62, 'KEY', T.dim);
    s.text(col, 78, 'EXAMPLE2', T.text, 2);
    s.text(col, 100, n ? `${n} phone${n === 1 ? '' : 's'} on` : 'no phone yet', n ? T.ok : T.faint);
    s.text(col, 112, `${served} page${served === 1 ? '' : 's'} served`, T.faint);
    s.text(6, 130, 'hold A new key   hold B back', T.faint);
  } },



  // SYSTEM's VITALS page: ten rows above the footer, die temperature in the badge.
  system: { w: 240, h: 135, draw(s) {
    const rows = [
      ['SoC', 'ESP32-S3 @ 240 MHz'],
      ['Flash', '8 MB   nvs 12% of 2520'],
      ['PSRAM', '8059 / 8192 KB free'],
      ['Heap', '214 KB free'],
      ['Batt', '78 %  3.98 V'],
      ['IMU', 'BMI270 @ 10 Hz'],
      ['5V in', '0.00 V   boost off'],
      ['Board', 'M5StickS3   fw 0.2.1'],
      ['Audio', 'codec ok   amp off   60%'],
      ['Up', '312 s'],
    ];
    s.clear();
    statusBar(s, 'SYSTEM', T.cyan, 'die 65C', T.cyan);
    rows.forEach(([label, val], i) => {
      const y = 18 + i * 11;
      s.text(6, y, label, T.dim);
      s.text(52, y, val, T.text);
    });
    footer(s, 'A beep', 'B thermal');
  } },

  // THERMAL after a cold start that ran long enough to measure the self-heat.
  'system-thermal': { w: 240, h: 135, draw(s) {
    s.clear();
    statusBar(s, 'SYSTEM', T.cyan);
    const dies = [['SoC', '69.8 C', T.text], ['IMU', '59.6 C', T.text],
      ['PMIC', '1412 mV raw - not a temperature', T.faint]];
    let y = 22;
    for (const [name, val, col] of dies) {
      s.text(6, y, name, T.cyan);
      s.text(34, y, val, col);
      y += 11;
    }
    s.hline(4, y - 2, s.w - 8, T.line);
    s.text(6, y + 14, 'SELF-HEAT', T.dim);
    s.text(64, y + 14, '40.2 C', T.ok, 12);
    s.text(s.w - 6, y + 8, 'die 64.7', T.dim, 0, 'mr');
    s.text(s.w - 6, y + 20, 'climbed 40.6', T.dim, 0, 'mr');
    s.text(6, y + 32, 'measured on a cold start', T.faint);
    s.text(6, y + 44, 'cold start, dies read 24.1 C', T.faint);
    s.text(6, y + 56, 'a die is not the air', T.faint);
    s.text(s.w - 6, y + 56, 'off at 90 C', T.dim, 0, 'mr');
    footer(s, 'hold A forget', 'B screen');
  } },

  // SCREEN with the factory defaults, brightness selected.
  'system-screen': { w: 240, h: 135, draw(s, st) {
    const rows = [['brightness', '40%'], ['dim after', '30s'], ['sleep after', '2m'], ['dim by', '80%']];
    const sel = st.sel ?? 0;
    s.clear();
    statusBar(s, 'SYSTEM', T.cyan);
    rows.forEach(([name, val], i) => {
      const y = 24 + i * 19, on = i === sel;
      if (on) s.roundRect(2, y - 9, s.w - 4, 18, 3, T.surface);
      s.text(10, y, name, on ? T.text : T.dim, 2);
      s.text(s.w - 8, y, val, on ? T.cyan : T.faint, 2, 'mr');
    });
    wrapped(s, 8, 24 + 4 * 19 + 4, s.w - 16, s.h - 14, 10, '40%, then 8%, then dark', T.faint);
    footer(s, 'A next - hold change', 'B settings');
  } },

  // HELP on LEVEL's page, from LevelApp's AppInfo. 4/21 is the public build.
  help: { w: 240, h: 135, draw(s) {
    const top = 14, maxY = s.h - 12;
    s.clear();
    statusBar(s, 'HELP', T.cyan, '4/21', T.cyan);
    s.text(6, top + 1, 'LEVEL', T.cyan, 2, 'tl');
    s.text(s.w - 6, top + 5, 'MEASURE', T.faint, 0, 'tr');
    s.hline(4, top + 19, s.w - 8, T.line);
    let y = wrapped(s, 6, top + 23, s.w - 12, maxY, 9,
      'Two-axis tilt, a protractor for the angle between two faces, and a gyro gauge for turns gravity cannot see.', T.text);
    y += 3;
    s.text(6, y, 'USE', T.cyan, 0, 'tl');
    y = wrapped(s, 40, y, s.w - 46, maxY, 9, 'A zeros to the surface. B cycles the three screens.', T.text);
    y += 2;
    s.text(6, y, 'CARE', T.warn, 0, 'tl');
    wrapped(s, 40, y, s.w - 46, maxY, 9,
      'Run the reversal zero once from the menu. Two decimals are claimed only when STABLE lights.', T.text);
    footer(s, 'A back', 'B next   hold B  leave');
  } },



  // Wave 1 in play. A blue diver fires at the ship, the ship's one bullet climbs,
  // a purple has just been hit and a width capsule falls.
  'divers-play': { w: 135, h: 240, draw(s) {
    s.clear();
    diversStars(s, 7.3);
    diversFormation(s, DV.WEDGE, 2,
      ['1,2', '2,6', '3,0', '3,1', '3,2', '3,9', '4,0', '4,4', '4,8', '4,9']);
    diversAlien(s, 'B', 41.3, 151.8);                    // the diver, out of slot 3,2
    s.bitmap(96, 186, DV.capsule, 7, T.cyan);            // drawCapsules, width
    s.rect(82, 131 - 3, 1, 6, T.text);                   // drawShots, the player's bullet
    s.rect(41, 166 - 2, 2, 5, T.warn);                   // the diver's shot
    s.bitmap(82 - 4, 228 - 4, DV.ship, 8, T.cyan);       // drawShip
    s.circle(87, 56, 3, T.amber);                        // drawBlasts at age 0.1 s
    s.circle(87, 56, 1, T.text);
    diversHud(s, 330, 1, 2);
  } },

  // GAME OVER on wave 3. The ship and the divers are gone; the formation stays.
  'divers-over': { w: 135, h: 240, draw(s) {
    const mid = 120, cx = s.w >> 1;
    s.clear();
    diversStars(s, 11.6);
    diversFormation(s, DV.TWIN, -3,
      ['0,8', '1,2', '2,3', '2,6', '3,0', '3,1', '3,8', '3,9',
       '4,0', '4,1', '4,2', '4,3', '4,6', '4,7', '4,8', '4,9']);
    diversHud(s, 3440, 3, 0);
    s.rect(0, mid - 20 - 9, s.w, 18, T.bg);              // banner()
    s.text(cx, mid - 20, 'GAME OVER', T.err, 2, 'mc');
    s.text(cx, mid + 4, '3440', T.text, 2, 'mc');
    s.text(cx, mid + 22, 'wave 3   best 4870', T.faint, 0, 'mc');
    s.text(cx, mid + 44, 'A plays again', T.dim, 0, 'mc');
    s.text(cx, mid + 56, 'hold B to leave', T.faint, 0, 'mc');
  } },

  // PROTRACTOR with a reference set, settled on a 92.36 deg corner.
  'level-protractor': { w: 240, h: 135, draw(s) {
    const top = 16, ang = 92.36;
    s.clear();
    statusBar(s, 'LEVEL', T.cyan);
    // drawAngleArc(c, 2, top, 96, 100, ang)
    const vx = 8, vy = top + 100 - 8, len = 84, t = ang * Math.PI / 180;
    drawLine(s, vx, vy, vx + len, vy, T.faint);
    const ex = vx + Math.trunc(Math.cos(t) * len), ey = vy - Math.trunc(Math.sin(t) * len);
    drawLine(s, vx, vy, ex, ey, T.cyan);
    drawLine(s, vx, vy - 1, ex, ey - 1, T.cyan);
    const ar = Math.trunc(len / 3);
    for (let a = 0; a < t; a += 0.02)
      s.px(vx + Math.trunc(Math.cos(a) * ar), vy - Math.trunc(Math.sin(a) * ar), T.cyan);
    s.fillCircle(vx, vy, 3, T.amber);
    // The numbers
    const nx = 104, num = ang.toFixed(2), tw = s.width(num, 18);
    s.text(nx, top + 4, 'INCLUDED', T.cyan, 0, 'tl');
    s.text(nx, top + 34, num, T.text, 18, 'ml');
    s.circle(nx + tw + 6, top + 24, 3, T.text);
    s.hline(nx, top + 52, s.w - nx - 4, T.line);
    s.text(nx, top + 62, `miter  ${((180 - ang) / 2).toFixed(2)}`, T.amber);
    s.text(nx, top + 74, `compl  ${(90 - ang).toFixed(2)}`, T.dim);
    s.text(nx, top + 86, `suppl  ${(180 - ang).toFixed(2)}`, T.dim);
    footer(s, 'A hold', 'B mode  A+B menu');
  } },

  // ROTATION after a quarter turn about the long axis, at rest.
  'level-rotation': { w: 240, h: 135, draw(s) {
    s.clear();
    statusBar(s, 'LEVEL', T.cyan, 'auto', T.amber);
    s.text(6, 22, 'about long axis', T.dim);
    s.text(s.w - 6, 22, '+/- 0.1', T.faint, 0, 'mr');
    s.circle(s.w - 4, 19, 2, T.faint);
    s.hline(4, 30, s.w - 8, T.line);
    const num = '90.4', tw = s.width(num, 24), nx = ((s.w - tw) >> 1) - 6;
    s.text(nx, 62, num, T.text, 24, 'ml');
    s.circle(nx + tw + 8, 48, 3, T.text);
    s.text(6, 94, '0 deg/s', T.dim);
    s.text(s.w - 6, 94, '0.25 turns', T.dim, 0, 'mr');
    s.text(s.w >> 1, 110, 'gravity agrees: 90.2', T.ok, 0, 'mc');
    footer(s, 'A zero   hold A recal', 'B mode  A+B menu');
  } },


  // Replaces the existing `analyser`. The level label is the unit, columns
  // read whole FFT bins, and the peak hold stays until A resets it.
  analyser: { w: 240, h: 135, draw(s, st) {
    const top = 28, bot = 135 - 12 - 10, h = bot - top;
    s.clear();
    statusBar(s, 'ANALYSER', T.cyan, 'dBA', T.cyan);
    s.text(4, 20, 'peak 440 Hz', T.amber);
    s.text(s.w - 4, 20, '62 dB SPL(A)~', T.dim, 0, 'mr');
    const hold = st.hold || (st.hold = new Array(512).fill(-200));
    const t = st.t || 0;
    for (let x = 0; x < s.w; x++) {
      const b = axisBin(x), f = b * FFT_BIN_HZ;
      let db = -34 - 16 * Math.log10(f / 80) + 5 * Math.sin(b * 0.7 + t * 1.3) * Math.sin(b * 0.13 + t);
      for (const [hz, gain] of [[440, 30], [880, 18], [1320, 10]])
        db += gain * Math.exp(-Math.pow(Math.log(f / hz) * 14, 2));
      const v = Math.max(0, Math.min(h, (db + 90) / 90 * h | 0));
      s.vline(x, bot - v, v, T.cyan);
      hold[b] = Math.max(hold[b], db);
      const p = Math.max(0, Math.min(h, (hold[b] + 90) / 90 * h | 0));
      if (p > 0) s.px(x, bot - p, T.amber);
    }
    s.hline(0, bot, s.w, T.line);
    freqAxis(s, bot);
    footer(s, 'A reset  hold A/Z', 'B view  A+B cal');
  } },

  // Rows run newest at the top. 76 rows fill y 16 to 91.
  'analyser-waterfall': { w: 240, h: 135, draw(s) {
    const top = 16;
    s.clear();
    statusBar(s, 'ANALYSER', T.cyan, 'dBA', T.cyan);
    for (let r = 0; r < 76; r++) {
      const y = top + r;
      if (y >= s.h - 12 - 10) break;
      for (let x = 0; x < s.w; x++) {
        const v = Math.max(0, Math.min(255, (fallDb(r, axisBin(x)) + 90) * (255 / 90) | 0));
        s.px(x, y, heat(v));
      }
    }
    const axisY = s.h - 12 - 8;
    s.hline(0, axisY, s.w, T.line);
    freqAxis(s, axisY);
    s.text(4, top + 5, '120 Hz', T.text);
    footer(s, 'A reset  hold A/Z', 'B view  A+B cal');
  } },

  // Uncalibrated, so the level carries "approx". `clip: true` draws a clipped frame.
  'analyser-level': { w: 240, h: 135, draw(s, st) {
    const top = 18;
    const m = st.clip
      ? { db: '91', holds: 'peak 92   min 48   flat 91', fs: '-4.2 dBFS   A-weight -0.6 dB', raw: 32767 }
      : { db: '62', holds: 'peak 71   min 48   flat 65', fs: '-33.4 dBFS   A-weight -3.2 dB', raw: 1874 };
    s.clear();
    statusBar(s, 'ANALYSER', T.cyan, 'dBA', T.cyan);
    s.text(s.w >> 1, top + 24, m.db, st.clip ? T.err : T.text, 24, 'mc');
    s.text(s.w >> 1, top + 48, 'dB SPL(A)', T.cyan, 0, 'mc');
    s.text(s.w - 4, top + 48, 'approx', T.warn, 0, 'mr');
    s.text(6, top + 62, m.holds, T.dim);
    s.hline(4, top + 72, s.w - 8, T.line);
    s.text(6, top + 82, m.fs, T.faint);
    s.text(6, top + 94, `raw peak ${String(m.raw).padStart(5)} / 32767`, m.raw ? T.ok : T.err);
    if (st.clip) s.text(s.w - 4, top + 94, 'CLIPPING', T.err, 0, 'mr');
    footer(s, 'A reset  hold A/Z', 'B view  A+B cal');
  } },

  // The dial moved from the estimate (62) to a phone reading of 58.
  'analyser-cal': { w: 240, h: 135, draw(s) {
    const top = 18, cx = s.w >> 1;
    s.clear();
    statusBar(s, 'ANALYSER', T.cyan, 'dBA', T.cyan);
    s.text(cx, top + 6, 'WHAT DOES THE PHONE SAY?', T.amber, 0, 'mc');
    s.text(cx, top + 32, '58', T.text, 18, 'mc');
    s.text(cx, top + 52, 'dB SPL(A)', T.cyan, 0, 'mc');
    s.hline(8, top + 60, s.w - 16, T.line);
    s.text(cx, top + 70, 'measuring -33.4 dBFS', T.dim, 0, 'mc');
    s.text(cx, top + 82, 'offset would be +91 dB', T.faint, 0, 'mc');
    s.text(cx, top + 94, 'A+B to apply', T.ok, 0, 'mc');
    footer(s, 'A +1', 'B -1   A+B apply');
  } },

  // Replaces the existing `notes`. NotesApp passes the list kBarH and
  // h - kFootH, and draws titles in FontTr.
  notes: { w: 240, h: 135, draw(s, st) {
    s.clear();
    statusBar(s, 'NOTES', T.amber);
    trListMenu(s, 14, 135 - 12, NOTES.map(noteRow), st.sel ?? 0, T.amber, st);
    footer(s, 'A read', 'B next   hold B back');
  } },

  // `note` picks from NOTES, `page` from its pages.
  'notes-read': { w: 240, h: 135, draw(s, st) {
    const text = NOTES[st.note ?? 1];
    const pages = notePages(s, text);
    const page = Math.min(st.page ?? 0, pages.length - 1);
    s.clear();
    statusBar(s, 'NOTES', T.amber, `${page + 1}/${pages.length}`, T.cyan);
    trWrap(s, 6, 18, s.w - 12, s.h - 14, 16, text.slice(pages[page]), T.text);
    footer(s, 'A big   hold A list', pages.length > 1 ? 'B scroll' : null);
  } },

  // No chrome. The largest of sizes 3, 2 and 1 that fits; the hint shows for 2.5 s.
  'notes-big': { w: 240, h: 135, draw(s, st) {
    const text = NOTES[st.note ?? 0];
    const bottom = s.h - 8;
    for (const k of [3, 2, 1]) {
      s.clear();
      if (trWrap(s, 8, 10, s.w - 16, bottom, 16 * k, text, T.text, k).end <= bottom) break;
    }
    if (st.hint !== false) s.text(s.w >> 1, s.h - 6, 'any button returns', T.faint, 0, 'mc');
  } },

  // MINES' setup screen from MineApp::drawSetup, MEDIUM selected, two best times.
  mine: { w: 240, h: 135, draw(s, st) {
    const top = 15, sel = st.level ?? 1;
    const levels = [['EASY', 16, '12% - room to breathe', '1:47'],
      ['MEDIUM', 20, '15% - the classic', '3:12'], ['HARD', 27, '21% - expert density', null]];
    s.clear();
    statusBar(s, 'MINES', T.ok);
    s.text(120, top + 6, 'HOLD A TO AIM, TAP A TO REVEAL', T.dim, 0, 'mc');
    levels.forEach(([name, mines, , best], i) => {
      const y = top + 24 + i * 24, on = i === sel;
      if (on) {
        s.rect(10, y - 10, 220, 21, T.surface);
        s.frame(10, y - 10, 220, 21, T.ok);
      }
      s.text(20, y, name, on ? T.text : T.dim, 2);
      s.text(100, y, `${mines} mines`, on ? T.dim : T.faint);
      if (best) s.text(226, y, `best ${best}`, T.ok, 0, 'mr');
    });
    s.text(120, top + 96, levels[sel][2], T.faint, 0, 'mc');
    footer(s, 'play', 'level');
  } },

  // PIX's first screen from PixApp::drawSetup: three puzzles solved, the fourth not started.
  pix: { w: 240, h: 135, draw(s) {
    const top = 15;
    s.clear();
    statusBar(s, 'PIX', T.cyan);
    s.text(120, top + 8, '3 OF 40 SOLVED', T.dim, 0, 'mc');
    s.text(120, top + 36, 'PUZZLE 4', T.text, 2, 'mc');
    s.text(120, top + 58, 'not started', T.dim, 0, 'mc');
    s.text(120, top + 80, 'a clue counts the shaded in its 3x3,', T.faint, 0, 'mc');
    s.text(120, top + 92, 'itself included. no guessing, ever', T.faint, 0, 'mc');
    footer(s, 'play', 'next');
  } },

  // VIBRATION against a motor turning near 49 Hz: 400 Hz sampling, 128 points,
  // peak hold off. The amplitudes are invented.
  vibe: { w: 240, h: 135, draw(s) {
    const bins = 64, x0 = 4, y0 = 52, w = s.w - 8, h = 48, full = 82;
    // Milli-g per bin: the shaft line, two harmonics and a floor from a fixed hash.
    const lines = { 15: 61, 16: 82, 17: 20, 31: 24, 32: 11, 47: 9 };
    const amp = (b) => {
      const n = Math.sin(b * 12.9898) * 43758.5453;
      return lines[b] ?? 1 + 2.5 * (n - Math.floor(n));
    };
    s.clear();
    statusBar(s, 'VIBRATION', T.cyan);
    s.text(6, 20, 'Z AXIS', T.cyan);
    s.text(234, 20, '0-200 Hz   3.1 Hz bins', T.faint, 0, 'mr');
    s.text(6, 40, '49.0 Hz', T.amber, 12);
    s.text(108, 36, `${full} mg`, T.text);
    s.text(108, 48, '2938 rpm', T.cyan);
    // drawSpectrum(c, 4, 52, c.w() - 8, 48)
    s.hline(x0, y0 + h, w, T.line);
    for (let px = 0; px < w; px++) {
      const b0 = px * bins / w | 0, b1 = Math.max(b0 + 1, (px + 1) * bins / w | 0);
      let live = 0;
      for (let b = Math.max(b0, 2); b < b1 && b < bins; b++) live = Math.max(live, amp(b));
      const bar = live / full * h | 0;
      if (bar > 0) s.vline(x0 + px, y0 + h - bar, bar, T.cyan);
    }
    s.text(x0 + w - 2, y0 + 6, `${full} mg`, T.faint, 0, 'mr');
    for (let f = 0; f <= 200; f += 50) {
      const x = 5 + (f / 200 * (s.w - 10) | 0);
      s.vline(x, 100, 3, T.line);
      s.text(Math.min(x, s.w - 14), 108, String(f), T.faint, 0, 'mc');
    }
    s.text(6, 118, 'rms  X 12  Y 19  Z 61 mg', T.dim);
    footer(s, 'A axis', 'B peak hold');
  } },

  // SHOCK LOG armed in Shock mode at the default 2 g, three impacts in.
  shocklog: { w: 240, h: 135, draw(s, st = {}) {
    const top = 18;
    const log = [['00:42', '4.21 g', '30 ms', true], ['00:17', '2.36 g', '20 ms'], ['00:05', '3.08 g', '40 ms']];
    s.clear();
    statusBar(s, 'SHOCK LOG', T.err, 'ARMED', T.ok);
    // `tilt: true` draws drawTilt: armed at 10 degrees and moved 1.2 of them.
    if (st.tilt) {
      const w = s.w - 40;
      s.text(s.w >> 1, top + 26, 'SECURE', T.ok, 18, 'mc');
      s.text(s.w >> 1, top + 54, 'moved 1.2 of 10 deg allowed', T.dim, 0, 'mc');
      s.frame(20, top + 66, w, 8, T.line);
      s.rect(21, top + 67, (w - 2) * 1.2 / 10 | 0, 6, T.ok);
      s.text(s.w >> 1, top + 88, 'watching for 03:12', T.faint, 0, 'mc');
      footer(s, 'A disarm', 'hold B  back');
      return;
    }
    s.text(4, top + 4, 'PEAK', T.dim);
    s.text(40, top + 6, '4.21 g', T.text, 12);
    s.text(s.w - 4, top + 16, 'thr 2.0 g', T.faint, 0, 'mr');
    s.hline(4, top + 24, s.w - 8, T.line);
    s.rect(4, top + 28, 1.02 / 8 * (s.w - 8) | 0, 3, T.ok);   // the live magnitude, at rest
    log.forEach(([at, peak, dur, drop], i) => {
      const y = top + 38 + i * 11;
      s.text(4, y, at, T.dim);
      s.text(44, y, peak, T.text);
      s.text(96, y, dur, T.faint);
      if (drop) s.text(140, y, 'DROP', T.warn);
    });
    s.text(4, s.h - 12 - 8, `${log.length} events   100 Hz / 8 g sensor limit`, T.faint);
    footer(s, 'A disarm', 'hold B  back');
  } },

  // THROW after the third throw of a session, below the session's best.
  throw: { w: 240, h: 135, draw(s) {
    const num = '1.24', tw = s.width(num, 24), x = ((s.w - tw) >> 1) - 10;
    s.clear();
    statusBar(s, 'THROW', T.amber, '3', T.cyan);
    s.text(6, 22, 'caught', T.cyan, 2);
    s.text(s.w - 6, 22, '3.1g up  6g down', T.faint, 0, 'mr');
    s.text(x, 50, num, T.text, 24);
    s.text(x + tw + 4, 58, 'm', T.dim);
    s.text(s.w >> 1, 76, '1.01 s in the air', T.dim, 0, 'mc');
    s.hline(4, 84, s.w - 8, T.line);
    s.text(6, 94, 'best 1.37', T.dim);
    s.text(s.w - 6, 94, 'record 1.62', T.faint, 0, 'mr');
    s.text(s.w >> 1, 108, 'reads high if you catch it low', T.faint, 0, 'mc');
    footer(s, 'A clear   hold A record', 'B every throw');
  } },

  // BUS with an ENV III unit on PORT.A. The address names the SHT3x as a guess,
  // and the QMP6988 is named by its ID register.
  i2c: { w: 240, h: 135, draw(s, st) {
    const rows = [['0x44', 'SHT30 / SHT31 / SHT4x'], ['0x70', 'QMP6988', 'confirmed']];
    const sel = st.sel ?? 0;
    s.clear();
    statusBar(s, 'BUS', T.cyan);
    // `empty: true` draws the list with nothing plugged in: neither line is pulled up.
    if (st.empty) {
      s.text(6, 22, 'no pull-ups - port is empty', T.dim);
      s.hline(4, 30, s.w - 8, T.line);
      s.text(s.w >> 1, 62, 'nothing on the bus', T.faint, 2, 'mc');
      s.text(s.w >> 1, 82, 'plug something into PORT.A', T.faint, 0, 'mc');
      footer(s, null, 'hold B  back');
      return;
    }
    s.text(6, 22, `PORT.A  100 kHz  ${rows.length} found`, T.ok);
    s.hline(4, 30, s.w - 8, T.line);
    rows.forEach(([addr, name, state], i) => {
      const y = 38 + i * 17, on = i === sel;
      if (on) {
        s.roundRect(2, y - 8, s.w - 4, 16, 3, T.surface);
        s.rect(2, y - 8, 3, 16, T.cyan);
      }
      s.text(10, y, addr, on ? T.text : T.dim, 2);
      s.text(58, y, name, !on ? T.faint : state ? T.ok : T.cyan);
      if (state) s.text(58 + 8 * 6 + 4, y, state, T.faint);
    });
    footer(s, 'A next device', 'B registers');
  } },

  // SENSORS on the SHT3x of an ENV III unit, the first of its two parts.
  sensors: { w: 240, h: 135, draw(s, st = {}) {
    // `part: 1` is the unit's QMP6988, which its ID register confirms. 1008.6 hPa at
    // 24.1 C is 40 m by qmp6988AltitudeM(), which scales by the die temperature.
    // The readings are invented.
    const [name, tag, tagCol, readings] = st.part
      ? ['QMP6988', '0x70  confirmed', T.ok, [['Pressure', '1008.6', 'hPa'], ['Die temp', '24.1', 'C'], ['Altitude', '40', 'm']]]
      : ['SHT3x', '0x44  by address', T.dim, [['Temperature', '22.4', 'C'], ['Humidity', '47', '%']]];
    const top = 36, rowH = (s.h - 12 - top) / readings.length | 0;
    s.clear();
    statusBar(s, 'SENSORS', T.ok, `${(st.part || 0) + 1}/2`, T.ok);
    s.text(6, 22, name, T.text, 2);
    s.text(s.w - 6, 22, tag, tagCol, 0, 'mr');
    s.hline(4, 30, s.w - 8, T.line);
    readings.forEach(([label, val, unit], k) => {
      const y = top + rowH * k + (rowH >> 1);
      s.text(6, y, label, T.dim);
      s.text(s.w - 44, y, val, T.text, readings.length >= 3 ? 12 : 18, 'mr');
      s.text(s.w - 40, y, unit, T.dim, 2);
    });
    footer(s, 'A next sensor', 'B rescan   hold B  back');
  } },

  // MINES in play on MEDIUM, from MineApp::drawBoard, drawCursor and drawHeader.
  // One region is open, three mines are flagged and the cursor is parked. The
  // board is invented.
  'mine-board': { w: 240, h: 135, draw(s) {
    const COLS = 16, ROWS = 8, CELL = 15, TOP = 15, W = CELL - 1;
    const NUMBER = [null, T.blue, T.ok, T.err, '#B08BFF', T.warn, T.cyan, T.text, T.dim];
    const mines = new Set(['5,0', '11,0', '14,0', '8,1', '15,1', '5,2', '12,2', '9,3', '14,3', '6,4',
      '11,4', '0,5', '8,5', '13,5', '3,6', '10,6', '15,6', '1,7', '6,7', '12,7']);
    const flags = new Set(['5,0', '5,2', '0,5']);
    const around = (c, r) => [-1, 0, 1].flatMap((dr) => [-1, 0, 1].map((dc) => [c + dc, r + dr]))
      .filter(([x, y]) => (x !== c || y !== r) && x >= 0 && x < COLS && y >= 0 && y < ROWS);
    const count = (c, r) => around(c, r).filter(([x, y]) => mines.has(`${x},${y}`)).length;
    // The first press opened every cell with no mine beside it, and the numbers round them.
    const open = new Set();
    for (const todo = [[2, 2]]; todo.length;) {
      const [c, r] = todo.pop();
      if (open.has(`${c},${r}`)) continue;
      open.add(`${c},${r}`);
      if (!count(c, r)) todo.push(...around(c, r));
    }
    s.clear();
    for (let r = 0; r < ROWS; r++) {
      for (let c = 0; c < COLS; c++) {
        const x = c * CELL, y = TOP + r * CELL, key = `${c},${r}`;
        if (!open.has(key)) {
          s.rect(x, y, W, W, T.surface);
          if (flags.has(key)) {
            s.vline(x + 5, y + 3, W - 6, T.dim);
            fillTriangle(s, x + 5, y + 3, x + 11, y + 5, x + 5, y + 8, T.err);
          }
          continue;
        }
        s.rect(x, y, W, W, '#11151C');
        if (count(c, r)) s.text(x + 7, y + 8, count(c, r), NUMBER[count(c, r)], 0, 'mc');
      }
    }
    // The parked cursor: a green ring two pixels thick, inside its cell.
    const cx = 6 * CELL, cy = TOP + 2 * CELL;
    s.frame(cx, cy, W, W, T.ok);
    s.frame(cx + 1, cy + 1, W - 2, W - 2, T.ok);
    s.fillCircle(8, 7, 4, T.text);
    s.text(17, 7, mines.size - flags.size, T.text);
    s.text(236, 7, '1:24', T.text, 0, 'mr');
    s.text(120, 7, 'MEDIUM', T.dim, 0, 'mc');
    s.hline(0, 14, 240, T.line);
  } },

  // PIX on puzzle 4, half solved, from PixApp::drawBoard, drawCursor and
  // drawHeader. The clues are kPixClues[3]. Of the 86 marks, 85 are ones a solver
  // that never guesses makes. The other is a wrong shade in the top row, which
  // breaks the 0 beside it. The cursor is held and leans right.
  'pix-board': { w: 240, h: 135, draw(s) {
    const COLS = 18, ROWS = 9, CELL = 13, X0 = 3, Y0 = 16, W = CELL - 1;
    const CLUES = '1.....0.......4..4' + '..5.00...0..1.....' + '5.52....0......9.6' + '...........0.3....' +
      '2.23..66....0..68.' + '0.....9..3.......6' + '....8..9.......3..' + '...3.....2..0....6' + '0.0.3..5......0...';
    const MARKS = '...xxxx#xxx.....##' + '...xxxxxxxx...####' + '...xxxxxxxxxx.####' + '.......xxxxxxx####' +
      'xx...###..xxxx..##' + 'xx...####..xxx..##' + 'xx...####xx.....##' + '......###xx.......' + '........xx........';
    const mark = (c, r) => (c < 0 || c >= COLS || r < 0 || r >= ROWS ? null : MARKS[r * COLS + c]);
    s.clear();
    let met = 0, clues = 0;
    for (let r = 0; r < ROWS; r++) {
      for (let c = 0; c < COLS; c++) {
        const x = X0 + c * CELL, y = Y0 + r * CELL, m = mark(c, r), k = CLUES[r * COLS + c];
        s.rect(x, y, W, W, m === '#' ? '#4E93D6' : m === 'x' ? '#080A0E' : T.surface);
        if (k === '.') continue;
        let shaded = 0, unknown = 0;
        for (const dr of [-1, 0, 1]) {
          for (const dc of [-1, 0, 1]) {
            if (mark(c + dc, r + dr) === '#') shaded++;
            if (mark(c + dc, r + dr) === '.') unknown++;
          }
        }
        clues++;
        if (shaded === +k) met++;
        // A broken clue is red and a met one dims, as clueColour() has it.
        const col = shaded > +k || shaded + unknown < +k ? T.err
          : shaded === +k ? (m === '#' ? '#2E5A86' : T.faint) : (m === '#' ? T.bg : T.text);
        s.text(x + 6, y + 6, k, col, 0, 'mc');
      }
    }
    const cx = X0 + 11 * CELL, cy = Y0 + 4 * CELL;
    s.frame(cx - 1, cy - 1, W + 2, W + 2, T.text);
    s.vline(cx + W - 1, cy + 2, 7, T.text);
    s.text(4, 7, `${met}/${clues}`, T.text);
    s.text(236, 7, '2:41', T.text, 0, 'mr');
    s.hline(0, 14, 240, T.line);
  } },

  // CALIBRATION's list from CalibrationApp::drawList: the microphone offset
  // not yet measured, then the speaker test. `sel` picks the row.
  calib: { w: 240, h: 135, draw(s, st) {
    const top = 16, sel = st.sel ?? 0;
    const band = (y, col) => { s.roundRect(2, y + 1, s.w - 4, 24, 3, T.surface); s.rect(2, y + 1, 3, 24, col); };
    s.clear();
    statusBar(s, 'CALIBRATION', T.cyan, '0/1', T.dim);
    if (sel === 0) band(top, T.amber);
    s.text(10, top + 8, 'microphone', sel === 0 ? T.text : T.dim, 2);
    s.text(10, top + 19, 'dBFS to dB SPL', sel === 0 ? T.amber : T.faint);
    s.text(s.w - 8, top + 8, '+95.0 dB', T.dim, 2, 'mr');
    s.text(s.w - 8, top + 19, 'assumed', T.warn, 0, 'mr');
    if (sel === 1) band(top + 26, T.warn);
    s.text(10, top + 34, 'speaker', sel === 1 ? T.text : T.dim, 2);
    s.text(10, top + 45, 'codec, amplifier, panel', sel === 1 ? T.warn : T.faint);
    s.text(s.w - 8, top + 39, 'test', sel === 1 ? T.text : T.dim, 2, 'mr');
    s.text(120, top + 60, 'assumed is plausible, not measured', T.faint, 0, 'mc');
    footer(s, 'A open', 'B next   hold B back');
  } },

  // The microphone page from drawDetail and drawMicDetail: the stick hears 62,
  // the meter beside it says 58, and the offset is still the assumed one.
  'calib-mic': { w: 240, h: 135, draw(s) {
    s.clear();
    statusBar(s, 'CALIBRATION', T.cyan, '0/1', T.dim);
    s.text(6, 22, 'microphone', T.text, 2);
    s.text(s.w - 6, 22, 'ES8311', T.faint, 0, 'mr');
    s.hline(4, 34, s.w - 8, T.line);
    s.text(6, 46, 'hearing', T.faint);
    s.text(6, 64, '62~', T.dim, 12, 'ml');
    s.text(72, 68, 'dBA', T.faint);
    s.text(s.w - 6, 46, 'meter says', T.faint, 0, 'mr');
    s.text(s.w - 6, 64, '58', T.amber, 12, 'mr');
    s.hline(4, 84, s.w - 8, T.line);
    s.text(6, 92, 'offset +95.0 dB   assumed', T.faint);
    s.text(6, 103, 'dial what the meter says, then A+B', T.dim);
    footer(s, 'A +1   A+B apply', 'B -1   hold B back');
  } },

  // The speaker test from drawAudio: the speaker on and playing a tone, the
  // `playing` row selected.
  'calib-speaker': { w: 240, h: 135, draw(s, st) {
    const rows = [['speaker', 'ON', T.ok], ['volume', '112 of 180', T.dim], ['playing', 'tone', T.text],
      ['pitch', '4000 Hz', T.dim], ['quiet test', 'freeze 3s', T.cyan]];
    const sel = st.sel ?? 2;
    s.clear();
    statusBar(s, 'CALIBRATION', T.cyan, 'SPK', T.ok);
    rows.forEach(([name, val, tint], i) => {
      const y = 24 + i * 19, on = i === sel;
      if (on) s.roundRect(2, y - 9, s.w - 4, 18, 3, T.surface);
      s.text(10, y, name, on ? T.text : T.dim, 2);
      s.text(s.w - 8, y, val, on ? tint : T.faint, 2, 'mr');
    });
    s.text(120, 116, 'nothing else here is powered', T.faint, 0, 'mc');
    footer(s, 'A change', 'B next   hold B back');
  } },

  // SETTINGS with Library Mode on, from SystemInfoApp::drawSettings. The status
  // bar carries the LIB tag.
  'system-settings': { w: 240, h: 135, draw(s) {
    const rows = [['library mode', 'ON', T.warn], ['CALIBRATION', 'open', T.cyan]];
    const sel = 0;   // The hint under the rows and the footer belong to this row.
    s.clear();
    statusBar(s, 'SYSTEM', T.cyan, null, null, 78, true);
    rows.forEach(([name, val, tint], i) => {
      const y = 24 + i * 19, on = i === sel;
      if (on) s.roundRect(2, y - 9, s.w - 4, 18, 3, T.surface);
      s.text(10, y, name, on ? T.text : T.dim, 2);
      s.text(s.w - 8, y, val, on ? tint : T.faint, 2, 'mr');
    });
    wrapped(s, 8, 24 + rows.length * 19 + 4, s.w - 16, s.h - 14, 10,
      'Every sound off, in every tool - beeps, alarms, the synth, the test tone. ' +
      'The amplifier is never powered. Held across a reboot.', T.faint);
    footer(s, 'A next - hold toggle', 'B vitals');
  } },

  // LEVEL's Reversal zero at its second pose, from LevelApp::drawWizard: the
  // first pose is captured, and the stick lies still after the half turn and
  // waits for A. The gravity figures are invented.
  'level-reversal': { w: 240, h: 135, draw(s) {
    const top = 16, barY = top + 60;
    s.clear();
    statusBar(s, 'LEVEL', T.cyan, 'UNCAL', T.warn);
    s.roundRect(6, top + 2, 9, 4, 2, T.ok);
    s.roundRect(18, top + 2, 9, 4, 2, T.cyan);
    s.text(s.w - 4, top + 4, '2/2', T.faint, 0, 'mr');
    s.text(s.w >> 1, top + 24, 'ROTATE 180 DEG', T.text, 12, 'mc');
    s.text(s.w >> 1, top + 42, 'same spot, same face, spun half turn', T.dim, 0, 'mc');
    s.text(s.w >> 1, barY + 4, 'READY - press A', T.ok, 0, 'mc');
    s.text(s.w >> 1, barY + 22, 'g  +0.012  -0.021  +0.999', T.faint, 0, 'mc');
    footer(s, 'A capture', 'B cancel');
  } },

  // BUS reading the registers of the QMP6988, on the last of its four pages, from
  // BusApp::drawDump. D1 holds the chip id 5C, which is how BUS confirms the
  // part. F1 and F4 hold what the SENSORS driver wrote, 02 and 33. The other
  // bytes are invented.
  'i2c-regs': { w: 240, h: 135, draw(s) {
    const page = ['00 00 00 00 00 00 00 00', '00 00 00 00 00 00 00 00', '00 5C 00 00 00 00 00 00', '00 00 00 00 00 00 00 00',
      '00 00 00 00 00 00 00 00', '00 00 00 00 00 00 00 00', '00 02 00 00 33 00 00 5A', 'E1 40 61 2C 80 00 00 00'];
    s.clear();
    statusBar(s, 'BUS', T.cyan, '4/4', T.cyan);
    s.text(6, 22, '0x70', T.text, 2);
    s.text(52, 22, 'QMP6988', T.ok);
    s.hline(4, 30, s.w - 8, T.line);
    page.forEach((row, r) => {
      const y = 38 + r * 10;
      s.text(6, y, (0xC0 + r * 8).toString(16).toUpperCase(), T.dim);
      row.split(' ').forEach((cell, c) => s.text(26 + c * 20, y, cell, T.text));
    });
    footer(s, 'A next page', 'B re-read   hold B  list');
  } },

  // THROW's list of the session from ThrowApp::drawList, newest first. The
  // second throw is the best, and the oldest one spun.
  'throw-list': { w: 240, h: 135, draw(s) {
    const hist = [['1.24 m', '1.01 s', '6g'], ['1.37 m', '1.06 s', '7g', 'best'], ['0.82 m', '0.82 s', '5g', 'spun']];
    s.clear();
    statusBar(s, 'THROW', T.amber, '3', T.cyan);
    s.text(6, 22, 'every throw', T.text, 2);
    s.text(s.w - 6, 22, '3 thrown', T.faint, 0, 'mr');
    s.hline(4, 32, s.w - 8, T.line);
    hist.forEach(([height, air, catchG, note], i) => {
      const y = 40 + i * 10, best = note === 'best';
      if (best) s.text(6, y, '>', T.ok);
      s.text(16, y, height, best ? T.ok : i === 0 ? T.text : T.dim);
      s.text(74, y, air, T.faint);
      s.text(132, y, catchG, T.faint);
      if (note === 'spun') s.text(174, y, 'spun', T.warn);
    });
    footer(s, 'A clear   hold A record', 'B back');
  } },

  // RULER, the app of the "Write your first app" tutorial, after each of its
  // first three steps. `text` is the string its onDraw centres, and `hint` is
  // its footer hint.
  ruler: { w: 240, h: 135, draw(s, st = {}) {
    s.clear();
    statusBar(s, 'RULER', T.cyan);
    if (st.text) s.text(s.w >> 1, s.h >> 1, st.text, T.text, 12, 'mc');
    if (st.hint) footer(s, st.hint, null);
  } },
};

/**
 * Runs a drawing on a w x h grid and returns it as SVG. Each colour becomes
 * one path, so pixels of a colour show no seams at any scale.
 */
function toSvg(w, h, draw, attrs = '') {
  const px = new Array(w * h).fill(null);
  const ctx = {
    fillStyle: '',
    fillRect(x, y, rw, rh) {
      for (let j = Math.max(0, y); j < Math.min(h, y + rh); j++)
        for (let i = Math.max(0, x); i < Math.min(w, x + rw); i++) px[j * w + i] = this.fillStyle;
    },
  };
  draw(new Scr(ctx, w, h));
  // A drawing that fills every pixel gets its commonest colour as one rectangle.
  const count = new Map();
  for (const c of px) count.set(c, (count.get(c) || 0) + 1);
  const ground = count.has(null) ? null : [...count].sort((a, b) => b[1] - a[1])[0][0];
  const paths = new Map();
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w;) {
      const c = px[y * w + x];
      let end = x + 1;
      while (end < w && px[y * w + end] === c) end++;
      if (c && c !== ground) paths.set(c, (paths.get(c) || '') + `M${x} ${y}h${end - x}v1h-${end - x}z`);
      x = end;
    }
  }
  const body = (ground ? `<rect width="${w}" height="${h}" fill="${ground}"/>` : '') +
    [...paths].map(([c, d]) => `<path fill="${c}" d="${d}"/>`).join('');
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${w} ${h}"${attrs}>${body}</svg>`;
}

/** Returns a named screen as SVG. */
function screenSvg(name, st = {}) {
  const def = SCREENS[name];
  return toSvg(def.w, def.h, (s) => def.draw(s, st), ` width="${def.w}" height="${def.h}"`);
}

/** Returns a string in a device font as SVG, `scale` CSS pixels a panel pixel. */
function wordSvg(str, font, col, scale) {
  const w = new Scr(null, 1, 1).width(str, font);
  const h = font === 0 ? 8 : 16;
  return toSvg(w, h, (s) => s.text(0, 0, str, col, font, 'tl'),
    ` width="${w * scale}" height="${h * scale}" aria-hidden="true"`);
}

/** Renders a string in Font0 as text blocks, two pixel rows per line. */
function asciiWord(str) {
  const rows = Array.from({ length: 8 }, () => []);
  for (const ch of str) {
    const cols = FONT0[ch.charCodeAt(0) - 32];
    for (let r = 0; r < 8; r++) {
      for (let c = 0; c < 6; c++) rows[r].push(c < 5 && (cols[c] >> r) & 1);
    }
  }
  const out = [];
  for (let r = 0; r < 8; r += 2) {
    out.push(rows[r].map((top, i) => {
      const low = rows[r + 1][i];
      return top && low ? '█' : top ? '▀' : low ? '▄' : ' ';
    }).join('').replace(/\s+$/, ''));
  }
  return out.join('\n');
}

/**
 * Wires a stick drawing to the launcher. B moves, A opens, hold A goes back
 * one row, hold B leaves an app. Timings follow ButtonGrammar (550 ms long press).
 */
function driveStick(root) {
  const glass = root.querySelector('.glass');
  const caption = root.querySelector('[data-caption]');
  let stack = [{ screen: 'launcher', st: { sel: 2 } }];
  let raf = 0;

  const still = matchMedia('(prefers-reduced-motion: reduce)').matches;
  function render() {
    cancelAnimationFrame(raf);
    const top = stack[stack.length - 1];
    const def = SCREENS[top.screen];
    root.dataset.orient = def.h > def.w ? 'portrait' : 'landscape';
    const redraw = () => { glass.innerHTML = screenSvg(top.screen, top.st); };
    redraw();
    if (caption) caption.textContent = top.label || 'Launcher';
    if (top.screen === 'analyser' && !still) {
      let last = 0;
      const tick = (now) => {
        if (now - last > 66) { top.st.t = now / 1000; redraw(); last = now; }
        raf = requestAnimationFrame(tick);
      };
      raf = requestAnimationFrame(tick);
    }
  }

  function list() {
    const top = stack[stack.length - 1];
    if (top.screen === 'launcher') return APPS;
    if (top.screen === 'folder') return top.st.folder.children;
    if (top.screen === 'notes') return NOTES;
    return null;
  }

  function press(btn, long) {
    const top = stack[stack.length - 1];
    const items = list();
    if (btn === 'B' && long) { if (stack.length > 1) stack.pop(); }
    else if (btn === 'B' && items) top.st.sel = ((top.st.sel ?? 0) + 1) % items.length;
    else if (btn === 'A' && long && items) top.st.sel = ((top.st.sel ?? 0) + items.length - 1) % items.length;
    else if (btn === 'A' && top.screen === 'notes') {
      stack.push({ screen: 'notes-read', st: { note: top.st.sel ?? 0 }, label: 'NOTES' });
    } else if (btn === 'A' && items) {
      const app = items[top.st.sel ?? 0];
      if (app.children) stack.push({ screen: 'folder', st: { folder: app, sel: 0 }, label: app.title });
      else stack.push({ screen: app.id, st: {}, label: app.title });
    }
    render();
  }

  for (const b of root.querySelectorAll('[data-btn]')) {
    let downAt = 0;
    b.addEventListener('pointerdown', (e) => { downAt = e.timeStamp; b.setPointerCapture(e.pointerId); });
    b.addEventListener('pointerup', (e) => { if (downAt) press(b.dataset.btn, e.timeStamp - downAt >= 550); downAt = 0; });
    b.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); press(b.dataset.btn, e.shiftKey); }
    });
  }
  root.addEventListener('keydown', (e) => {
    const k = e.key.toLowerCase();
    if (k === 'a' || k === 'b') press(k.toUpperCase(), e.shiftKey);
  });
  render();
}
