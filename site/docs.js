// Shows one Markdown file in the page: README.md on the overview, and
// docs/<route>.md when ?p= names a route. site.js has already read the route.
// Needs docs-core.js, marked and site.js loaded first.

const FILE = route === null ? 'README.md' : `docs/${route}.md`;

const CHIP = { tutorials: 'TUTORIAL', 'how-to': 'HOW-TO', reference: 'REFERENCE', explanation: 'EXPLANATION', project: 'PROJECT' };

/** Returns the crumb of a route: its kind in capitals, then the rest of its path. */
function crumbOf(path) {
  const [first, ...rest] = path.split('/');
  if (path === 'README') return 'DOCS';
  return (DOC_KINDS.includes(first) ? [first.toUpperCase(), ...rest] : ['PROJECT', first, ...rest]).join(' / ');
}

/**
 * Fills the head of the article: crumb, title, source link, chip and accent.
 * `page` is the page's entry in the index, or null while the index is unknown.
 */
function showHead(title, page) {
  const home = route === null;
  const first = home ? '' : route.split('/')[0];
  // The overview and the list of pages have no kind, so they have no chip.
  const kind = home || route === 'README' ? null : DOC_KINDS.includes(first) ? first : 'project';
  const isApp = Boolean(page && page.app);
  // The overview is amber, the project's own colour. An app with no launcher
  // row of its own, such as CALIBRATION, keeps cyan.
  const accent = home ? T.amber : (isApp && appByTitle(page.title)?.accent) || T.cyan;
  const source = document.getElementById('sd-source');

  document.body.classList.toggle('home', home);
  document.getElementById('sd-crumb').textContent = home ? '' : crumbOf(route);
  source.href = `${REPO}/blob/main/${FILE}`;
  source.hidden = false;
  document.title = home ? title : `${title} - StickDriver`;
  document.querySelector('.bar').style.setProperty('--bar-accent', accent);

  // An app's page draws its name as the launcher does, in Font2. On the
  // overview the bar already shows the name, so the title is for screen readers.
  const h1 = document.getElementById('sd-title');
  h1.classList.toggle('sr', home);
  h1.innerHTML = isApp
    ? `<span class="px" aria-hidden="true">${wordSvg(title, 2, T.text, 2)}</span><span class="sr">${esc(title)}</span>`
    : esc(title);

  const chip = document.getElementById('sd-chip');
  chip.hidden = !kind;
  if (kind) {
    chip.innerHTML = `<span aria-hidden="true">${wordSvg(CHIP[kind], 0, readableOn(accent), 1)}</span><span class="sr">${CHIP[kind]}</span>`;
  }
}

/** Says that the page of `route` could not be shown, and links to the list of pages. */
function showMissing() {
  document.getElementById('sd-crumb').textContent = 'DOCS';
  document.getElementById('sd-source').hidden = true;
  document.getElementById('sd-chip').hidden = true;
  document.getElementById('sd-title').textContent = 'Page not found';
  document.title = 'Page not found - StickDriver';
  document.getElementById('sd-doc').innerHTML = `<p>The page <code>${esc(FILE)}</code> could not be shown.</p>
    <p><a href="?p=README">Go to the list of pages</a></p>`;
}

/**
 * Parses rendered Markdown into an inert document, so no image loads before
 * its path is rewritten. The result is not sanitised: the pages are this
 * site's own files, and routeOf() keeps the fetch inside docs/.
 */
function parseArticle(html) {
  return new DOMParser().parseFromString(html, 'text/html').body;
}

/** Returns the text of the heading above an element, or `fallback`. */
function headingBefore(el, fallback) {
  for (let n = el.previousElementSibling; n; n = n.previousElementSibling) {
    if (/^H[1-6]$/.test(n.tagName)) return n.textContent;
  }
  return fallback;
}

/**
 * Puts a screen in its bezel frame, with its alt text as the caption. The
 * frame is a button, and a press opens the screen large.
 */
function framed(img) {
  const doc = img.ownerDocument;
  const figure = doc.createElement('figure');
  const button = doc.createElement('button');
  const caption = doc.createElement('figcaption');
  button.type = 'button';
  button.className = 'screen';
  button.setAttribute('aria-label', `Enlarge: ${img.alt}`);
  caption.textContent = img.alt;
  // Most screens are landscape. A portrait one takes its own size when it loads.
  img.setAttribute('width', 240);
  img.setAttribute('height', 135);
  img.addEventListener('load', () => {
    if (!img.naturalWidth) return;
    img.setAttribute('width', img.naturalWidth);
    img.setAttribute('height', img.naturalHeight);
  });
  button.append(img);
  figure.append(button, caption);
  return figure;
}

/**
 * Makes a parsed article ready for the page. Headings get the ids GitHub gives
 * them, links and images get their addresses on this site, a table gets a
 * wrapper it can scroll in, and neighbouring screens become one strip. A
 * picture that is not a screen stays as it is.
 */
function dress(article, title) {
  const doc = article.ownerDocument;
  for (const h of article.querySelectorAll('h2, h3, h4, h5, h6')) h.id = slugify(h.textContent);
  for (const a of article.querySelectorAll('a[href]')) {
    const href = resolveLink(FILE, a.getAttribute('href'), REPO, SITE_URL);
    a.setAttribute('href', href);
    if (/^[a-z][a-z0-9+.-]*:/i.test(href)) a.setAttribute('rel', 'noopener');
  }
  for (const img of article.querySelectorAll('img[src]')) {
    img.setAttribute('src', resolveLink(FILE, img.getAttribute('src'), REPO, SITE_URL));
  }
  for (const table of article.querySelectorAll('table')) {
    const wrap = doc.createElement('div');
    wrap.className = 'tablewrap';
    wrap.setAttribute('tabindex', '0');
    wrap.setAttribute('role', 'region');
    wrap.setAttribute('aria-label', headingBefore(table, title));
    table.replaceWith(wrap);
    wrap.append(table);
  }
  for (const p of article.querySelectorAll('p')) {
    const imgs = [...p.querySelectorAll('img')];
    if (!imgs.length || imgs.length !== p.children.length || p.textContent.trim()) continue;
    if (!imgs.every((img) => img.getAttribute('src').startsWith('screens/'))) continue;
    const shots = doc.createElement('div');
    shots.className = 'shots';
    shots.append(...imgs.map(framed));
    p.replaceWith(shots);
  }
}

