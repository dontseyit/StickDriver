// Drives the page shell: the index and its filter, the stick, the flasher and
// the enlarged screen. Needs fonts.js and screen.js loaded first. The block
// keeps its names apart from theirs.
{
  const $ = (s) => document.querySelector(s);
  const index = $('#index'), open = $('#open'), page = $('#page');
  const home = document.body.matches('.home');

  // An address of the old one-page site, ?p=<route>, goes to the page it named.
  const old = new URLSearchParams(location.search).get('p');
  if (home && old && /^[a-z0-9-]+(\/[a-z0-9-]+)*$/i.test(old)) {
    location.replace(`${old === 'README' ? 'index' : old}.html${location.hash}`);
  }

  // The favicon is the status bar's mark: an amber S over an amber hairline.
  const icon = document.createElement('link');
  icon.rel = 'icon';
  icon.href = 'data:image/svg+xml,' + encodeURIComponent(toSvg(16, 16, (s) => {
    s.clear();
    s.rect(0, 0, 16, 13, T.surface);
    s.hline(0, 13, 16, T.amber);
    s.text(5, 3, 'S', T.amber, 0, 'tl');
  }));
  document.head.append(icon);

  // The index is a drawer on a phone and a column beside the page from 60rem.
  const setOpen = (on) => {
    index.togglePopover(on); page.inert = on;
    open.setAttribute('aria-expanded', on);
    if (on) showHere();
    if (!on) open.focus();
  };
  open.onclick = () => setOpen(true);
  $('#close').onclick = () => setOpen(false);
  addEventListener('keydown', (e) => { if (e.key === 'Escape' && page.inert) setOpen(false); });
  matchMedia('(min-width: 60rem)').onchange = (e) => { if (e.matches && page.inert) setOpen(false); };
  // not scrollIntoView: that would scroll the page as well
  const list = index.querySelector('nav'), here = list.querySelector('[aria-current]');
  const showHere = () => { if (here) list.scrollTop = here.offsetTop - list.clientHeight / 2; };
  showHere();

  // The filter: a page stays when its title, summary and headings hold every word.
  const rows = [...index.querySelectorAll('li[data-find]')], total = $('#count').textContent;
  $('#find').oninput = (e) => {
    const words = e.target.value.toLowerCase().split(/\s+/);
    for (const li of rows) li.hidden = !words.every((w) => (li.textContent + li.dataset.find).toLowerCase().includes(w));
    for (const group of index.querySelectorAll('section, .label')) group.hidden = !group.querySelector('li[data-find]:not([hidden])');
    const n = rows.filter((li) => !li.hidden).length;
    $('#none').hidden = n > 0;
    $('#count').textContent = e.target.value ? `${n} of ${total}` : total;
  };

  const stage = $('.stage');
  if (stage) driveStick(stage);

  // The flasher shows the version it installs. A site with no release has no manifest, and says so.
  const flasher = $('#flash');
  if (flasher) {
    fetch('firmware/manifest.json')
      .then((r) => (r.ok ? r.json() : Promise.reject()))
      .then((m) => { flasher.querySelector('.fw-version').textContent = m.version; })
      .catch(() => { flasher.textContent = 'No release is published yet.'; });
  }

  // A screen opens at the largest whole scale, three at most, that leaves room
  // for the dialog's own padding, caption and button.
  const zoom = $('#zoom');
  for (const shot of document.querySelectorAll('.shot')) {
    shot.onclick = () => {
      const img = shot.firstElementChild, big = zoom.querySelector('img');
      const w = Number(img.getAttribute('width')), h = Number(img.getAttribute('height'));
      const k = Math.max(1, Math.min(3, Math.floor(Math.min((innerWidth * 0.96 - 40) / w, (innerHeight - 190) / h))));
      big.src = img.src; big.alt = img.alt; big.width = w * k; big.height = h * k;
      zoom.querySelector('figcaption').textContent = img.alt;
      zoom.showModal();
    };
  }
  if (!('closedBy' in HTMLDialogElement.prototype)) zoom.onclick = (e) => { if (e.target === zoom) zoom.close(); };
}
