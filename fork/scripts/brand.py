#!/usr/bin/env python3
"""VietBrowser's brand files, generated from the VietSoft design system
(change add-vietsoft-visual-identity, design D2 and D3).

The design source is design/vietsoft/, vendored as delivered (see its
SOURCE.md). This script writes every file made from it, and records them in
fork/branding/generated.json with the SHA-256 of each output and of each
source file it was made from. The outputs are committed, so builds never run
this script.

Commands:
  generate   Write every output and the manifest. Needs the tools in
             fork/scripts/requirements-brand.txt (CairoSVG, fontTools,
             brotli, Pillow), for example from ~/.venvs/vietbrowser-brand:
               ~/.venvs/vietbrowser-brand/bin/python fork/scripts/brand.py generate
  icons      Write only the frame icons (change add-vietbrowser-frame,
             design D1) from fork/branding/icons/manifest.json, keeping the
             other records in the manifest. Standard library only. generate
             writes them too.
  check      Compare the committed files with the manifest. Standard library
             only, and fast: it never renders. Fails, naming the file, when a
             source changed since generation, an output was edited by hand or
             is missing, a brand file is still a development placeholder, or
             the design source's SOURCE.md or a licence file is missing.
             Prints a JSON report; exits 0 only if everything matches.

It also writes the browser's default colour (vietsoft_colors.h) and the
security server's page assets (services/security-server/vbsecurity/static/:
a stylesheet from tokens.json and components/bundle.css, the fonts, the logo
and the font licence, named by their content hash and listed in assets.json),
and the new-tab page's generated resources (fork/src/vietbrowser/browser/
new_tab/resources/generated/: the token stylesheet, the fonts with their
licence, and the logos; change add-new-tab-page, design D4).

The icons reproduce design/vietsoft/assets/Apps/VietBrowser.svg without
redrawing it. Where the designer supplies a raster of the right size as
design/vietsoft/assets/Apps/VietBrowser/<size>.png, it replaces the rendered
square icon of that size. The mechanical variants (macOS margins, the
monochrome tray icon, the logo-and-name images) are listed in
design/vietsoft/SOURCE.md.

Usage: brand.py {generate,icons,check} [--root DIR]
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import platform
import re
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

REPO = Path(__file__).resolve().parents[2]

DESIGN = "design/vietsoft"
ARTWORK = f"{DESIGN}/assets/Apps/VietBrowser.svg"
SUPPLIED = f"{DESIGN}/assets/Apps/VietBrowser"
NAME_FONT = f"{DESIGN}/fonts/be-vietnam-pro-latin-700-normal.woff2"
TOKENS = f"{DESIGN}/tokens.json"
COLOURS_H = "fork/src/vietbrowser/browser/appearance/vietsoft_colors.h"
GENERATOR = "fork/scripts/brand.py"
MANIFEST = "fork/branding/generated.json"
PLACEHOLDERS = "fork/branding/placeholder-sha256.txt"
RECORDS = (f"{DESIGN}/SOURCE.md", f"{DESIGN}/licenses/OFL-be-vietnam-pro.txt",
           f"{DESIGN}/licenses/ISC-lucide.txt")

OVERRIDES = "fork/branding/overrides"
THEME = f"{OVERRIDES}/chrome/app/theme/vietbrowser"
P100 = f"{OVERRIDES}/chrome/app/theme/default_100_percent/vietbrowser"
P200 = f"{OVERRIDES}/chrome/app/theme/default_200_percent/vietbrowser"
ICONS_DIR = f"{OVERRIDES}/components/vector_icons/vietbrowser"

# The security server's page assets (design D6), served at /assets/<name>.
STATIC = "services/security-server/vbsecurity/static"
ASSETS_JSON = f"{STATIC}/assets.json"
BUNDLE = f"{DESIGN}/components/bundle.css"
OFL = f"{DESIGN}/licenses/OFL-be-vietnam-pro.txt"
PAGE_FONT_WEIGHTS = ("400", "500", "700")

# vs-heading in the light theme: the text of the logo-and-name image, and the
# colour of the monochrome tray icon (Chromium's is dark too).
HEADING = (0x1D, 0x1D, 0x1F)
NAME = "VietBrowser"
ICO_SIZES = (16, 20, 24, 32, 40, 48, 64, 256)
# Windows tiles: the share of the tile the icon covers, as in Chromium's own
# tiles (220 of 600 and 118 of 176 pixels).
TILE_SHARE = {"Logo.png": 220 / 600, "SmallLogo.png": 118 / 176}


class BrandError(Exception):
    pass


# --- Outputs ------------------------------------------------------------------


@dataclass
class Output:
    path: str                   # relative to the repository
    sources: tuple[str, ...]    # relative to the repository
    make: Callable[["Context"], bytes]


@dataclass
class Context:
    root: Path
    _cache: dict = field(default_factory=dict)

    def read(self, rel: str) -> bytes:
        return (self.root / rel).read_bytes()

    def artwork(self) -> bytes:
        return self.read(ARTWORK)


def icon_outputs() -> list[Output]:
    art = (ARTWORK, GENERATOR)
    out: list[Output] = []

    def add(path: str, make: Callable[[Context], bytes], sources=art) -> None:
        out.append(Output(path, tuple(sources), make))

    def logo(size: int):
        return lambda ctx: png(square_icon(ctx, size))

    def mac(size: int):
        return lambda ctx: png(mac_icon(ctx, size))

    for s in (16, 24, 48, 64, 128, 256):
        add(f"{THEME}/product_logo_{s}.png", logo(s))
    add(f"{THEME}/product_logo_22_mono.png", lambda ctx: png(mono_icon(ctx, 22)))
    for s in (24, 48, 64, 128, 256):
        add(f"{THEME}/linux/product_logo_{s}.png", logo(s))
    add(f"{THEME}/linux/product_logo_32.xpm", lambda ctx: xpm(square_icon(ctx, 32)).encode("ascii"))
    add(f"{THEME}/product_logo.svg", Context.artwork)
    add(f"{THEME}/product_logo_animation.svg", Context.artwork)
    for n in ("chromium", "chromium_doc", "chromium_pdf", "app_list"):
        add(f"{THEME}/win/{n}.ico", lambda ctx: ico({s: square_icon(ctx, s) for s in ICO_SIZES}))
    for name, size in (("Logo.png", 600), ("SmallLogo.png", 176)):
        add(f"{THEME}/win/tiles/{name}", (lambda n, s: lambda ctx: png(tile_icon(ctx, s, n)))(name, size))
    for s in (16, 32, 64, 128, 256, 512, 1024):
        add(f"{THEME}/mac/Assets.xcassets/AppIcon.appiconset/appicon_{s}.png", mac(s))
    add(f"{THEME}/mac/Assets.xcassets/Icon.iconset/icon_256x256.png", mac(256))
    add(f"{THEME}/mac/Assets.xcassets/Icon.iconset/icon_256x256@2x.png", mac(512))
    for name, size in (("product_logo_16", 16), ("product_logo_32", 32),
                       ("linux/product_logo_16", 16), ("linux/product_logo_32", 32)):
        add(f"{P100}/{name}.png", logo(size))
    for folder, scale in ((P100, 1), (P200, 2)):
        for white in (False, True):
            suffix = "_white" if white else ""
            add(f"{folder}/product_logo_name_22{suffix}.png",
                (lambda w, sc: lambda ctx: png(name_logo(ctx, (97 * sc, 22 * sc), w)))(white, scale),
                (ARTWORK, NAME_FONT, GENERATOR))
    add(f"{P200}/product_logo_16.png", logo(32))
    add(f"{P200}/product_logo_32.png", logo(64))
    for name in ("product", "product_refresh"):
        add(f"{ICONS_DIR}/{name}.icon", lambda ctx: vector_icon(ctx.artwork().decode("utf-8")).encode("utf-8"))
    return out


def token_value(entry: dict, theme: str) -> str:
    """A token's value in a theme; a single value is the same in both."""
    value = entry["value"]
    return value[theme] if isinstance(value, dict) else value


