"""MkDocs hooks: they adapt docs/ for the site, so the pages stay plain Markdown."""
import html
import posixpath
import re
from pathlib import Path

import markdown as python_markdown
from mkdocs.exceptions import PluginError
from mkdocs.structure.files import File

SITE = Path(__file__).parent
SCREENS = SITE / "screens"
LINK = re.compile(r"(?<!!)\[([^\]]+)\]\(([^)\s]+)\)")
ROW = re.compile(r"- \[([^\]]+)\]\(([^)#\s]+\.md)\)(?::\s*(.*?))?\s*$")
LABEL = re.compile(r"([^\s\-|#<].*):\s*$")
SHOTS = re.compile(r"<p>((?:<img [^>]*screens/[^>]*/>\s*)+)</p>")
SHOT = re.compile(r'<img alt="([^"]*)" src="([^"]*screens/([^"/]+\.svg))"[^>]*/>')
HEX_COLOR = re.compile(r"#[0-9a-fA-F]{6}\Z")


def parse_index(text):
    """Reads docs/README.md, the one list of pages, into a MkDocs nav and the
    pages' blurbs. A `## ` heading opens a group. A line that ends in a colon
    labels the rows after it. A list item that links a page is a row, and the
    text after its colon is the blurb."""
    nav, blurbs, group, rows = [{"Overview": "README.md"}], {}, None, None
    for line in text.split("\n"):
        if line.startswith("## "):
            group = rows = []
            nav.append({line[3:].strip(): group})
        elif group is None:
            continue
        elif row := ROW.match(line):
            title, path, blurb = row.groups()
            rows.append({title: path})
            blurbs[path] = blurb or ""
        elif label := LABEL.match(line):
            rows = []
            group.append({label[1]: rows})
    return nav, blurbs


def github_slug(value, separator="-"):
    """The id GitHub gives a heading, so the anchors in docs/ hold on the site."""
    return re.sub(r"[^\w -]", "", value.strip().lower()).replace(" ", separator)


def leaves_docs(src_uri, target):
    """True for a link to a file the site does not have, such as a source file."""
    path = posixpath.normpath(posixpath.join(posixpath.dirname(src_uri), target.split("#")[0]))
    return path.startswith("../")


def unlink_sources(markdown, src_uri, repo_url):
    """Points links that leave docs/ at the file on GitHub."""
    def one(match):
        text, target = match.groups()
        if re.match(r"[a-z]+:|#", target) or not leaves_docs(src_uri, target):
            return match[0]
        path = posixpath.normpath(posixpath.join("docs", posixpath.dirname(src_uri), target))
        return f"[{text}]({repo_url}/blob/main/{path})"
    return LINK.sub(one, markdown)


def github_lists(markdown):
    """Rewrites list items for Python-Markdown. GitHub indents an item's lines
    to its text, and Python-Markdown wants 4 spaces. Python-Markdown also reads
    no ``` fence inside an item, so such code becomes an indented block.
    ponytail: one level of lists. Code in a nested list fails test_site.py."""
    out = []
    width, blank_in_item, fence = 0, False, ""    # width: indent of the item's text, 0 outside
    for line in markdown.split("\n"):
        item = re.match(r"(?:[-*]|\d+\.) +", line)
        inside = width and line.startswith(" " * width)
        if fence:
            closing = line.strip() == "```"
            if fence == "top":
                out.append(line)
            elif closing:
                out.append("")
            else:
                out.append(" " * 8 + line.removeprefix(" " * width) if line.strip() else "")
            if closing:
                fence = ""
        elif line.startswith("```"):
            width, fence = 0, "top"
            out.append(line)
        elif inside and line[width:].startswith("```"):
            fence = "item"
            if out[-1]:
                out.append("")
        elif inside:
            out.append("    " + line[width:])
        elif item:
            if width and blank_in_item and out[-1]:
                out.append("")
            width, blank_in_item = len(item[0]), False
            out.append(line)
        else:
            if line and out and not out[-1]:
                width = 0
            blank_in_item = blank_in_item or not line
            out.append(line)
    return "\n".join(out)


def screen_size(name):
    """The panel size of a screen in site/screens/, or None when there is none."""
    path = SCREENS / name
    if not path.is_file():
        return None
    box = re.search(r'viewBox="0 0 (\d+) (\d+)"', path.read_text(encoding="utf-8"))
    return int(box[1]), int(box[2])


