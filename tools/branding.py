"""Eventide branding overlay.

Applied by `./eventide brand` on top of the patched Chromium tree. Branding is
generated rather than stored as patches because it consists of binary icons
rendered from one SVG plus simple, mechanical text substitutions that survive
Chromium upgrades far better than hand-written diffs.
"""

from __future__ import annotations

import re
import shutil
import subprocess
from pathlib import Path

PRODUCT = "Eventide"
PRODUCT_FULL = "Eventide Browser"
COMPANY = "Sololabs"

# chrome/app/theme/chromium/BRANDING keys. Keys absent upstream are skipped.
BRANDING_KEYS = {
    "COMPANY_FULLNAME": COMPANY,
    "COMPANY_SHORTNAME": COMPANY,
    "PRODUCT_FULLNAME": PRODUCT_FULL,
    "PRODUCT_SHORTNAME": PRODUCT,
    "PRODUCT_INSTALLER_FULLNAME": f"{PRODUCT_FULL} Installer",
    "PRODUCT_INSTALLER_SHORTNAME": f"{PRODUCT} Installer",
    "COPYRIGHT": "Copyright @LASTCHANGE_YEAR@ Sololabs and The Chromium "
                 "Authors. All rights reserved.",
    "MAC_BUNDLE_ID": "com.sololabs.Eventide",
}

# Grit files whose messages name the product. Only these are rewritten:
# general strings mentioning Chromium (the project) stay correct as they are.
STRING_FILES = [
    "chrome/app/chromium_strings.grd",
    "chrome/app/settings_chromium_strings.grdp",
]

# "Chromium" occurrences that refer to the project, not the product name.
_KEEP = re.compile(r"The Chromium Authors|Chromium ?OS|Chromium Project")
_WORD = re.compile(r"\bChromium\b")


def _rewrite_branding_file(path: Path) -> None:
    lines = []
    for line in path.read_text().splitlines():
        key = line.split("=", 1)[0]
        if key in BRANDING_KEYS:
            line = f"{key}={BRANDING_KEYS[key]}"
        lines.append(line)
    path.write_text("\n".join(lines) + "\n")


def _rewrite_strings(path: Path) -> int:
    text = path.read_text()
    count = 0

    def sub_segment(seg: str) -> str:
        nonlocal count
        new, n = _WORD.subn(PRODUCT, seg)
        count += n
        return new

    # Rewrite only between protected spans.
    out, pos = [], 0
    for m in _KEEP.finditer(text):
        out.append(sub_segment(text[pos:m.start()]))
        out.append(m.group(0))
        pos = m.end()
    out.append(sub_segment(text[pos:]))
    path.write_text("".join(out))
    return count


def render_svg(svg: Path, out: Path, size: int) -> None:
    """Render an SVG to a square PNG with rsvg-convert or ImageMagick."""
    rsvg, magick = shutil.which("rsvg-convert"), shutil.which("magick")
    if rsvg:
        cmd = [rsvg, "-w", str(size), "-h", str(size), "-o", str(out), str(svg)]
    elif magick:
        cmd = [magick, "-background", "none", "-density", "384", str(svg),
               "-resize", f"{size}x{size}", "-strip", f"PNG32:{out}"]
    else:
        raise SystemExit("rsvg-convert or ImageMagick is required for branding.")
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(cmd, check=True)


def logo_svg(repo: Path) -> Path:
    return repo / "branding" / "logo" / "eventide.svg"


def _render_icons(repo: Path, src: Path) -> int:
    size_re = re.compile(r"product_logo_(\d+)\.png$")
    targets = [p for p in (src / "chrome" / "app" / "theme").rglob("product_logo_*.png")
               if "chromium" in p.parts and size_re.search(p.name)]
    for t in targets:
        render_svg(logo_svg(repo), t, int(size_re.search(t.name).group(1)))
    return len(targets)


def apply(repo: Path, src: Path, version: str) -> None:
    branding = src / "chrome" / "app" / "theme" / "chromium" / "BRANDING"
    if not branding.exists():
        raise SystemExit(f"Upstream BRANDING file moved: {branding}")
    _rewrite_branding_file(branding)
    print("  BRANDING rewritten")

    for rel in STRING_FILES:
        f = src / rel
        if f.exists():
            print(f"  {rel}: {_rewrite_strings(f)} product-name replacements")
        else:
            print(f"  {rel}: not found upstream, skipped")

    print(f"  rendered {_render_icons(repo, src)} icons from eventide.svg")


if __name__ == "__main__":
    # Used by the installer build: branding.py render <out.png> <size>
    import sys
    if len(sys.argv) == 4 and sys.argv[1] == "render":
        render_svg(logo_svg(Path(__file__).resolve().parent.parent),
                   Path(sys.argv[2]), int(sys.argv[3]))
    else:
        raise SystemExit("usage: branding.py render <out.png> <size>")