def token(tokens: dict, name: str, theme: str) -> str:
    for entry in tokens["color"]["tokens"]:
        if entry["name"] == name:
            return token_value(entry, theme)
    raise BrandError(f"{TOKENS} has no colour token {name}")


def colours_header(ctx: "Context") -> bytes:
    """The browser's default colour (design D4): vs-primary-strong, light.

    And the danger colour, vs-danger (the same in both themes), for the
    Health button's alert mark (add-health-center, design D6).
    """
    tokens = json.loads(ctx.read(TOKENS))
    r, g, b = parse_colour(token(tokens, "vs-primary-strong", "light"))
    dr, dg, db = parse_colour(token(tokens, "vs-danger", "light"))
    text = f"""// Generated by fork/scripts/brand.py from design/vietsoft/tokens.json.
// Do not edit: run brand.py generate instead.

#ifndef VIETBROWSER_BROWSER_APPEARANCE_VIETSOFT_COLORS_H_
#define VIETBROWSER_BROWSER_APPEARANCE_VIETSOFT_COLORS_H_

#include "third_party/skia/include/core/SkColor.h"

namespace vietbrowser {{

// VietSoft indigo, the token vs-primary-strong in the light theme: the
// browser's default colour (add-vietsoft-visual-identity, design D4).
inline constexpr SkColor kVietSoftIndigo = SkColorSetRGB(0x{r:02X}, 0x{g:02X}, 0x{b:02X});

// VietSoft red, the token vs-danger, the same in both themes: the dot on a
// notification icon, here the Health button's alert mark
// (add-health-center, design D6).
inline constexpr SkColor kVietSoftDanger = SkColorSetRGB(0x{dr:02X}, 0x{dg:02X}, 0x{db:02X});

}}  // namespace vietbrowser

#endif  // VIETBROWSER_BROWSER_APPEARANCE_VIETSOFT_COLORS_H_
"""
    return text.encode("utf-8")


def colour_outputs() -> list[Output]:
    return [Output(COLOURS_H, (TOKENS, GENERATOR), colours_header)]


def all_outputs(root: Path = REPO) -> list[Output]:
    return (icon_outputs() + colour_outputs() + static_outputs(root) + new_tab_outputs(root)
            + frame_icon_outputs(root))


# --- The security server's page assets (design D6) --------------------------

# The rules of components/bundle.css that the pages use, by selector. The
# rules are copied unchanged; brand.py fails if the pack drops one. Rules for
# the pack's data-theme switch are left out: the pages follow the system's
# light or dark setting (see DARK_MODE_RULES).
BUNDLE_RULES = (
    "*, *::before, *::after",
    "body",
    "h1, h2, h3",
    "h1",
    "h2",
    "h3",
    "p",
    "a",
    "a:hover",
    "img, svg",
    "code",
    ":focus-visible",
    ".muted",
    ".topbar",
    ".topbar .brand",
    ".brand-logo",
    "main",
    "main > .card",
    ".card",
    ".card > h1:first-child, .card > h2:first-child",
    "button, .btn, a.button",
    "button",
    "button:hover, .btn:hover, a.button:hover",
    "button:active, .btn:active, a.button:active",
    "label",
    "input[type=email], input[type=password], input[type=text], input[type=tel], "
    "input[type=number], input[type=url], input[type=date], input[type=search], "
    "input[type=datetime-local], select, textarea",
    "textarea",
    "input:hover, select:hover, textarea:hover",
    ".msg",
    ".msg.warn, .msg.warning",
    ".msg a",
)

PREVIEW_ONLY = "/* Design-system preview frame only"

# The pack's dark-theme rules for links and buttons, under the system's dark
# setting instead of data-theme=dark (the pack's own base.html does the same
# for data-theme=system).
DARK_MODE_RULES = """\
/* The pack's data-theme=dark rules for links and buttons, under the system's
   dark setting: the pages have no theme switch. */
@media (prefers-color-scheme: dark) {
  a:not([class]) { color: var(--vs-secondary); }
  button:hover, .btn:hover, a.button:hover { background: var(--vs-primary); color: #0E0C29; }
}
"""

# VietBrowser's departures from the pack, listed in design/vietsoft/SOURCE.md
# under "Reported to the pack's owner".
DEPARTURES = """\
/* VietBrowser's departures from the pack (design D6), listed in
   design/vietsoft/SOURCE.md.
   1. Text-field borders in vs-muted-fg, for 3:1 against the card: the pack's
      vs-border is 1.32:1 in light mode and 1.45:1 in dark. */
input[type=text], textarea { border-color: var(--vs-muted-fg); }
/* 2. Keyboard focus on text fields: the 3 px ring every other control has,
      instead of the pack's outline:none and a 25% tinted glow. */
input:focus-visible, textarea:focus-visible { outline: 3px solid var(--vs-ring); outline-offset: 3px; border-radius: var(--r-sm); box-shadow: none; }
"""

# Rules for VietBrowser's own page parts.
PAGE_RULES = """\
/* VietBrowser's page parts. */
.topbar .brand-logo { width: 32px; height: 32px; }
form + p { margin-top: 24px; }
.address { font-family: var(--font-mono); word-break: break-all; padding: 8px 12px; border-radius: var(--r-sm); background: var(--vs-muted); color: var(--vs-heading); }
"""


def css_rules(text: str) -> list[tuple[str, str]]:
    """The top-level rules of a stylesheet, as (prelude, body) pairs with
    whitespace collapsed; comments are dropped, at-rules come back whole."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    rules: list[tuple[str, str]] = []
    depth = 0
    start = body_start = 0
    prelude = ""
    for i, ch in enumerate(text):
        if ch == "{":
            if depth == 0:
                prelude, body_start = " ".join(text[start:i].split()), i + 1
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth < 0:
                raise BrandError("unbalanced braces in a stylesheet")
            if depth == 0:
                rules.append((prelude, " ".join(text[body_start:i].split())))
                start = i + 1
    if depth:
        raise BrandError("unbalanced braces in a stylesheet")
    return rules


def short_hash(data: bytes) -> str:
    return sha256(data)[:10]


def page_fonts(tokens: dict) -> list[dict]:
    fonts = [f for f in tokens["type"]["fonts"]
             if f["weight"] in PAGE_FONT_WEIGHTS and f["style"] == "normal"]
    if len(fonts) != 3 * len(PAGE_FONT_WEIGHTS):
        raise BrandError(f"{TOKENS}: expected 3 subsets of Be Vietnam Pro in weights "
                         f"{', '.join(PAGE_FONT_WEIGHTS)}, found {len(fonts)} files")
    return fonts


def token_css(tokens: dict, font_url: Callable[[str], str]) -> list[str]:
    """The rules every VietBrowser page shares: an @font-face per Be Vietnam
    Pro face (font_url gives the address of each file, by its name), then the
    tokens as custom properties, light by default and dark under the system's
    or browser's dark setting."""
    out: list[str] = []
    for font in page_fonts(tokens):
        name = Path(font["file"]).name
        out.append(f'@font-face {{ font-family: "{font["family"]}"; font-style: {font["style"]}; '
                   f'font-weight: {font["weight"]}; font-display: swap; '
                   f'src: url("{font_url(name)}") format("woff2"); '
                   f'unicode-range: {font["unicodeRange"]}; }}')

    light: list[str] = ["  color-scheme: light dark;"]
    dark: list[str] = []
    for group in ("color", "shadow"):
        for entry in tokens[group]["tokens"]:
            light.append(f"  --{entry['name']}: {token_value(entry, 'light')};")
            if token_value(entry, "dark") != token_value(entry, "light"):
                dark.append(f"    --{entry['name']}: {token_value(entry, 'dark')};")
    for group in ("spacing", "radius", "layout", "duration", "easing"):
        for entry in tokens[group]["tokens"]:
            light.append(f"  --{entry['name']}: {entry['value']};")
    for name, family in tokens["type"]["families"].items():
        light.append(f"  --font-{name}: {family};")
    out.append(":root {\n" + "\n".join(light) + "\n}")
    out.append("@media (prefers-color-scheme: dark) {\n  :root {\n" + "\n".join(dark) + "\n  }\n}")
    return out


