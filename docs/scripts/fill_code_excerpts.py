#!/usr/bin/env python3
"""Fill the <pre class="src" data-file=... data-lines=...> blocks of a docs page from the afterburner source tree.

Usage: python3 docs/scripts/fill_code_excerpts.py [page] [repository root]
Each block gets the named lines with their line numbers and, after it, a link to the same lines at COMMIT.
Running it again replaces the blocks, so the excerpts cannot drift from the source.

The page text names line numbers of COMMIT. Run this on a checkout of that commit. When the page is moved to newer
code, update COMMIT and the data-lines ranges and line numbers in the page together."""
import html, re, sys, textwrap
from pathlib import Path

COMMIT = "be8b50db42c53b8f9967bccc06f0ce379ea02c57"   # head of eic/afterburner pull request #42
here = Path(__file__).resolve().parent
page = Path(sys.argv[1]) if len(sys.argv) > 1 else here.parent / "src" / "fragments" / "line-by-line.html"
tree = Path(sys.argv[2]) if len(sys.argv) > 2 else here.parent.parent
text = page.read_text()

def block(m):
    rel, spec = m.group(1), m.group(2)
    src = (tree / rel).read_text().splitlines()
    out, links = [], []
    for k, part in enumerate(spec.split(",")):
        a, b = (int(x) for x in (part.split("-") + [part])[:2])
        lines = textwrap.dedent("\n".join(src[a - 1:b])).split("\n")
        if k:
            out.append('<span class="ln"></span><span class="gap">...</span>')
        out += [f'<span class="ln">{a + i}</span>{html.escape(l)}' for i, l in enumerate(lines)]
        links.append(f'<a href="https://github.com/eic/afterburner/blob/{COMMIT}/{rel}#L{a}-L{b}">{a}-{b}</a>' if a != b
                     else f'<a href="https://github.com/eic/afterburner/blob/{COMMIT}/{rel}#L{a}">{a}</a>')
    name = rel.split("/")[-1]
    return (f'<pre class="src" data-file="{rel}" data-lines="{spec}"><code>' + "\n".join(out) + "</code></pre>\n"
            f'<p class="srclink"><code>{name}</code> lines {", ".join(links)}</p>')

pat = re.compile(r'<pre class="src" data-file="([^"]+)" data-lines="([^"]+)"><code>.*?</code></pre>(?:\n<p class="srclink">.*?</p>)?', re.S)
new, n = pat.subn(block, text)
page.write_text(new)
print(f"{page.name}: {n} excerpts filled from {tree}")
