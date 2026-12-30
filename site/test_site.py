"""Checks the hooks, then builds the site and checks the pages that come out.

Run it in the exported tree, where docs/ and README.md stand beside site/:

  pip install -r site/requirements.txt
  python site/test_site.py
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from hooks import (LINK, github_lists, github_slug, intro, leaves_docs, parse_index, shots,
                   unlink_sources)

SITE = Path(__file__).parent
DOCS = SITE.parent / "docs"
REPO = "https://github.com/dontseyit/stickdriver"
SITE_PREFIX = "/StickDriver/"

INDEX = """# StickDriver documentation

- [Not in a group](x.md)

## Tutorials

- [Get started](tutorials/first-steps.md): flash the stick.

## Reference

The stick:

- [Controls](reference/controls.md): buttons and screen.
- [LEVEL](reference/apps/level.md)
"""
nav, blurbs = parse_index(INDEX)
assert nav == [
    {"Overview": "README.md"},
    {"Tutorials": [{"Get started": "tutorials/first-steps.md"}]},
    {"Reference": [{"The stick": [{"Controls": "reference/controls.md"}, {"LEVEL": "reference/apps/level.md"}]}]},
]
assert blurbs["tutorials/first-steps.md"] == "flash the stick." and blurbs["reference/apps/level.md"] == ""

assert github_slug("Library Mode") == "library-mode"
assert github_slug("PORT.A (HY2.0-4P)") == "porta-hy20-4p"
assert github_slug("EXT_5V is off - after boot") == "ext_5v-is-off---after-boot"

SRC = "reference/apps/level.md"
assert leaves_docs(SRC, "../../../src/core/App.h") and not leaves_docs(SRC, "../controls.md#power")
assert unlink_sources("[App.h](../../../src/core/App.h)", SRC, REPO) == f"[App.h]({REPO}/blob/main/src/core/App.h)"
assert unlink_sources("[c](../controls.md#power) [m](https://m5stack.com)", SRC, REPO) == (
    "[c](../controls.md#power) [m](https://m5stack.com)")

# Lists as GitHub reads them. Python-Markdown wants 4 spaces and no fences inside.
assert github_lists("1. Run:\n\n   ```bash\n   a b\n     c\n   ```\n\n   Then.\n2. Next") == (
    "1. Run:\n\n        a b\n          c\n\n\n    Then.\n\n2. Next")
assert github_lists("- One\n  more\n- Two") == "- One\n    more\n- Two"
OUTSIDE = "- One\n\nText\n\n```c\n1. not a list\n   x\n```\n\n    code"
assert github_lists(OUTSIDE) == OUTSIDE

STRIP = '<p><img alt="A" src="../../screens/a.svg" />\n<img alt="B" src="../../screens/b.svg" /></p>'
strip = shots(STRIP, lambda name: (240, 135) if name == "a.svg" else None)
assert strip.count("<figure>") == 2 and "<p>" not in strip and "<figcaption>B</figcaption>" in strip
assert '<img alt="A" src="../../screens/a.svg" width="240" height="135">' in strip
assert '<img alt="B" src="../../screens/b.svg">' in strip
assert shots('<p>See <img alt="A" src="screens/a.svg" /></p>') == '<p>See <img alt="A" src="screens/a.svg" /></p>'

opening = intro("```text\nMARK\n```\n\nA [stick](https://m5stack.com).\n\n- One\n  - Two\n\n## Next\n\nMore.")
assert "MARK" not in opening and "More" not in opening
assert '<a href="https://m5stack.com">stick</a>' in opening and opening.count("<ul>") == 2

out = Path(tempfile.mkdtemp(prefix="stickdriver-site-"))
subprocess.run([sys.executable, "-m", "mkdocs", "build", "--strict", "-q",
                "-f", SITE / "mkdocs.yml", "-d", out], check=True)

sources = sorted(DOCS.rglob("*.md"))
pages = sorted(out.rglob("*.html"))
content_pages = [page for page in pages if page.relative_to(out).as_posix() != "404.html"]
assert len(content_pages) == len(sources), "a page is missing or one too many was built"
for page in pages:
    for url in re.findall(r'(?:href|src)="([^"#?]+)', page.read_text(encoding="utf-8")):
        if not url.startswith(("https://", "http://", "data:")):
            if url.startswith(SITE_PREFIX):
                target = out / url[len(SITE_PREFIX):]
            else:
                assert not url.startswith("/"), f"{page}: unexpected absolute path {url}"
                target = page.parent / url
            assert target.exists(), f"{page}: no file {url}"

FENCE = re.compile(r"^ *```.*?^ *```$", re.M | re.S)
for source in sources:
    name = source.relative_to(DOCS)
    text = source.read_text(encoding="utf-8")
    # On the site these are links to GitHub, which MkDocs does not check.
    for _, target in LINK.findall(FENCE.sub("", text)):
        if not re.match(r"[a-z]+:|#", target) and leaves_docs(str(name), target):
            assert (source.parent / target.split("#")[0]).exists(), f"{name}: no file {target}"
    if source == DOCS / "README.md":
        continue
    article = re.search(r"<article(?:\s[^>]*)?>(.*?)</article>", (out / name).with_suffix(".html").read_text(encoding="utf-8"), re.S)[1]
    assert article.count("<pre>") == len(FENCE.findall(text)), f"{name}: a code block is lost"
    items = re.findall(r"^ *(?:[-*]|\d+\.) ", FENCE.sub("", text), re.M)
    assert article.count("<li>") == len(items), f"{name}: a list item is lost"

home = (out / "index.html").read_text(encoding="utf-8")
level = (out / "reference/apps/level.html").read_text(encoding="utf-8")
assert 'class="stage"' in home and 'data-btn="A"' in home and 'data-btn="B"' in home, "the stick is gone"
assert 'id="flash"' in home, "the docs link the flasher as #flash"
assert 'class="quiet-button flash-link" href="index.html#flash"' in home, "the site-wide flash link is missing"
assert 'id="reference"' in home and 'id="tutorials"' in home, "README group links need matching home anchors"
assert "Use the stick" in home and "Build on the framework" in home, "audience paths are missing"
assert "--sd-amber:#FFB300" in home, "the configured project amber is missing"
assert 'href="../../index.html#flash"' in level, "the site-wide flash link is missing"
assert 'aria-current="page"' in level and '<div class="shots">' in level
on_this_page = level.split('<aside class="page-toc"', 1)[1].split("</aside>", 1)[0]
assert '<a href="#screens">Screens</a>' in on_this_page, "On this page does not link the headings"
assert f'href="{REPO}/blob/main/src/core/App.h"' in (out / "reference/app.html").read_text(encoding="utf-8")
for url in re.findall(r"url\(([^)]+)\)", (out / "css/site.css").read_text(encoding="utf-8")):
    assert (out / "css" / url).exists(), f"site.css: no file {url}"
print(f"site: ok, {len(pages)} pages")