def page_css(tokens: dict, bundle: str, served: dict[str, str]) -> str:
    """The pages' stylesheet: the fonts, the tokens in light and dark, the
    bundle rules the pages use, and VietBrowser's own rules."""
    out = ["/* Generated by fork/scripts/brand.py from design/vietsoft (tokens.json and",
           "   components/bundle.css). Do not edit: run brand.py generate instead.",
           "   Be Vietnam Pro: SIL Open Font License 1.1, /assets/OFL-be-vietnam-pro.txt */"]
    out += token_css(tokens, lambda name: f"/assets/{served[name]}")

    # The bundle's rules from the store's base.html, in their order, with the
    # same selectors' rules inside @media blocks (narrow screens, reduced
    # motion). The bundle's tail styles only the pack's preview frames.
    if PREVIEW_ONLY not in bundle:
        raise BrandError(f"{BUNDLE}: the preview-only section was not found; "
                         "review the bundle's layout (design D6)")
    out.append("/* From components/bundle.css, unchanged. */")
    found = set()
    for prelude, body in css_rules(bundle[:bundle.index(PREVIEW_ONLY)]):
        if prelude in BUNDLE_RULES:
            found.add(prelude)
            out.append(f"{prelude} {{ {body} }}")
        elif prelude.startswith("@media"):
            kept = [f"  {q} {{ {c} }}" for q, c in css_rules(body) if q in BUNDLE_RULES]
            if kept:
                out.append(f"{prelude} {{\n" + "\n".join(kept) + "\n}")
    for selector in BUNDLE_RULES:
        if selector not in found:
            raise BrandError(f"{BUNDLE} has no rule for {selector!r} (design D6)")
    out += [DARK_MODE_RULES.rstrip(), DEPARTURES.rstrip(), PAGE_RULES.rstrip()]
    return "\n".join(out) + "\n"


def static_outputs(root: Path = REPO) -> list[Output]:
    """The page assets, named by their content hash, and assets.json, which
    maps each asset's name to the file the server sends. The names depend on
    the content, so the sources are read here."""
    ctx = Context(root)
    tokens = json.loads(ctx.read(TOKENS))
    served: dict[str, str] = {}
    outputs: list[Output] = []

    def add(name: str, data: bytes, sources: tuple[str, ...], hashed: bool = True) -> None:
        stem, dot, ext = name.rpartition(".")
        file = f"{stem}.{short_hash(data)}.{ext}" if hashed else name
        served[name] = file
        outputs.append(Output(f"{STATIC}/{file}", sources, lambda ctx, d=data: d))

    for font in page_fonts(tokens):
        rel = f"{DESIGN}/{font['file']}"
        add(Path(rel).name, ctx.read(rel), (rel,))
    add("vietbrowser.svg", ctx.artwork(), (ARTWORK,))
    add("OFL-be-vietnam-pro.txt", ctx.read(OFL), (OFL,), hashed=False)
    css = page_css(tokens, ctx.read(BUNDLE).decode("utf-8"), served).encode("utf-8")
    add("page.css", css, (TOKENS, BUNDLE, GENERATOR))

    assets = {
        "about": "Written by fork/scripts/brand.py generate (design D6). The security server "
                 "serves only these files at /assets/<file>. Do not edit.",
        "files": dict(sorted(served.items())),
    }
    data = (json.dumps(assets, indent=2) + "\n").encode("utf-8")
    sources = tuple(sorted({src for o in outputs for src in o.sources}))
    outputs.append(Output(ASSETS_JSON, sources, lambda ctx, d=data: d))
    return outputs


# --- The new-tab page's resources (add-new-tab-page, design D4) --------------

# Served from the browser's resource pack at chrome://vietbrowser-new-tab/, so
# the names are not content-hashed.
NEW_TAB = "fork/src/vietbrowser/browser/new_tab/resources/generated"
# The logos the page shows: the browser's own, the VietSoft mark for the Store
# tile (the pack has no Store logo; design open question 2), and the apps.
NEW_TAB_LOGOS = (
    ARTWORK,
    f"{DESIGN}/assets/Logos/vietsoft-mark.svg",
    f"{DESIGN}/assets/Apps/VietMail.svg",
    f"{DESIGN}/assets/Apps/VietCalendar.svg",
    f"{DESIGN}/assets/Apps/VietWord.svg",
    f"{DESIGN}/assets/Apps/VietCell.svg",
    f"{DESIGN}/assets/Apps/VietNotion.svg",
)
# Line icons the page uses as CSS masks, coloured by a token; with the
# icons' ISC licence.
NEW_TAB_ICONS = (f"{DESIGN}/assets/Icons/search.svg",)
ISC = f"{DESIGN}/licenses/ISC-lucide.txt"


def new_tab_outputs(root: Path = REPO) -> list[Output]:
    """The new-tab page's token stylesheet, its fonts, logos and icons with
    their licences, each copied byte for byte from the design source."""
    ctx = Context(root)
    tokens = json.loads(ctx.read(TOKENS))
    outputs: list[Output] = []

    def copy(rel: str, target: str) -> None:
        outputs.append(Output(f"{NEW_TAB}/{target}", (rel,), lambda ctx, r=rel: ctx.read(r)))

    for font in page_fonts(tokens):
        rel = f"{DESIGN}/{font['file']}"
        copy(rel, f"fonts/{Path(rel).name}")
    copy(OFL, "fonts/OFL-be-vietnam-pro.txt")
    for rel in NEW_TAB_LOGOS:
        copy(rel, f"logos/{Path(rel).name}")
    for rel in NEW_TAB_ICONS:
        copy(rel, f"icons/{Path(rel).name}")
    copy(ISC, "icons/ISC-lucide.txt")

    def tokens_css(ctx: Context) -> bytes:
        out = ["/* Generated by fork/scripts/brand.py from design/vietsoft/tokens.json",
               "   (add-new-tab-page, design D4). Do not edit: run brand.py generate instead.",
               "   Be Vietnam Pro: SIL Open Font License 1.1, fonts/OFL-be-vietnam-pro.txt */"]
        out += token_css(json.loads(ctx.read(TOKENS)), lambda name: f"fonts/{name}")
        return ("\n".join(out) + "\n").encode("utf-8")

    outputs.append(Output(f"{NEW_TAB}/vietsoft_tokens.css", (TOKENS, GENERATOR), tokens_css))
    return outputs


def supplied_sources(root: Path) -> list[str]:
    folder = root / SUPPLIED
    return sorted(str(p.relative_to(root)) for p in folder.glob("*.png")) if folder.is_dir() else []


# --- Rendering (generate only) -----------------------------------------------


def _render(ctx: Context, size: int):
    """The artwork rendered at size x size, as an RGBA Pillow image."""
    key = ("render", size)
    if key not in ctx._cache:
        import cairosvg
        from PIL import Image
        data = cairosvg.svg2png(bytestring=ctx.artwork(), output_width=size, output_height=size)
        ctx._cache[key] = Image.open(io.BytesIO(data)).convert("RGBA")
    return ctx._cache[key].copy()


