// The helpers the docs pages share. A plain script with no DOM in it, so Node
// can test it: tools/test_site_docs.mjs.

const DOC_KINDS = ['tutorials', 'how-to', 'reference', 'explanation'];

/**
 * Parses docs/README.md, the one list of pages. A `## ` heading opens a group.
 * A paragraph that ends in a colon labels the rows after it. A list item that
 * links a Markdown file is a page, and the text after its colon is the blurb.
 * `pages` holds every page in reading order.
 */
function parseIndex(md) {
  const groups = [];
  const pages = [];
  let group = null;
  for (const line of md.split('\n')) {
    const head = line.match(/^## +(.+?)\s*$/);
    if (head) {
      group = { title: head[1], rows: [] };
      groups.push(group);
      continue;
    }
    if (!group) continue;
    const item = line.match(/^- \[([^\]]+)\]\(([^)#\s]+)\.md\)(?::\s*(.*?))?\s*$/);
    if (item) {
      const route = item[2];
      const page = {
        title: item[1],
        route,
        blurb: item[3] || '',
        kind: DOC_KINDS.find((k) => route.startsWith(`${k}/`)) || 'project',
        app: route.startsWith('reference/apps/') ? route.slice('reference/apps/'.length) : null,
      };
      group.rows.push(page);
      pages.push(page);
      continue;
    }
    const label = line.match(/^([^\s\-|#<].*):\s*$/);
    if (label) group.rows.push({ label: label[1] });
  }
  return { groups, pages };
}

/** Returns the id GitHub gives a heading with this text. */
function slugify(heading) {
  return heading.trim().toLowerCase().replace(/[^\p{L}\p{N} _-]/gu, '').replace(/ /g, '-');
}

/**
 * Returns the route a `?p=` value names, or `README`, the list of pages, for
 * an empty or refused one. A route is path segments of letters, digits and
 * hyphens, so a value with `..`, a scheme or an empty segment is refused.
 */
function routeOf(p) {
  return p && /^[a-z0-9][a-z0-9-]*(\/[a-z0-9][a-z0-9-]*)*$/i.test(p) ? p : 'README';
}

/**
 * Rewrites a link or an image address found in the Markdown file `file`, which
 * is a path in the repository such as `docs/reference/app.md` or `README.md`.
 * The path is resolved against the file's own place first, or against the
 * repository root when it starts with a slash. A page under docs/ becomes a
 * route. Any other file under docs/ is served from there, since the site ships
 * that folder. A file under site/ loses that prefix, and any other file opens
 * on GitHub. An address on this site itself, `site`, becomes a relative one.
 */
function resolveLink(file, href, repo, site = '') {
  if (site && href.startsWith(site)) return `./${href.slice(site.length)}`;
  if (href.startsWith('#') || /^[a-z][a-z0-9+.-]*:/i.test(href)) return href;
  const [path, hash] = href.split('#');
  const parts = path.startsWith('/') ? [] : file.split('/').slice(0, -1);
  for (const seg of path.split('/')) {
    if (seg === '..') parts.pop();
    else if (seg && seg !== '.') parts.push(seg);
  }
  const target = parts.join('/');
  const tail = hash ? `#${hash}` : '';
  if (target.startsWith('docs/')) return (target.endsWith('.md') ? `?p=${target.slice(5, -3)}` : target) + tail;
  if (target.startsWith('site/')) return target.slice(5) + tail;
  return `${repo}/blob/main/${target}${tail}`;
}

/** Says whether a page passes the index filter. An empty query passes all. */
function matches(page, groupTitle, query) {
  const q = query.trim().toLowerCase();
  return !q || `${page.title} ${page.blurb} ${groupTitle}`.toLowerCase().includes(q);
}
