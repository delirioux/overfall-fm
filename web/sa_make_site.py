#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make Overfall FM's site (GitHub Pages, .github/workflows/firmware.yml):

  index.html                  the start page: the logo, Install, Try, Source
  install/index.html          web/overfall-fm_installer.html, self-contained (fm1pkg.js and fm1ota.js inlined, as
                              Felucca's web/make_site.py does for its installer)
  firmware/overfall-fm-X.Y-VER.fwsc  the package (+ LICENSE, LICENSING.md, LICENSES/: it holds JieLi SDK files under
                              Apache-2.0, see LICENSING.md)
  try/                        the browser build (build/sa_emu, web/emu/sa_build.sh), when it was built
  overfall-fm-logo.png

  web/sa_make_site.py build/felucca.fwsc VERSION OUT_DIR
  web/sa_make_site.py --waiting OUT_DIR       the start page before the first release: it points to dev/

The workflow makes dev's test build in OUT_DIR/dev first, then main's release in OUT_DIR, whose start page then
links the test build; with no release yet, the waiting page. Each try/ is that branch's own browser build:
SA_EMU_DIR names it (default build/sa_emu); SA_SITE_TRY=0 leaves try/ out.

VERSION is the build's (the commit); Overfall FM's own (X.Y) is SA_VERSION in firmware/src/sa_version.h.

The package must be one made by tools/fm1pkg_make.py (Felucca's own loader, no vendor files); its identity
(FM-1_47683735, Overfall FM's) is what the FM-1 must report after the install.
"""
import json
import os
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
BLOCKS, BLK, KEEP = 20, 0x30, 0x2F               # (from Felucca's web/make_site.py, which is no longer in this repo)


def strip_module(src):
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def product_of(raw):
    """the package identity: one marker byte after each of the first 20 blocks (fm1pkg.js productOf)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


def felucca_version():
    m = re.search(r'#define FELUCCA_VERSION "([^"]*)"', (ROOT / "firmware/src/felucca.c").read_text(encoding="utf-8"))
    return m[1] if m else "?"


def sa_version():
    if os.environ.get("SA_VERSION_OF"):            # (the other branch's package: its own version, not this checkout's)
        return os.environ["SA_VERSION_OF"]
    m = re.search(r'#define SA_VERSION "([^"]*)"', (ROOT / "firmware/src/sa_version.h").read_text(encoding="utf-8"))
    return m[1] if m else "?"


BLURB = """A live mixing groovebox for the M-VAVE FM-1, churned where the currents meet: a smaller
Overfall. Build a groove track by track, save what you hear as patterns and chain them into a song."""


def page(body, foot):
    """a start page in Overfall's colours: the logo, the blurb, body (buttons, notes), the footer"""
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Overfall FM</title><link rel="icon" href="overfall-fm-logo.png">
<style>
  :root {{ color-scheme: dark; }}
  body {{ margin: 0; background: #080D13; color: #EAF2F2; font: 16px/1.6 -apple-system, BlinkMacSystemFont, "Segoe UI",
         Arial, sans-serif; }}
  main {{ max-width: 540px; margin: 0 auto; padding: 40px 16px; text-align: center; }}
  img {{ width: 220px; height: 220px; border-radius: 10px; }}
  h1 {{ font-size: 28px; margin: 12px 0 4px; }}
  p {{ color: #8FA3AD; margin: 0 0 24px; }}
  p.t {{ color: #FF5A1F; }}
  a {{ color: #1FB8CC; }}
  .b {{ display: inline-block; margin: 6px; padding: 10px 22px; border-radius: 6px; background: #1FB8CC; color: #080D13;
        font-weight: 600; text-decoration: none; }}
  small {{ display: block; margin-top: 28px; color: #8FA3AD; }}
</style></head>
<body><main>
<img src="overfall-fm-logo.png" alt="Overfall FM">
<h1>Overfall FM</h1>
<p>{BLURB}</p>
{body}
<small>{foot} · GPL-3.0 · <a href="https://github.com/delirioux/overfall-fm">Source</a> ·
Felucca by Leo Kuroshita, Hügelton Instruments</small>
</main></body></html>
"""


def cheat(out):
    """the cheat sheet (docs/cheatsheet.html, a fragment) as a page of its own: cheatsheet/ (fmhub.json's "cheat")"""
    frag = (ROOT / "docs/cheatsheet.html").read_text(encoding="utf-8")
    d = Path(out) / "cheatsheet"
    d.mkdir(parents=True, exist_ok=True)
    (d / "index.html").write_text(
        '<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,'
        'initial-scale=1"><title>Overfall FM cheat sheet</title></head><body style="margin:0;background:#080D13;'
        'display:flex;justify-content:center"><div style="max-width:380px;width:100%;padding:28px 16px 16px">'
        + frag + "</div></body></html>\n", encoding="utf-8")


def waiting(out):
    """the start page before the first release: no package yet, the test build under dev/"""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    shutil.copy(ROOT / "docs/overfall-fm-logo.png", out / "overfall-fm-logo.png")
    cheat(out)
    dev = (out / "dev" / "index.html").exists()
    body = ('<p class="t">Not released yet: Overfall FM is being tested on the FM-1. The test build installs, and plays in the '
            'browser, from the dev branch.</p>'
            + ('<a class="b" href="dev/">The test build</a>' + ('<a class="b" href="dev/try/">Try it in the browser</a>'
                                                               if (out / "dev" / "try").exists() else "") if dev else ""))
    (out / "index.html").write_text(page(body, f"Overfall FM {sa_version()}, not yet released"), encoding="utf-8")
    print(f"site: {out}: waiting for the first release" + (", the test build under dev/" if dev else ""))


def main(pkg, build, out):
    version = f"{sa_version()} ({build})"
    test = build.startswith("dev-")                 # a build from dev: said so on both pages
    test_note = ('<p class="t">A test build from the dev branch. Overfall FM is not released yet: once a test build has run '
                 'on the FM-1, the release goes on <a href="../">the main page</a>.</p>' if test else "")
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_(9\d\d|47\d{6})", product):
        raise SystemExit(f"{pkg}: identity {product!r} is not a Felucca-built package (FM-1_9xx, FM-1_47xxxxxx)")
    if b"FELUCCA-LOADER-1" not in raw:              # Felucca's loader: never publish a package with vendor files
        raise SystemExit(f"{pkg}: no Felucca loader in it; the site ships only fm1pkg_make.py packages")
    html = (HERE / "overfall-fm_installer.html").read_text(encoding="utf-8")
    lib = strip_module((HERE / "fm1pkg.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((HERE / "fm1ota.js").read_text(encoding="utf-8"))
    name = f"overfall-fm-{sa_version()}-{re.sub(r'[^A-Za-z0-9.-]', '-', build)}.fwsc"
    meta = json.dumps({"version": version, "felucca": felucca_version(), "product": product,
                       "pkg": "../firmware/" + name})
    for mark in ("/*LIB*/", "/*META*/"):
        if html.count(mark) != 1:
            raise SystemExit(f"overfall-fm_installer.html must contain {mark} once")
    html = html.replace("/*LIB*/", lib).replace("/*META*/", meta)
    inst, fw = out / "install", out / "firmware"
    for d in (inst, fw):
        d.mkdir(parents=True, exist_ok=True)
    for old in fw.glob("overfall-fm-*.fwsc"):              # one package: the current one
        old.unlink()
    (inst / "index.html").write_text(html, encoding="utf-8")
    shutil.copy(pkg, fw / name)
    lic = ROOT / "LICENSES"
    (fw / "LICENSES").mkdir(exist_ok=True)
    names = sorted(f.name for f in lic.glob("*.txt"))
    for n in names:
        shutil.copy(lic / n, fw / "LICENSES" / n)
    (fw / "LICENSES" / "index.html").write_text(
        '<!doctype html><meta charset="utf-8"><title>Overfall FM licences</title><h1>Licence texts</h1><ul>'
        + "".join(f'<li><a href="{n}">{n}</a></li>' for n in names)
        + '</ul><p><a href="../LICENSING.md">LICENSING.md</a> · <a href="../LICENSE">LICENSE (GPL-3.0)</a></p>\n',
        encoding="utf-8")
    for doc in ("LICENSE", "LICENSING.md"):
        shutil.copy(ROOT / doc, fw / doc)
    shutil.copy(ROOT / "docs/overfall-fm-logo.png", out / "overfall-fm-logo.png")
    cheat(out)
    emu = ROOT / os.environ.get("SA_EMU_DIR", "build/sa_emu")   # (the browser build of this package's branch)
    try_link = ""
    if (emu / "overfall-fm.wasm").exists() and os.environ.get("SA_SITE_TRY") != "0":
        dst = out / "try"
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(emu, dst, ignore=shutil.ignore_patterns("obj", "shim"))
        try_link = '<a class="b" href="try/">Try it in the browser</a>'
    if not test and (out / "dev" / "index.html").exists():
        try_link += '<br><a href="dev/">The test build from the dev branch</a>'
    (out / "index.html").write_text(page(test_note + '<a class="b" href="install/">Install on the FM-1</a>' + try_link,
                                         f"Overfall FM {version}, on Felucca {felucca_version()}"), encoding="utf-8")
    print(f"site: {out}: install ({len(html)} B), firmware/{name} ({len(raw)} B, {product})"
          + (", try" if try_link else ""))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--waiting":
        waiting(sys.argv[2])
    elif len(sys.argv) == 4:
        main(*sys.argv[1:4])
    else:
        sys.exit(__doc__)