def square_icon(ctx: Context, size: int):
    """The artwork at full size, or the designer's raster of that size."""
    supplied = ctx.root / SUPPLIED / f"{size}.png"
    if supplied.is_file():
        from PIL import Image
        image = Image.open(supplied).convert("RGBA")
        if image.size != (size, size):
            raise BrandError(f"{supplied.relative_to(ctx.root)} is {image.size}, not {size}x{size}")
        return image
    return _render(ctx, size)


def placed(ctx: Context, canvas: int, inner: int):
    from PIL import Image
    image = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    offset = (canvas - inner) // 2
    image.alpha_composite(_render(ctx, inner), (offset, offset))
    return image


def mac_icon(ctx: Context, size: int):
    """macOS asset-catalog image. From 64 px up, the artwork sits on Apple's
    app-icon grid (824 of 1024). Smaller sizes use more of the canvas, as
    Chromium's own macOS icons do (all of 16 px, 30 of 32 px)."""
    if size <= 16:
        return square_icon(ctx, size)
    if size <= 32:
        return placed(ctx, size, size - 2)
    return placed(ctx, size, round(size * 824 / 1024))


def tile_icon(ctx: Context, size: int, name: str):
    return placed(ctx, size, round(size * TILE_SHARE[name]))


def background_colour(svg_text: str) -> tuple[int, int, int]:
    root = ET.fromstring(svg_text)
    for element in root.iter():
        if _local(element.tag) == "rect":
            return parse_colour(element.get("fill", ""))
    raise BrandError("the artwork has no background rectangle")


