// Builds the status bar, the sidebar, the footer and the favicon of the site's
// one page. Needs fonts.js, screen.js and docs-core.js loaded first.

const REPO = 'https://github.com/dontseyit/stickdriver';
// The site's own address, as the docs write it in links to the flasher.
const SITE_URL = 'https://dontseyit.github.io/stickdriver/';

// The page ?p= names. With no ?p the page is the overview, and has no route.
const asked = new URLSearchParams(location.search).get('p');
const route = asked === null ? null : routeOf(asked);

/** Escapes text for use in markup. */
function esc(text) {
  return text.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
}

/** Finds a launcher app by its title, inside a folder too. */
function appByTitle(title) {
  for (const a of APPS) {
    if (a.title === title) return a;
    const child = (a.children || []).find((c) => c.title === title);
    if (child) return child;
  }
  return null;
}

let indexLoad;
/**
 * Fetches docs/README.md, the list of pages, and parses it. It fetches once.
 * The promise resolves to null when the file cannot be read.
 */
function loadIndex() {
  indexLoad ??= fetch('docs/README.md')
    .then((r) => (r.ok ? r.text() : Promise.reject(new Error(String(r.status)))))
    .then(parseIndex)
    .catch(() => null);
  return indexLoad;
}

/** Draws the status bar mark's favicon: an amber S over an amber hairline. */
function setFavicon() {
  const svg = toSvg(16, 16, (s) => {
    s.clear();
    s.rect(0, 0, 16, 13, T.surface);
    s.hline(0, 13, 16, T.amber);
    s.text(5, 3, 'S', T.amber, 0, 'tl');
  });
  const link = document.createElement('link');
  link.rel = 'icon';
  link.href = 'data:image/svg+xml,' + encodeURIComponent(svg);
  document.head.append(link);
}

/**
 * Builds the status bar, with a skip link before it. The docs page fills the
 * chip and sets the accent.
 */
function buildBar() {
  const skip = document.createElement('a');
  skip.className = 'skip';
  skip.href = '#sd-main';
  skip.textContent = 'Skip to the page';
  const bar = document.createElement('header');
  bar.className = 'bar';
  bar.style.setProperty('--bar-accent', route === null ? T.amber : T.cyan);
  bar.innerHTML = `<a class="mark" href="./" aria-label="StickDriver home">
      <span class="px" data-word="STICKDRIVER" data-font="0" data-scale="2" data-col="amber"></span></a>
    <nav aria-label="Site"><span class="chip" id="sd-chip" hidden></span>
      <a class="flash" href="./#flash">Flash</a><a href="${REPO}">GitHub</a></nav>`;
  document.body.prepend(skip, bar);
}

/** Returns a sidebar row. `accent` colours the bar of the current row. */
function row(label, href, { sub = '', accent = '', current = false, title = label } = {}) {
  const cur = current ? ' aria-current="page"' : '';
  const style = accent ? ` style="--row-accent:${accent}"` : '';
  const subline = sub ? `<span class="sub">${esc(sub)}</span>` : '';
  return `<a class="row" href="${href}" data-title="${esc(title)}" data-blurb="${esc(sub)}"${cur}${style}>${label}${subline}</a>`;
}

/**
 * Returns the row of a docs page. An app's page draws its name in Font2, and
 * takes the accent of its launcher row when it has one.
 */
function pageRow(page) {
  const app = page.app && appByTitle(page.title);
  const label = page.app
    ? `<span class="px" data-word="${esc(page.title)}" data-font="2" data-scale="1" data-col="current" aria-hidden="true"></span><span class="sr">${esc(page.title)}</span>`
    : esc(page.title);
  return row(label, `?p=${esc(page.route)}`,
    { sub: page.blurb, accent: app ? app.accent : '', current: page.route === route, title: page.title });
}

/** Returns one group of the sidebar: its name, a count if it has one, and its rows. */
function navGroup(title, count, rows) {
  return `<div class="group" data-title="${esc(title)}">
    <h2>${esc(title)}${count ? ` <span class="count">${count}</span>` : ''}</h2><div class="rows">${rows}</div></div>`;
}

/**
 * Hides the sidebar rows that do not match the filter, then a label or a group
 * with no row left.
 */