/**
 * Puts the site's two interactive parts where the page asks for them. A page
 * asks with a comment, `site:stick` or `site:flasher`, which GitHub does not
 * show. The parts are templates in index.html.
 */
function placeParts(article) {
  const marks = [];
  const walker = document.createTreeWalker(article, NodeFilter.SHOW_COMMENT);
  while (walker.nextNode()) marks.push(walker.currentNode);
  for (const mark of marks) {
    const template = document.getElementById(`sd-${mark.data.trim().replace(/^site:/, '')}`);
    if (!mark.data.trim().startsWith('site:') || !template) continue;
    const part = template.content.firstElementChild.cloneNode(true);
    mark.replaceWith(part);
    if (part.matches('.flasher')) showFirmware(part);
    else driveStick(part.querySelector('.stage'));
  }
}

/** Lists the second-level headings beside the article, when there are three or more. */
function showToc() {
  const toc = document.getElementById('sd-toc');
  const heads = [...document.querySelectorAll('#sd-doc h2')];
  toc.hidden = heads.length < 3;
  toc.innerHTML = toc.hidden ? '' : '<strong>On this page</strong>' +
    heads.map((h) => `<a href="#${h.id}">${esc(h.textContent)}</a>`).join('');
}

/**
 * Scrolls to the heading the address names. The browser tried this before the
 * article existed. Screens above the heading move it as they load, so this
 * scrolls again when they have, unless the reader has moved the page since.
 */
async function scrollToHash() {
  if (location.hash.length < 2) return;
  let id;
  // A hand-typed address may hold a % that decodes to nothing.
  try { id = decodeURIComponent(location.hash.slice(1)); } catch { return; }
  const target = document.getElementById(id);
  if (!target) return;
  target.scrollIntoView();
  const loading = [...document.querySelectorAll('#sd-doc img')].filter((img) => !img.complete).map((img) =>
    new Promise((settle) => {
      img.addEventListener('load', settle, { once: true });
      img.addEventListener('error', settle, { once: true });
    }));
  if (!loading.length) return;
  const y = scrollY;
  await Promise.race([Promise.all(loading), new Promise((settle) => setTimeout(settle, 1500))]);
  if (Math.abs(scrollY - y) < 2) target.scrollIntoView();
}

/**
 * Opens a screen large, with its caption. The scale is the largest whole
 * number, three at most, that leaves room in the window for the dialog's own
 * padding, caption and button.
 */
function enlarge(img) {
  const dialog = document.getElementById('sd-shot');
  const big = dialog.querySelector('img');
  const w = Number(img.getAttribute('width')), h = Number(img.getAttribute('height'));
  const k = Math.max(1, Math.min(3, Math.floor(Math.min((innerWidth * 0.96 - 34) / w, (innerHeight - 150) / h))));
  big.setAttribute('src', img.getAttribute('src'));
  big.setAttribute('alt', img.alt);
  big.setAttribute('width', w * k);
  big.setAttribute('height', h * k);
  dialog.querySelector('figcaption').textContent = img.alt;
  dialog.showModal();
}

/**
 * Fetches the page of `route` and shows it. A page that cannot be read or
 * rendered says so and links to the list of pages. The article does not wait
 * for the index: when the index arrives, an app's page takes its pixel title
 * and its accent.
 */
async function showDoc() {
  const doc = document.getElementById('sd-doc');
  let title;
  try {
    const res = await fetch(FILE);
    if (!res.ok) throw new Error(`${FILE}: ${res.status}`);
    const article = parseArticle(marked.parse(await res.text()));
    const h1 = article.querySelector('h1');
    title = h1 ? h1.textContent : route === null ? 'StickDriver' : route;
    if (h1) h1.remove();
    // The README opens with the name drawn in text blocks, for GitHub. Here the
    // status bar is the mark, so that block is left out.
    if (route === null && article.firstElementChild?.matches('pre')) article.firstElementChild.remove();
    dress(article, title);
    showHead(title, null);
    doc.replaceChildren(...article.childNodes);
    placeParts(doc);
  } catch {
    showMissing();
    return;
  }
  showToc();
  scrollToHash();
  const index = await loadIndex();
  const page = index && index.pages.find((p) => p.route === route);
  if (page) showHead(title, page);
}

document.getElementById('sd-doc').addEventListener('click', (event) => {
  const button = event.target.closest('button.screen');
  if (button) enlarge(button.querySelector('img'));
});

// A browser without `closedby` gets the click on the backdrop by hand. The
// dialog is the target of a click on its backdrop and on its own padding, so
// the click must also land outside its box.
const shot = document.getElementById('sd-shot');
if (!('closedBy' in HTMLDialogElement.prototype)) {
  shot.addEventListener('click', (event) => {
    if (event.target !== shot) return;
    const box = shot.getBoundingClientRect();
    const inside = box.top <= event.clientY && event.clientY <= box.bottom &&
      box.left <= event.clientX && event.clientX <= box.right;
    if (!inside) shot.close();
  });
}

showDoc();