def shots(html, size=screen_size):
    """Makes a strip of framed screens of a paragraph that holds only screens.
    The alt text is the caption, and a press opens the screen large."""
    def figure(match):
        alt, src, name = match.groups()
        found = size(name)
        box = f' width="{found[0]}" height="{found[1]}"' if found else ""
        return (f'<figure><button class="shot" aria-label="Enlarge: {alt}">'
                f'<img alt="{alt}" src="{src}"{box}></button><figcaption>{alt}</figcaption></figure>')
    return SHOTS.sub(lambda strip: f'<div class="shots">{SHOT.sub(figure, strip[1])}</div>', html)


def intro(readme):
    """The README's opening as HTML: what stands before its first `## ` heading,
    without the text-block mark. The home page shows it."""
    top = re.sub(r"```.*?```", "", readme.split("\n## ")[0], flags=re.S)
    return python_markdown.markdown(github_lists(top.strip()))


def headings(toc):
    return " ".join(f"{item.title} {headings(item.children)}" for item in toc)


def on_config(config):
    index = Path(config.docs_dir) / "README.md"
    if not index.is_file():
        raise PluginError(f"{index} is missing. Build the site in the exported tree.")
    config.nav, config.extra["blurbs"] = parse_index(index.read_text(encoding="utf-8"))
    config.mdx_configs.setdefault("toc", {})["slugify"] = github_slug
    return config


def on_files(files, config):
    for screen in sorted(SCREENS.glob("*.svg")):
        files.append(File.generated(config, f"screens/{screen.name}", abs_src_path=str(screen)))
    assets = [
        (SITE / "theme" / "css" / "site.css", "css/site.css"),
        (SITE / "theme" / "js" / "site.js", "js/site.js"),
        (SITE / "fonts.js", "js/fonts.js"),
        (SITE / "screen.js", "js/screen.js"),
        (SITE / "theme" / "font" / "chakra_petch" / "ChakraPetch-Regular.ttf",
         "font/chakra_petch/ChakraPetch-Regular.ttf"),
        (SITE / "theme" / "font" / "chakra_petch" / "ChakraPetch-Medium.ttf",
         "font/chakra_petch/ChakraPetch-Medium.ttf"),
        (SITE / "theme" / "font" / "chakra_petch" / "OFL.txt",
         "font/chakra_petch/OFL.txt"),
    ]
    for source, destination in assets:
        files.append(File.generated(config, destination, abs_src_path=str(source)))
    return files


def on_page_markdown(markdown, page, config, files):
    page.meta["summary"] = config.extra["blurbs"].get(page.file.src_uri, "")
    if page.is_homepage:
        page.meta["intro"] = intro((SITE.parent / "README.md").read_text(encoding="utf-8"))
        page.meta["summary"] = " ".join(re.sub(r"<[^>]+>", "", page.meta["intro"].split("</p>")[0]).split())
    # The pages reach the screens through site/, where GitHub finds them.
    markdown = markdown.replace("../site/screens/", "screens/")
    return unlink_sources(github_lists(markdown), page.file.src_uri, config.repo_url)


def on_page_content(html, page, config, files):
    page.meta["find"] = headings(page.toc)
    html = shots(html)
    return html.replace("<table>", '<div class="table" tabindex="0"><table>').replace("</table>", "</table></div>")


def on_post_page(output, page, config):
    """Add the simulator assets and zoom dialog without replacing the shared shell."""
    project = config.extra.get("stickdriver", {})
    amber = project.get("amber", "#FFB300")
    if not isinstance(amber, str) or not HEX_COLOR.fullmatch(amber):
        raise PluginError("extra.stickdriver.amber must be a six-digit hexadecimal color.")

    def relative(asset):
        return html.escape(posixpath.relpath(asset, posixpath.dirname(page.url) or "."), quote=True)

    head = (
        f'<link rel="stylesheet" href="{relative("css/site.css")}">'
        f'<style>:root{{--sd-amber:{html.escape(amber)};}}</style>'
    )
    output = output.replace("</head>", f"{head}</head>", 1)
    flash_link = (
        f'<a class="quiet-button flash-link" href="{relative("index.html")}#flash">Flash</a>'
    )
    output = output.replace('<button id="search-open"', f'{flash_link}<button id="search-open"', 1)

    dialog = (
        '<dialog id="zoom" closedby="any" aria-label="The screen, enlarged">'
        '<form method="dialog"><button>Close</button></form>'
        '<figure><img alt=""><figcaption></figcaption></figure></dialog>'
    )
    scripts = "".join(
        f'<script defer src="{relative(f"js/{name}")}"></script>'
        for name in ("fonts.js", "screen.js", "site.js")
    )
    return output.replace("</body>", f"{dialog}{scripts}</body>", 1)
