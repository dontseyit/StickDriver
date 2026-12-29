#!/usr/bin/env node
// Tests site/docs-core.js, the helpers the site's page uses, and then checks
// every link in docs/ and in the README. Run it from the repository root:
//
//   node tools/test_site_docs.mjs
import assert from 'node:assert/strict';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

// docs-core.js is a plain script, as the browser loads it. Its functions
// become globals here.
vm.runInThisContext(readFileSync(new URL('../site/docs-core.js', import.meta.url), 'utf8'));

const INDEX = `# StickDriver documentation

## Tutorials

- [Get started](tutorials/first-steps.md): flash the stick.

## Reference

The stick:

- [Controls](reference/controls.md): buttons and screen.
- [LEVEL](reference/apps/level.md)

## Project

- [Roadmap](roadmap.md): what comes next.
`;

const { groups, pages } = parseIndex(INDEX);
assert.deepEqual(groups.map((g) => g.title), ['Tutorials', 'Reference', 'Project']);
assert.deepEqual(pages.map((p) => p.route),
  ['tutorials/first-steps', 'reference/controls', 'reference/apps/level', 'roadmap']);
assert.deepEqual(pages[0],
  { title: 'Get started', route: 'tutorials/first-steps', blurb: 'flash the stick.', kind: 'tutorials', app: null });
assert.equal(pages[2].blurb, '');
assert.equal(pages[2].app, 'level');
assert.equal(pages[3].kind, 'project');
assert.deepEqual(groups[1].rows[0], { label: 'The stick' });

assert.equal(slugify('Library Mode'), 'library-mode');
assert.equal(slugify('what, how and care'), 'what-how-and-care');
assert.equal(slugify('PORT.A (HY2.0-4P)'), 'porta-hy20-4p');

assert.equal(routeOf(null), 'README');
assert.equal(routeOf('reference/apps/level'), 'reference/apps/level');
assert.equal(routeOf('../../x'), 'README');
assert.equal(routeOf('https://example.com/x'), 'README');
assert.equal(routeOf('reference//x'), 'README');

const R = 'https://github.com/dontseyit/stickdriver';
const S = 'https://dontseyit.github.io/stickdriver/';
const from = 'docs/reference/apps/level.md';
assert.equal(resolveLink(from, 'system.md#library-mode', R), '?p=reference/apps/system#library-mode');
assert.equal(resolveLink(from, '../../how-to/calibrate-the-level.md', R), '?p=how-to/calibrate-the-level');
assert.equal(resolveLink(from, '../../README.md#reference', R), '?p=README#reference');
assert.equal(resolveLink(from, '#menu', R), '#menu');
assert.equal(resolveLink(from, '../../../site/screens/level.svg', R), 'screens/level.svg');
assert.equal(resolveLink('docs/reference/app.md', '../../src/core/App.h', R), R + '/blob/main/src/core/App.h');
assert.equal(resolveLink(from, 'https://platformio.org/', R), 'https://platformio.org/');
assert.equal(resolveLink(from, 'diagram.png', R), 'docs/reference/apps/diagram.png');
assert.equal(resolveLink(from, '/docs/roadmap.md', R), '?p=roadmap');
assert.equal(resolveLink(from, '/src/main.cpp', R), R + '/blob/main/src/main.cpp');
// The overview is README.md, at the root of the repository.
assert.equal(resolveLink('README.md', 'docs/tutorials/first-steps.md', R), '?p=tutorials/first-steps');
assert.equal(resolveLink('README.md', 'site/screens/level.svg', R), 'screens/level.svg');
assert.equal(resolveLink('README.md', 'LICENSE', R), R + '/blob/main/LICENSE');
// A link to this site's own address stays on the site, in a preview too.
assert.equal(resolveLink('README.md', S + '#flash', R, S), './#flash');
assert.equal(resolveLink(from, S + '#flash', R, S), './#flash');

const page = pages[0];
assert.equal(matches(page, 'Tutorials', ''), true);
assert.equal(matches(page, 'Tutorials', 'FLASH'), true);
assert.equal(matches(page, 'Tutorials', 'tutor'), true);
assert.equal(matches(page, 'Tutorials', 'level'), false);

console.log('docs-core: ok');

// The link check: every relative link and image under docs/ points at a file
// that exists, and every #heading at a heading the target has.
const ROOT = 'docs';
if (!existsSync(ROOT)) throw new Error('no docs/ here: run this from the repository root');

/** Lists the Markdown files under `dir`, without the plans in docs/superpowers. */
function markdownFiles(dir) {
  return readdirSync(dir, { withFileTypes: true }).flatMap((e) => {
    const path = join(dir, e.name);
    if (e.isDirectory()) return e.name === 'superpowers' ? [] : markdownFiles(path);
    return e.name.endsWith('.md') ? [path] : [];
  });
}