def mono_icon(ctx: Context, size: int):
    """Linux status-tray icon: one dark colour. The background square stays
    dark, and the lighter parts drawn on it (the globe and the cursor) are cut
    out, in proportion to how much lighter than the background they are."""
    from PIL import Image
    bg = background_colour(ctx.artwork().decode("utf-8"))

    def lum(rgb) -> float:
        r, g, b = rgb[:3]
        return (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255

    base = lum(bg)
    source = _render(ctx, size)
    out = Image.new("RGBA", source.size)
    values = []
    for r, g, b, a in pixels(source):
        lighter = 0.0 if base >= 1 else min(1.0, max(0.0, (lum((r, g, b)) - base) / (1 - base)))
        values.append((*HEADING, round(a * (1 - lighter))))
    out.putdata(values)
    return out


def _ttf_from_woff2(ctx: Context, rel: str) -> Path:
    key = ("ttf", rel)
    if key not in ctx._cache:
        from fontTools.ttLib import TTFont
        font = TTFont(io.BytesIO(ctx.read(rel)))
        font.flavor = None
        folder = Path(tempfile.mkdtemp(prefix="vb-brand-"))
        path = folder / (Path(rel).stem + ".ttf")
        font.save(path)
        ctx._cache[key] = path
    return ctx._cache[key]


def name_logo(ctx: Context, size: tuple[int, int], white: bool):
    """The icon, then "VietBrowser" in Be Vietnam Pro 700: the pack has no
    wordmark and sets the name in that font."""
    from PIL import Image, ImageDraw, ImageFont
    w, h = size
    image = Image.new("RGBA", size, (0, 0, 0, 0))
    image.alpha_composite(_render(ctx, h), (0, 0))
    draw = ImageDraw.Draw(image)
    font_path = str(_ttf_from_woff2(ctx, NAME_FONT))
    font_size = int(h * 0.62)
    font = ImageFont.truetype(font_path, font_size)
    while draw.textlength(NAME, font=font) > w - h - h // 6 and font_size > 6:
        font_size -= 1
        font = ImageFont.truetype(font_path, font_size)
    draw.text((h + h // 8, h / 2), NAME, font=font, anchor="lm",
              fill=(255, 255, 255, 255) if white else (*HEADING, 255))
    return image


def pixels(image) -> list:
    """Pixel values, without Pillow 12's deprecation warning for getdata()."""
    return list(getattr(image, "get_flattened_data", image.getdata)())


def png(image) -> bytes:
    buffer = io.BytesIO()
    image.save(buffer, format="PNG", optimize=True)
    return buffer.getvalue()


def ico(images: dict) -> bytes:
    """A Windows .ico with one separately rendered image per size: 32-bit
    bitmaps below 256 px, PNG at 256 px, as in Chromium's own .ico files.
    (Pillow's writer resamples a single image instead.)"""
    entries = []
    for size, image in sorted(images.items()):
        if size >= 256:
            data = png(image)
        else:
            rgba = image.convert("RGBA")
            w, h = rgba.size
            header = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, 0, 0, 0, 0, 0)
            rows = []
            alpha = []
            px = rgba.load()
            for y in range(h - 1, -1, -1):          # bottom-up
                row = bytearray()
                mask_bits = []
                for x in range(w):
                    r, g, b, a = px[x, y]
                    row += bytes((b, g, r, a))
                    mask_bits.append(1 if a == 0 else 0)
                rows.append(bytes(row))
                stride = ((w + 31) // 32) * 4
                mask = bytearray(stride)
                for x, bit in enumerate(mask_bits):
                    if bit:
                        mask[x // 8] |= 0x80 >> (x % 8)
                alpha.append(bytes(mask))
            data = header + b"".join(rows) + b"".join(alpha)
        entries.append((size, data))
    out = bytearray(struct.pack("<HHH", 0, 1, len(entries)))
    offset = 6 + 16 * len(entries)
    for size, data in entries:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in entries:
        out += data
    return bytes(out)


def xpm(image) -> str:
    """A small XPM writer, one character per pixel like Chromium's own file
    (Pillow reads XPM but does not write it)."""
    rgba = image.convert("RGBA")
    opaque = [a >= 128 for a in pixels(rgba.getchannel("A"))]
    palette_image = rgba.convert("RGB").quantize(colors=60)
    palette = palette_image.getpalette()
    chars = ".#abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+@"
    codes: dict[int | None, str] = {None: " "}
    rows = []
    w, h = rgba.size
    indexes = pixels(palette_image)
    for row in range(h):
        line = ""
        for col in range(w):
            i = row * w + col
            key = indexes[i] if opaque[i] else None
            if key not in codes:
                codes[key] = chars[len(codes) - 1]
            line += codes[key]
        rows.append(line)
    out = ["/* XPM */", "static char * product_logo_32_xpm[] = {",
           f'"{w} {h} {len(codes)} 1",']
    for key, code in codes.items():
        value = "None" if key is None else "#%02X%02X%02X" % tuple(palette[key * 3:key * 3 + 3])
        out.append(f'"{code}\tc {value}",')
    out += [f'"{r}"' + ("," if n < h - 1 else "") for n, r in enumerate(rows)]
    out.append("};")
    return "\n".join(out) + "\n"


# --- SVG to Chromium vector icon ----------------------------------------------

SVG_NS = "{http://www.w3.org/2000/svg}"
# Attributes the converter understands. stroke-linejoin is accepted and
# approximated: Chromium's vector icons have no join setting.
KNOWN_ATTRIBUTES = {"fill", "stroke", "stroke-width", "stroke-linejoin", "x", "y", "width",
                    "height", "rx", "ry", "cx", "cy", "r", "d", "viewBox", "xmlns", "role",
                    "aria-label"}
PATH_COMMANDS = {"M": "MOVE_TO", "m": "R_MOVE_TO", "L": "LINE_TO", "l": "R_LINE_TO",
                 "H": "H_LINE_TO", "h": "R_H_LINE_TO", "V": "V_LINE_TO", "v": "R_V_LINE_TO"}
PATH_ARGS = {"M": 2, "L": 2, "H": 1, "V": 1}
TOKEN_RE = re.compile(r"[MmLlHhVvZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?|[A-Za-z]")


def _local(tag: str) -> str:
    return tag[len(SVG_NS):] if tag.startswith(SVG_NS) else tag


def parse_colour(value: str) -> tuple[int, int, int]:
    value = value.strip()
    if re.fullmatch(r"#[0-9a-fA-F]{3}", value):
        return tuple(int(c * 2, 16) for c in value[1:])  # type: ignore[return-value]
    if re.fullmatch(r"#[0-9a-fA-F]{6}", value):
        return tuple(int(value[i:i + 2], 16) for i in (1, 3, 5))  # type: ignore[return-value]
    raise BrandError(f"unsupported colour {value!r} (only #rgb and #rrggbb)")


def _num(value: str | None, name: str, default: float | None = None) -> float:
    if value is None:
        if default is None:
            raise BrandError(f"missing attribute {name}")
        return default
    try:
        return float(value)
    except ValueError:
        raise BrandError(f"attribute {name}={value!r} is not a number") from None


def _fmt(*values: float) -> str:
    return ", ".join(f"{v:g}" for v in values)


def path_commands(d: str) -> list[str]:
    tokens = TOKEN_RE.findall(d)
    out: list[str] = []
    i = 0
    command = None
    first = True
    while i < len(tokens):
        token = tokens[i]
        if token.isalpha():
            if token in "Zz":
                out.append("CLOSE,")
                i += 1
                command = None
                continue
            if token not in PATH_COMMANDS:
                raise BrandError(f"unsupported path command {token!r}")
            command = token
            i += 1
        elif command is None:
            raise BrandError(f"path data {d!r} has a number without a command")
        count = PATH_ARGS[command.upper()]
        args = tokens[i:i + count]
        if len(args) < count or any(a.isalpha() for a in args):
            raise BrandError(f"path data {d!r} ends inside a command")
        name = PATH_COMMANDS[command]
        if first and command == "m":
            name = "MOVE_TO"   # a path's first m is absolute
        out.append(f"{name}, {_fmt(*map(float, args))},")
        first = False
        i += count
        # Further coordinate pairs after a move are implicit line-tos.
        if command in "Mm":
            command = "L" if command == "M" else "l"
    return out


def vector_icon(svg_text: str) -> str:
    """Translate the artwork into Chromium's vector-icon commands, one path
    per filled or stroked shape, each with its own colour. Refuses any SVG
    element or attribute it does not handle, so a new artwork with other
    shapes fails here instead of drawing wrong."""
    root = ET.fromstring(svg_text)
    if _local(root.tag) != "svg":
        raise BrandError("not an SVG document")
    view_box = root.get("viewBox", "").split()
    if len(view_box) != 4 or view_box[:2] != ["0", "0"] or view_box[2] != view_box[3]:
        raise BrandError(f"unsupported viewBox {root.get('viewBox')!r} (needs 0 0 N N)")
    lines = ["// Generated by fork/scripts/brand.py from design/vietsoft/assets/Apps/VietBrowser.svg.",
             "// Do not edit: run brand.py generate instead.", "",
             f"CANVAS_DIMENSIONS, {view_box[2]},"]
    paths = 0

    def emit(colour: tuple[int, int, int], shape: list[str], stroke: float | None,
             nonzero: bool) -> None:
        nonlocal paths
        if paths:
            lines.append("NEW_PATH,")
        if nonzero:
            lines.append("FILL_RULE_NONZERO,")
        lines.append("PATH_COLOR_ARGB, 0xFF, " + ", ".join(f"0x{c:02X}" for c in colour) + ",")
        if stroke is not None:
            lines.append(f"STROKE, {stroke:g},")
        lines.extend(shape)
        paths += 1

    def walk(element: ET.Element, inherited: dict[str, str]) -> None:
        tag = _local(element.tag)
        if tag not in ("svg", "g", "title", "rect", "circle", "ellipse", "path"):
            raise BrandError(f"unsupported SVG element <{tag}>")
        for attribute in element.attrib:
            if _local(attribute) not in KNOWN_ATTRIBUTES:
                raise BrandError(f"unsupported attribute {attribute!r} on <{tag}>")
        style = {**inherited, **{k: v for k, v in element.attrib.items()
                                 if k in ("fill", "stroke", "stroke-width", "stroke-linejoin")}}
        if tag in ("svg", "g"):
            for child in element:
                walk(child, style)
            return
        if tag == "title":
            return
        if tag == "rect":
            rx, ry = element.get("rx"), element.get("ry")
            if ry is not None and ry != rx:
                raise BrandError("<rect> with rx different from ry is not supported")
            shape = [f"ROUND_RECT, {_fmt(_num(element.get('x'), 'x', 0), _num(element.get('y'), 'y', 0), _num(element.get('width'), 'width'), _num(element.get('height'), 'height'), _num(rx, 'rx', 0))},"]
        elif tag == "circle":
            shape = [f"CIRCLE, {_fmt(_num(element.get('cx'), 'cx', 0), _num(element.get('cy'), 'cy', 0), _num(element.get('r'), 'r'))},"]
        elif tag == "ellipse":
            shape = [f"OVAL, {_fmt(_num(element.get('cx'), 'cx', 0), _num(element.get('cy'), 'cy', 0), _num(element.get('rx'), 'rx'), _num(element.get('ry'), 'ry'))},"]
        elif tag == "path":
            shape = path_commands(element.get("d", ""))
        else:
            raise BrandError(f"unsupported SVG element <{tag}>")
        fill = style.get("fill", "#000000")
        stroke = style.get("stroke", "none")
        if fill != "none":
            emit(parse_colour(fill), shape, None, nonzero=tag == "path")
        if stroke != "none":
            emit(parse_colour(stroke), shape, _num(style.get("stroke-width"), "stroke-width", 1), False)

    walk(root, {})
    return "\n".join(lines) + "\n"


# --- Frame icons (add-vietbrowser-frame, design D1) ---------------------------

FRAME_ICONS = "fork/branding/icons"
FRAME_MANIFEST = f"{FRAME_ICONS}/manifest.json"
FRAME_COPIES = "fork/branding/frame-icons"
FRAME_OVERLAY = "fork/src/vietbrowser/browser/frame/icons"
PACK_ICONS = f"{DESIGN}/assets/Icons"
FRAME_FIELDS = ("name", "source", "transform", "replaces", "flips_in_rtl", "origin", "licence")
FRAME_ELEMENTS = {"svg", "g", "path", "line", "polyline", "circle", "rect"}
FRAME_ATTRIBUTES = {"xmlns", "viewBox", "width", "height", "color", "fill", "stroke",
                    "stroke-width", "stroke-linecap", "stroke-linejoin", "d", "points",
                    "x1", "y1", "x2", "y2", "cx", "cy", "r", "x", "y", "rx", "ry"}
STYLE_ATTRIBUTES = ("fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin")
SVG_PATH_ARGS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7, "Z": 0}
NUMBER_RE = re.compile(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")


def frame_icon_manifest(root: Path) -> list[dict]:
    """The entries of fork/branding/icons/manifest.json, unchecked."""
    path = root / FRAME_MANIFEST
    if not path.is_file():
        return []
    return json.loads(path.read_text(encoding="utf-8")).get("icons", [])


def frame_icon_findings(root: Path) -> list[str]:
    """Problems with the icon manifest, each naming the source: a missing
    field, an empty origin or licence, a source outside the pack's icons and
    fork/branding/icons, a transform other than none or mirror, or a name or
    target used twice (spec: recorded-icon-sources).

    "replaces" may be null: VietBrowser's own icon, such as the Health
    button's (add-health-center, design D11), which replaces no Chromium
    file and is written to the overlay only."""
    findings: list[str] = []
    names: set[str] = set()
    targets: set[str] = set()
    for index, entry in enumerate(frame_icon_manifest(root)):
        source = entry.get("source") or f"{FRAME_MANIFEST} entry {index}"
        for name in FRAME_FIELDS:
            value = entry.get(name)
            if name == "replaces" and name in entry and value is None:
                continue
            if value is None or (isinstance(value, str) and not value.strip()):
                kind = "recorded origin" if name == "origin" else "recorded licence" if name == "licence" else name
                findings.append(f"{source}: no {kind} in {FRAME_MANIFEST} (icon {entry.get('name', index)!r})")
        if "source" in entry:
            folder = str(Path(entry["source"]).parent)
            if folder not in (PACK_ICONS, FRAME_ICONS) or not entry["source"].endswith(".svg"):
                findings.append(f"{source}: not an SVG in {PACK_ICONS} or {FRAME_ICONS}")
            elif not (root / entry["source"]).is_file():
                findings.append(f"{source}: source is missing")
        if entry.get("transform", "none") not in ("none", "mirror"):
            findings.append(f"{source}: transform {entry.get('transform')!r} is not none or mirror")
        if not isinstance(entry.get("flips_in_rtl", False), bool):
            findings.append(f"{source}: flips_in_rtl is not true or false")
        if entry.get("name") in names:
            findings.append(f"{source}: icon name {entry['name']!r} is used twice")
        if entry.get("replaces") is not None and entry["replaces"] in targets:
            findings.append(f"{source}: {entry['replaces']} is replaced twice")
        if entry.get("replaces") is not None and not str(entry["replaces"]).endswith(".icon"):
            findings.append(f"{source}: {entry['replaces']} is not a .icon file")
        names.add(entry.get("name"))
        if entry.get("replaces") is not None:
            targets.add(entry["replaces"])
    return findings


def _svg_path_segments(d: str) -> list[dict]:
    """SVG path data as subpaths of absolute segments:
    {"start": (x, y), "segments": [("L", x, y) | ("C", x1, y1, x2, y2, x, y) |
    ("Q", x1, y1, x, y) | ("A", rx, ry, angle, large, sweep, x, y)], "closed": bool}.
    Every command of SVG 1.1 is accepted, absolute and relative."""
    pos = 0
    subpaths: list[dict] = []
    current = None
    x = y = 0.0
    start = (0.0, 0.0)
    last_control = None   # (command letter, control point) for S and T
    command = None

    def skip() -> None:
        nonlocal pos
        while pos < len(d) and (d[pos].isspace() or d[pos] == ","):
            pos += 1

    def number() -> float:
        nonlocal pos
        skip()
        match = NUMBER_RE.match(d, pos)
        if not match:
            raise BrandError(f"path data {d!r}: number expected at {pos}")
        pos = match.end()
        return float(match.group())

    def flag() -> int:
        nonlocal pos
        skip()
        if pos >= len(d) or d[pos] not in "01":
            raise BrandError(f"path data {d!r}: arc flag expected at {pos}")
        pos += 1
        return int(d[pos - 1])

    def begin(at: tuple[float, float]) -> None:
        nonlocal current
        current = {"start": at, "segments": [], "closed": False}
        subpaths.append(current)

    while True:
        skip()
        if pos >= len(d):
            break
        if d[pos].isalpha():
            command = d[pos]
            pos += 1
            if command.upper() not in SVG_PATH_ARGS:
                raise BrandError(f"unsupported path command {command!r}")
        elif command is None:
            raise BrandError(f"path data {d!r} has a number without a command")
        upper, relative = command.upper(), command.islower()
        ox, oy = (x, y) if relative else (0.0, 0.0)
        if upper == "Z":
            if current is not None:
                current["closed"] = True
            x, y = start
            current = None
            last_control = None
            command = None
            continue
        if upper == "A":
            rx, ry, angle = number(), number(), number()
            large, sweep = flag(), flag()
            args = [rx, ry, angle, large, sweep, number() + ox, number() + oy]
        elif upper == "H":
            args = [number() + ox, y]
        elif upper == "V":
            args = [x, number() + oy]
        else:
            args = [number() + (ox if i % 2 == 0 else oy) for i in range(SVG_PATH_ARGS[upper])]
        if upper == "M":
            x, y = args
            start = (x, y)
            begin(start)
            command = "l" if relative else "L"   # further pairs are line-tos
            last_control = None
            continue
        if current is None:
            begin((x, y))
        if upper in ("L", "H", "V"):
            current["segments"].append(("L", args[0], args[1]))
            x, y = args[0], args[1]
            last_control = None
        elif upper in ("C", "S"):
            if upper == "S":
                reflected = (2 * x - last_control[1][0], 2 * y - last_control[1][1]) \
                    if last_control and last_control[0] == "C" else (x, y)
                args = [reflected[0], reflected[1]] + args
            current["segments"].append(("C", *args))
            last_control = ("C", (args[2], args[3]))
            x, y = args[4], args[5]
        elif upper in ("Q", "T"):
            if upper == "T":
                reflected = (2 * x - last_control[1][0], 2 * y - last_control[1][1]) \
                    if last_control and last_control[0] == "Q" else (x, y)
                args = [reflected[0], reflected[1]] + args
            current["segments"].append(("Q", *args))
            last_control = ("Q", (args[0], args[1]))
            x, y = args[2], args[3]
        elif upper == "A":
            current["segments"].append(("A", *args))
            x, y = args[5], args[6]
            last_control = None
    return subpaths


def _frame_shapes(element: ET.Element) -> list[dict]:
    """One SVG element as shapes: subpaths (as _svg_path_segments gives) or
    {"circle": (cx, cy, r)} or {"round_rect": (x, y, w, h, r)}."""
    tag = _local(element.tag)
    get = element.get
    if tag == "path":
        return _svg_path_segments(get("d", ""))
    if tag == "line":
        x1, y1 = _num(get("x1"), "x1", 0), _num(get("y1"), "y1", 0)
        return [{"start": (x1, y1), "segments": [("L", _num(get("x2"), "x2", 0), _num(get("y2"), "y2", 0))],
                 "closed": False}]
    if tag == "polyline":
        values = [float(v) for v in NUMBER_RE.findall(get("points", ""))]
        if len(values) < 4 or len(values) % 2:
            raise BrandError(f"<polyline points={get('points')!r}> needs two or more points")
        pairs = list(zip(values[::2], values[1::2]))
        return [{"start": pairs[0], "segments": [("L", px, py) for px, py in pairs[1:]], "closed": False}]
    if tag == "circle":
        return [{"circle": (_num(get("cx"), "cx", 0), _num(get("cy"), "cy", 0), _num(get("r"), "r"))}]
    if tag == "rect":
        rx, ry = get("rx"), get("ry")
        if rx is not None and ry is not None and rx != ry:
            raise BrandError("<rect> with rx different from ry is not supported")
        r = _num(rx if rx is not None else ry, "rx", 0)
        x, y = _num(get("x"), "x", 0), _num(get("y"), "y", 0)
        w, h = _num(get("width"), "width"), _num(get("height"), "height")
        if r:
            return [{"round_rect": (x, y, w, h, r)}]
        return [{"start": (x, y), "segments": [("L", x + w, y), ("L", x + w, y + h), ("L", x, y + h)],
                 "closed": True}]
    raise BrandError(f"unsupported SVG element <{tag}>")


def _mirror_shape(shape: dict, width: float) -> dict:
    """The shape flipped left to right on a canvas of the given width."""
    if "circle" in shape:
        cx, cy, r = shape["circle"]
        return {"circle": (width - cx, cy, r)}
    if "round_rect" in shape:
        x, y, w, h, r = shape["round_rect"]
        return {"round_rect": (width - x - w, y, w, h, r)}
    segments = []
    for segment in shape["segments"]:
        kind, values = segment[0], list(segment[1:])
        if kind == "A":
            rx, ry, angle, large, sweep, px, py = values
            segments.append(("A", rx, ry, -angle, large, 1 - sweep, width - px, py))
        else:
            segments.append((kind, *[width - v if i % 2 == 0 else v for i, v in enumerate(values)]))
    return {"start": (width - shape["start"][0], shape["start"][1]), "segments": segments,
            "closed": shape["closed"]}


def _icon_number(value: float) -> str:
    value = round(value, 4)
    return f"{value:g}" if value != 0 else "0"


def _segment_command(segment: tuple) -> str:
    kind, values = segment[0], segment[1:]
    name = {"L": "LINE_TO", "C": "CUBIC_TO", "Q": "QUADRATIC_TO", "A": "ARC_TO"}[kind]
    return f"{name}, " + ", ".join(_icon_number(v) for v in values) + ","


def _segment_end(segment: tuple) -> tuple[float, float]:
    return segment[-2], segment[-1]


def _shape_commands(shape: dict, split_joins: bool) -> list[str]:
    """Vector-icon commands for one shape. With split_joins, each segment of
    a stroked subpath becomes a subpath of its own, so that the round caps of
    neighbouring segments overlap into a round join: Chromium's icons have
    round caps but no join setting (Skia's default is a mitre join)."""
    if "circle" in shape:
        return ["CIRCLE, " + ", ".join(_icon_number(v) for v in shape["circle"]) + ","]
    if "round_rect" in shape:
        return ["ROUND_RECT, " + ", ".join(_icon_number(v) for v in shape["round_rect"]) + ","]
    segments = list(shape["segments"])
    start = shape["start"]
    if shape["closed"] and segments and _segment_end(segments[-1]) != start:
        segments.append(("L", *start))
    out: list[str] = []
    if split_joins:
        at = start
        for segment in segments:
            out.append(f"MOVE_TO, {_icon_number(at[0])}, {_icon_number(at[1])},")
            out.append(_segment_command(segment))
            at = _segment_end(segment)
        return out
    out.append(f"MOVE_TO, {_icon_number(start[0])}, {_icon_number(start[1])},")
    out += [_segment_command(segment) for segment in segments]
    if shape["closed"]:
        out.append("CLOSE,")
    return out


def frame_icon(svg_text: str, *, mirror: bool = False, flips_in_rtl: bool = False,
               header: tuple[str, ...] = ()) -> str:
    """Translate a line icon into Chromium's vector-icon format, without a
    colour, so the button's icon colour draws it. Filled shapes go into one
    path, stroked shapes into another with STROKE; a stroke must have round
    caps (the format's only cap besides square). Refuses any element or
    attribute it does not handle."""
    root = ET.fromstring(svg_text)
    if _local(root.tag) != "svg":
        raise BrandError("not an SVG document")
    view_box = root.get("viewBox", "").split()
    if len(view_box) != 4 or view_box[:2] != ["0", "0"] or view_box[2] != view_box[3]:
        raise BrandError(f"unsupported viewBox {root.get('viewBox')!r} (needs 0 0 N N)")
    size = float(view_box[2])
    fills: list[list[str]] = []
    strokes: list[list[str]] = []
    widths: set[float] = set()

    def walk(element: ET.Element, inherited: dict[str, str]) -> None:
        tag = _local(element.tag)
        if tag not in FRAME_ELEMENTS:
            raise BrandError(f"unsupported SVG element <{tag}>")
        for attribute in element.attrib:
            if _local(attribute) not in FRAME_ATTRIBUTES:
                raise BrandError(f"unsupported attribute {attribute!r} on <{tag}>")
        style = {**inherited, **{k: v for k, v in element.attrib.items() if k in STYLE_ATTRIBUTES}}
        if tag in ("svg", "g"):
            for child in element:
                walk(child, style)
            return
        shapes = _frame_shapes(element)
        if mirror:
            shapes = [_mirror_shape(shape, size) for shape in shapes]
        if style.get("fill", "black") != "none":
            fills.append([c for shape in shapes for c in _shape_commands(shape, False)])
        if style.get("stroke", "none") != "none":
            if style.get("stroke-linecap", "butt") != "round":
                raise BrandError(f"<{tag}> stroke needs stroke-linecap=\"round\" (the icon format's cap)")
            widths.add(_num(style.get("stroke-width"), "stroke-width", 1))
            split = style.get("stroke-linejoin", "miter") == "round"
            strokes.append([c for shape in shapes for c in _shape_commands(shape, split)])

    walk(root, {})
    if len(widths) > 1:
        raise BrandError(f"strokes of different widths {sorted(widths)} in one icon")
    lines = list(header) + ["", f"CANVAS_DIMENSIONS, {_icon_number(size)},"]
    if flips_in_rtl:
        lines.append("FLIPS_IN_RTL,")
    paths = 0
    if fills:
        lines.append("FILL_RULE_NONZERO,")
        lines += [c for shape in fills for c in shape]
        paths += 1
    if strokes:
        if paths:
            lines.append("NEW_PATH,")
        lines.append(f"STROKE, {_icon_number(widths.pop())},")
        lines += [c for shape in strokes for c in shape]
        paths += 1
    if not paths:
        raise BrandError("the icon draws nothing")
    return "\n".join(lines) + "\n"


def frame_icon_file(ctx: "Context", entry: dict) -> bytes:
    origin = ("(add-vietbrowser-frame, design D1)" if entry["replaces"] is not None
              else "(VietBrowser's own icon, in fork/branding/icons/manifest.json)")
    header = (f"// Generated by fork/scripts/brand.py from {entry['source']}",
              f"// {origin}. Do not edit: run brand.py generate instead.",
              f"// Origin: {entry['origin']}",
              f"// Licence: {entry['licence']}")
    return frame_icon(ctx.read(entry["source"]).decode("utf-8"), mirror=entry["transform"] == "mirror",
                      flips_in_rtl=entry["flips_in_rtl"], header=header).encode("utf-8")


def frame_overlay_name(entry: dict) -> str:
    return f"{FRAME_OVERLAY}/vietbrowser_frame_{entry['name']}.icon"


def frame_icon_outputs(root: Path = REPO) -> list[Output]:
    """Each manifest icon twice: as the Chromium file it replaces (copied by
    apply.py, listed under "copy" in branding.json), and under its own name in
    the overlay, where the browser tests read it as the expected image. An
    icon that replaces nothing is VietBrowser's own, used from the overlay
    only."""
    outputs: list[Output] = []
    for entry in frame_icon_manifest(root):
        if "replaces" not in entry or any(
                entry.get(name) in (None, "") for name in FRAME_FIELDS if name != "replaces"):
            continue   # reported by frame_icon_findings
        make = (lambda e: lambda ctx: frame_icon_file(ctx, e))(entry)
        sources = (entry["source"], FRAME_MANIFEST, GENERATOR)
        if entry["replaces"] is not None:
            outputs.append(Output(f"{FRAME_COPIES}/{entry['replaces']}", sources, make))
        outputs.append(Output(frame_overlay_name(entry), sources, make))
    return outputs


def checkout_copies(root: Path = REPO) -> list[tuple[str, str]]:
    """(generated file, path in the Chromium checkout) for every output that
    apply.py puts into the checkout: the overrides it mirrors, and the frame
    icons it copies over Chromium's files."""
    pairs: list[tuple[str, str]] = []
    for output in all_outputs(root):
        for prefix in (OVERRIDES + "/", FRAME_COPIES + "/"):
            if output.path.startswith(prefix):
                pairs.append((output.path, output.path[len(prefix):]))
    return pairs


def frame_copy_findings(root: Path) -> list[str]:
    """branding.json's "copy" list holds exactly the frame-icon copies."""
    path = root / "fork/branding/branding.json"
    if not path.is_file():
        return []
    listed = json.loads(path.read_text(encoding="utf-8")).get("copy", {})
    prefix = FRAME_COPIES[len("fork/branding/"):] + "/"
    wanted = {f"{prefix}{e['replaces']}": e["replaces"] for e in frame_icon_manifest(root) if e.get("replaces")}
    findings = [f"fork/branding/branding.json: \"copy\" lacks {s} -> {d}"
                for s, d in sorted(wanted.items()) if listed.get(s) != d]
    findings += [f"fork/branding/branding.json: \"copy\" lists {s}, which no frame icon makes"
                 for s in sorted(listed) if s.startswith(prefix) and s not in wanted]
    return findings


# --- Manifest and check -------------------------------------------------------


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def tool_versions() -> dict[str, str]:
    versions = {"python": platform.python_version(), "system": platform.system() + " " + platform.release()}
    try:
        import cairocffi
        import cairosvg
        import fontTools
        import PIL
        versions.update(cairosvg=cairosvg.__version__, libcairo=cairocffi.cairo_version_string(),
                        fonttools=fontTools.version, pillow=PIL.__version__)
    except ImportError:
        pass
    return versions


def generate(root: Path = REPO, outputs: list[Output] | None = None, merge: bool = False) -> dict:
    """Write the outputs and record them in generated.json. With merge, the
    records of other outputs already in generated.json are kept (brand.py
    icons, which regenerates only the frame icons)."""
    findings = frame_icon_findings(root)
    if findings:
        raise BrandError("the frame icons cannot be generated:\n  " + "\n  ".join(findings))
    outputs = all_outputs(root) if outputs is None else outputs
    ctx = Context(root)
    extra = supplied_sources(root)
    sources: dict[str, str] = {}
    records: dict[str, dict] = {}
    previous: dict = {}
    manifest_path = root / MANIFEST
    if merge and manifest_path.is_file():
        previous = json.loads(manifest_path.read_text(encoding="utf-8"))
        records = dict(previous.get("outputs", {}))
        for output in outputs:
            records.pop(output.path, None)
        used_elsewhere = {rel for record in records.values() for rel in record.get("sources", [])}
        sources = {rel: digest for rel, digest in previous.get("sources", {}).items() if rel in used_elsewhere}
    written = 0
    for output in outputs:
        data = output.make(ctx)
        target = root / output.path
        target.parent.mkdir(parents=True, exist_ok=True)
        if not target.is_file() or target.read_bytes() != data:
            target.write_bytes(data)
            written += 1
        used = list(output.sources) + (extra if ARTWORK in output.sources else [])
        for rel in used:
            sources.setdefault(rel, sha256(ctx.read(rel)))
        records[output.path] = {"sha256": sha256(data), "sources": sorted(used)}
    # Asset files named by an older hash, or no longer generated, would still
    # be served: remove them.
    removed = 0
    for path in unexpected_static_files(root, records):
        (root / path).unlink()
        removed += 1
    manifest = {
        "about": "Written by fork/scripts/brand.py generate; read by brand.py check and verify.py brand. "
                 "Every output's SHA-256, and the SHA-256 of each source it was made from. Do not edit.",
        # The frame icons need no image library, so brand.py icons keeps the
        # versions that made the other outputs.
        "generated_with": previous.get("generated_with", tool_versions()) if merge else tool_versions(),
        "sources": dict(sorted(sources.items())),
        "outputs": dict(sorted(records.items())),
    }
    text = json.dumps(manifest, indent=2, ensure_ascii=False) + "\n"
    old = manifest_path.read_text(encoding="utf-8") if manifest_path.is_file() else None
    if old is None or json.loads(old) != manifest:
        manifest_path.parent.mkdir(parents=True, exist_ok=True)
        manifest_path.write_text(text, encoding="utf-8")
    return {"outputs": len(records), "written": written, "removed": removed,
            "sources": len(sources)}


def unexpected_static_files(root: Path, outputs) -> list[str]:
    """Files in the folders that hold only generated files (the server's
    assets, the new-tab page's generated resources and the frame icons) that
    are not generated outputs."""
    found: list[str] = []
    for folder in (root / STATIC, root / NEW_TAB, root / FRAME_COPIES, root / FRAME_OVERLAY):
        if folder.is_dir():
            found += (str(p.relative_to(root)) for p in folder.rglob("*") if p.is_file())
    return sorted(rel for rel in found if rel not in outputs)


def placeholder_hashes(root: Path) -> set[str]:
    path = root / PLACEHOLDERS
    if not path.is_file():
        return set()
    return {line.split()[0] for line in path.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.startswith("#")}


def check(root: Path = REPO, expected: list[Output] | None = None) -> dict:
    expected = all_outputs(root) if expected is None else expected
    findings: list[str] = []
    manifest_path = root / MANIFEST
    if not manifest_path.is_file():
        return {"passed": False, "findings": [f"{MANIFEST} is missing: run brand.py generate"]}
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    recorded_outputs: dict[str, dict] = manifest.get("outputs", {})
    recorded_sources: dict[str, str] = manifest.get("sources", {})

    for rel in RECORDS:
        if not (root / rel).is_file():
            findings.append(f"{rel} is missing (design D1: the design source records its origin and licences)")
    findings += frame_icon_findings(root)
    findings += frame_copy_findings(root)

    changed = set()
    for rel, digest in recorded_sources.items():
        path = root / rel
        if not path.is_file():
            findings.append(f"{rel}: source is missing")
            changed.add(rel)
        elif sha256(path.read_bytes()) != digest:
            changed.add(rel)
    for rel in supplied_sources(root):
        if rel not in recorded_sources:
            findings.append(f"{rel}: new designer file not used yet (regenerate)")
            changed.add(rel)
    stale = sorted(path for path, record in recorded_outputs.items()
                   if changed & set(record.get("sources", [])))
    for rel in sorted(changed & set(recorded_sources)):
        findings.append(f"{rel}: changed since the brand files were generated")
    for rel in stale:
        findings.append(f"{rel}: out of date (regenerate with brand.py generate)")

    placeholders = placeholder_hashes(root)
    for output in expected:
        if output.path not in recorded_outputs:
            findings.append(f"{output.path}: not generated yet (regenerate with brand.py generate)")
    for rel, record in sorted(recorded_outputs.items()):
        path = root / rel
        if not path.is_file():
            findings.append(f"{rel}: missing")
            continue
        digest = sha256(path.read_bytes())
        if digest in placeholders:
            findings.append(f"{rel}: still the development placeholder logo")
        elif digest != record.get("sha256"):
            findings.append(f"{rel}: differs from the generated file (edited by hand?)")
    for rel in unexpected_static_files(root, recorded_outputs):
        findings.append(f"{rel}: not a generated file (regenerate, or remove it)")
    return {
        "checked_outputs": len(recorded_outputs),
        "checked_sources": len(recorded_sources),
        "generated_with": manifest.get("generated_with", {}),
        "findings": findings,
        "passed": not findings,
    }


# --- Command line -------------------------------------------------------------


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("generate", "icons", "check"))
    parser.add_argument("--root", type=Path, default=REPO, help="the repository (default: this one)")
    args = parser.parse_args(argv)
    try:
        if args.command == "generate":
            result = generate(args.root)
            print(json.dumps(result))
            return 0
        if args.command == "icons":
            result = generate(args.root, frame_icon_outputs(args.root), merge=True)
            print(json.dumps(result))
            return 0
        result = check(args.root)
    except BrandError as error:
        print(f"brand.py: {error}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, ensure_ascii=False))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
