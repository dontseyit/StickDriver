// Builds the status bar, the sidebar, the footer and the favicon for every
// page. A page holds only its own content and names itself in <body data-page>.
// Needs fonts.js and screen.js loaded first.

const REPO = 'https://github.com/dontseyit/stickdriver';

// The overview, then each app's section of the user guide in launcher order.
// The footer links the overview to its neighbour.
const PAGES = [
  { href: 'index.html', title: 'Overview', accent: T.amber },
  ...APPS.map((a) => ({ href: `${REPO}/blob/main/docs/user-guide.md#${a.id}`, title: a.title, accent: a.accent, app: a.id })),
];

const FRAMEWORK = [
  ['User guide', 'user-guide.md'], ['Roadmap', 'roadmap.md'],
  ['Writing apps', 'writing-apps.md'], ['Architecture', 'architecture.md'],
  ['Theme', 'theme.md'], ['The device', 'device.md'],
];

const here = document.body.dataset.page;
const page = PAGES.find((p) => p.href === here) || PAGES[0];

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

function buildBar() {
  const bar = document.createElement('header');
  bar.className = 'bar';
  bar.style.setProperty('--bar-accent', page.accent);
  bar.innerHTML = `<a class="mark" href="index.html" aria-label="StickDriver home">
      <span class="px" data-word="STICKDRIVER" data-font="0" data-scale="2" data-col="amber"></span></a>
    <nav aria-label="Site"><a href="${REPO}">GitHub</a></nav>`;
  document.body.prepend(bar);
}

function row(label, href, sub, accent) {
  const current = href === here ? ' aria-current="page"' : '';
  const style = accent ? ` style="--row-accent:${accent}"` : '';
  const subline = sub ? `<span class="sub">${sub}</span>` : '';
  return href
    ? `<a class="row" href="${href}"${current}${style}>${label}${subline}</a>`
    : `<span class="row" aria-disabled="true">${label}${subline}</span>`;
}

function buildNav() {
  const appPage = (id) => PAGES.find((p) => p.app === id);
  const apps = APPS.map((a) => row(a.title, appPage(a.id)?.href, a.sub, a.accent)).join('');
  const docs = FRAMEWORK.map(([t, f]) => row(t, `${REPO}/blob/main/docs/${f}`)).join('');
  const aside = document.getElementById('nav');
  aside.innerHTML = `<details id="menu"><summary>Pages</summary>
    <div><h2>Start</h2><nav>
      ${row('Overview', 'index.html', null, T.amber)}
      ${row('Flash from the browser', 'index.html#flash')}
      ${row('Build and flash', 'index.html#build')}
      ${row('Write an app', 'index.html#write')}
    </nav></div>
    <div><h2>Apps, in launcher order</h2><nav>${apps}</nav></div>
    <div><h2>Docs, on GitHub</h2><nav>${docs}</nav></div>
  </details>`;
  // The menu stays open beside the page, and folds above it on a phone.
  const wide = matchMedia('(min-width: 821px)');
  const menu = document.getElementById('menu');
  const fit = () => { menu.open = wide.matches; };
  wide.addEventListener('change', fit);
  fit();
}

function buildFooter() {
  const i = PAGES.indexOf(page);
  const prev = PAGES[i - 1], next = PAGES[i + 1];
  document.getElementById('hints').innerHTML =
    `<span>${prev ? `<a href="${prev.href}">previous <b>${prev.title}</b></a>` : ''}</span>` +
    `<span>${next ? `<a href="${next.href}">next <b>${next.title}</b></a>` : ''}</span>`;
}

/** Draws every [data-word] in a device font, as SVG. */
function drawWords() {
  for (const el of document.querySelectorAll('[data-word]'))
    el.innerHTML = wordSvg(el.dataset.word, +el.dataset.font, T[el.dataset.col], +el.dataset.scale);
}

/** Shows the version the flasher installs. A site with no release has no manifest. */
function showFirmware() {
  const version = document.getElementById('fw-version');
  if (!version) return;
  fetch('firmware/manifest.json')
    .then((r) => (r.ok ? r.json() : Promise.reject()))
    .then((m) => { version.textContent = m.version; })
    .catch(() => {
      document.getElementById('flasher').innerHTML = '<p class="dim">No release is published yet.</p>';
    });
}

setFavicon();
buildBar();
buildNav();
buildFooter();
drawWords();
showFirmware();
const stick = document.getElementById('stick');
if (stick) driveStick(stick);