function applyFilter() {
  const aside = document.getElementById('sd-nav');
  const query = document.getElementById('sd-filter').value;
  let left = 0;
  for (const g of aside.querySelectorAll('.group')) {
    let any = false;
    for (const a of g.querySelectorAll('a.row')) {
      a.hidden = !matches({ title: a.dataset.title, blurb: a.dataset.blurb }, g.dataset.title, query);
      any ||= !a.hidden;
    }
    for (const label of g.querySelectorAll('.label')) {
      let shown = false;
      for (let el = label.nextElementSibling; el && !el.classList.contains('label'); el = el.nextElementSibling) {
        shown ||= !el.hidden;
      }
      label.hidden = !shown;
    }
    g.hidden = !any;
    left += any;
  }
  // The line is a live status that stays in the page, so a screen reader hears it change.
  document.getElementById('sd-nomatch').textContent = left ? '' : 'No page matches.';
}

/**
 * Builds the sidebar once: a filter, the Start group, and an empty place that
 * fillNav() fills when the index arrives. The filter and the menu are never
 * rebuilt, so what the reader typed or opened stays.
 */
function buildNav() {
  const aside = document.getElementById('sd-nav');
  const start = navGroup('Start', 0,
    row('Overview', './', { accent: T.amber, current: route === null }) +
    row('Flash from the browser', './#flash') +
    row('All pages', '?p=README', { current: route === 'README' }));
  aside.innerHTML = `<details id="sd-menu"><summary>Pages</summary>
    <search><input id="sd-filter" type="search" placeholder="Filter pages" aria-label="Filter pages" autocomplete="off"></search>
    <nav aria-label="Pages">${start}<div id="sd-groups"></div></nav>
    <p id="sd-nomatch" role="status"></p><p class="total" id="sd-total" hidden></p></details>`;
  document.getElementById('sd-filter').addEventListener('input', applyFilter);

  // The menu stays open beside the page, and folds above it on a phone.
  const wide = matchMedia('(min-width: 821px)');
  const menu = document.getElementById('sd-menu');
  const fit = () => { menu.open = wide.matches; };
  wide.addEventListener('change', fit);
  fit();
}

/** Fills the sidebar with one group for each group of the index, and the page count. */
function fillNav(index) {
  const aside = document.getElementById('sd-nav');
  document.getElementById('sd-groups').innerHTML = index.groups.map((g) => navGroup(g.title,
    g.rows.filter((r) => r.route).length,
    g.rows.map((r) => (r.route ? pageRow(r) : `<p class="label">${esc(r.label)}</p>`)).join(''))).join('');
  const total = document.getElementById('sd-total');
  total.innerHTML = `<span class="px" data-word="${index.pages.length} PAGES" data-font="0" data-scale="1"
    data-col="faint" aria-hidden="true"></span><span class="sr">${index.pages.length} PAGES</span>`;
  total.hidden = false;
  drawWords(aside);
  applyFilter();
  aside.querySelector('[aria-current]')?.scrollIntoView({ block: 'nearest' });
}

/**
 * Fills the footer with the previous and the next page in reading order. The
 * overview comes before the first page, and so does the list of all pages. A
 * route the index does not list has no neighbours.
 */
function buildFooter(index) {
  const pages = index ? index.pages : [];
  const link = (p, word) => (p ? `<a href="?p=${esc(p.route)}">${word} <b>${esc(p.title)}</b></a>` : '');
  const i = pages.findIndex((p) => p.route === route);
  const overview = '<a href="./">previous <b>Overview</b></a>';
  let prev = '', next = '';
  if (route === null || route === 'README') {
    prev = route ? overview : '';
    next = link(pages[0], 'next');
  } else if (i >= 0) {
    prev = i ? link(pages[i - 1], 'previous') : overview;
    next = link(pages[i + 1], 'next');
  }
  document.getElementById('sd-hints').innerHTML = `<span>${prev}</span><span>${next}</span>`;
}

/** Draws every [data-word] under `root` in a device font, as SVG. */
function drawWords(root = document) {
  for (const el of root.querySelectorAll('[data-word]')) {
    const svg = wordSvg(el.dataset.word, +el.dataset.font, T[el.dataset.col] || T.text, +el.dataset.scale);
    // A word in the `current` colour follows the text colour of its row.
    el.innerHTML = el.dataset.col === 'current' ? svg.replace(/fill="[^"]*"/g, 'fill="currentColor"') : svg;
  }
}

/**
 * Shows the version a flasher on the page installs. A site with no release has
 * no manifest, and the flasher says so.
 */
function showFirmware(flasher) {
  fetch('firmware/manifest.json')
    .then((r) => (r.ok ? r.json() : Promise.reject()))
    .then((m) => { flasher.querySelector('.fw-version').textContent = m.version; })
    .catch(() => { flasher.innerHTML = '<p class="dim">No release is published yet.</p>'; });
}

setFavicon();
buildBar();
buildNav();
drawWords();
loadIndex().then((index) => {
  if (index) fillNav(index);
  buildFooter(index);
});