/** Yields each line of a Markdown file that is outside a code fence, indented or not. */
function* proseLines(file) {
  let fenced = false;
  for (const [i, line] of readFileSync(file, 'utf8').split('\n').entries()) {
    if (/^\s*(```|~~~)/.test(line)) fenced = !fenced;
    else if (!fenced) yield [i + 1, line];
  }
}

const ids = new Map();
/**
 * Returns the heading ids of a Markdown file, as GitHub makes them. The first
 * level is left out: the site shows it as the page title, which has no id.
 */
function headingIds(file) {
  if (!ids.has(file)) {
    const found = new Set();
    for (const [, line] of proseLines(file)) {
      const head = line.match(/^#{2,6}\s+(.*)$/);
      if (head) found.add(slugify(head[1].replace(/`/g, '').replace(/\[([^\]]*)\]\([^)]*\)/g, '$1')));
    }
    ids.set(file, found);
  }
  return ids.get(file);
}

const files = markdownFiles(ROOT);
// The overview page. In the private tree the public README sits under public/,
// and its links still count from the repository root.
const HOME = ['public/README.md', 'README.md'].find((f) => existsSync(f) && existsSync(new URL('index.html', new URL('../site/', import.meta.url))));
const problems = [];
for (const file of [...files, ...(HOME ? [HOME] : [])]) {
  const here = file === HOME ? '.' : dirname(file);
  for (const [n, line] of proseLines(file)) {
    // A link may carry a title after its address: [text](page.md "title").
    for (const [, href] of line.matchAll(/!?\[[^\]]*\]\(\s*<?([^)\s>]+)>?(?:\s+"[^"]*")?\s*\)/g)) {
      if (/^[a-z][a-z0-9+.-]*:/i.test(href)) continue;
      const [path, anchor] = href.split('#');
      // A path that starts with a slash counts from the repository root.
      let target = !path ? file : path.startsWith('/') ? path.slice(1) : join(here, path);
      // In the private tree the site sits under public/.
      if (!existsSync(target) && existsSync(join('public', target))) target = join('public', target);
      if (!existsSync(target)) problems.push(`${file}:${n}: no file ${href}`);
      else if (anchor && target.endsWith('.md') && !headingIds(target).has(anchor)) {
        problems.push(`${file}:${n}: no heading #${anchor} in ${target}`);
      }
    }
  }
}

// The index is the sidebar, so it must list every page, and every line of it
// that links a page must be one parseIndex reads.
const INDEX_FILE = join(ROOT, 'README.md');
const index = existsSync(INDEX_FILE) ? parseIndex(readFileSync(INDEX_FILE, 'utf8')) : { pages: [] };
const listed = new Set(index.pages.map((p) => join(ROOT, `${p.route}.md`)));
for (const file of files) {
  if (file !== INDEX_FILE && !listed.has(file)) problems.push(`${file}: not listed in ${INDEX_FILE}`);
}
if (existsSync(INDEX_FILE)) {
  for (const [n, line] of proseLines(INDEX_FILE)) {
    const link = line.match(/^\s*[-*+] .*\]\(([^)#\s]+)\.md/);
    if (link && !index.pages.some((p) => p.route === link[1])) {
      problems.push(`${INDEX_FILE}:${n}: the index does not read this line as a page`);
    }
  }
}

// A heading's id must never equal an id of the page shell, or a link to the
// heading lands on the shell. Shell ids start with `sd-`, and no heading may.
const SITE = new URL('../site/', import.meta.url);
// `flash` is the one exception: it is the flasher's address, which the docs link.
const shellIds = ['index.html', 'site.js', 'docs.js'].flatMap((name) =>
  [...readFileSync(new URL(name, SITE), 'utf8').matchAll(/\bid="([^"$]+)"/g)].map((m) => `${name}: ${m[1]}`));
for (const entry of shellIds) {
  const id = entry.split(': ')[1];
  if (id !== 'flash' && !id.startsWith('sd-')) problems.push(`site/${entry} is a shell id without the sd- prefix`);
}
for (const file of [...files, ...(HOME ? [HOME] : [])]) {
  for (const id of headingIds(file)) {
    if (id === 'flash' || id.startsWith('sd-')) problems.push(`${file}: the heading id ${id} belongs to the page shell`);
  }
}

// The overview is the README. It must place the site's two interactive parts.
if (HOME) {
  const home = readFileSync(HOME, 'utf8');
  for (const part of ['stick', 'flasher']) {
    if (!home.includes(`<!-- site:${part} -->`)) problems.push(`${HOME}: no <!-- site:${part} --> marker`);
  }
}

if (problems.length) {
  console.error(problems.join('\n'));
  process.exit(1);
}
console.log(`links: ok, ${files.length} files`);
