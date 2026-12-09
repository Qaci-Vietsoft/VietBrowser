#!/usr/bin/env python3
"""Draw VietBrowser's placeholder logo set (task 2.2).

DEVELOPMENT PLACEHOLDER: a white "V" on a teal rounded square. It stands in
for the real logo, which the owner supplies; replace the files under
fork/branding/overrides with the real artwork at the same paths and sizes, or
change this script and run it again.

Writes every file listed in ICONS under fork/branding/overrides/, at the
size and in the format of the Chromium file it replaces. Needs Pillow
(python3-pil). The output is committed, so builds do not need Pillow.

Not drawn, so still Chromium's until the macOS build (task 7.2): the macOS
icon sources (mac/app.icns, mac/Assets.car, mac/AppIcon.icon), which need
Apple's tools.

Usage: make_placeholder_icons.py [--out DIR]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parents[2]
TEAL = (15, 118, 110, 255)
WHITE = (255, 255, 255, 255)
BLACK = (0, 0, 0, 255)
# The mark on a 256 grid: rounded square, then a "V".
SQUARE = (8, 8, 248, 248)
RADIUS = 56
V_SHAPE = [(64, 64), (100, 64), (128, 150), (156, 64), (192, 64), (146, 196), (110, 196)]
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

THEME = "chrome/app/theme/vietbrowser"
P100 = "chrome/app/theme/default_100_percent/vietbrowser"
P200 = "chrome/app/theme/default_200_percent/vietbrowser"
ICONS_DIR = "components/vector_icons/vietbrowser"

# (path under overrides, kind, size)
ICONS: list[tuple[str, str, tuple[int, int]]] = [
    *[(f"{THEME}/product_logo_{s}.png", "logo", (s, s)) for s in (16, 24, 48, 64, 128, 256)],
    (f"{THEME}/product_logo_22_mono.png", "mono", (22, 22)),
    *[(f"{THEME}/linux/product_logo_{s}.png", "logo", (s, s)) for s in (24, 48, 64, 128, 256)],
    (f"{THEME}/linux/product_logo_32.xpm", "xpm", (32, 32)),
    (f"{THEME}/product_logo.svg", "svg", (256, 256)),
    (f"{THEME}/product_logo_animation.svg", "svg", (256, 256)),
    *[(f"{THEME}/win/{n}.ico", "ico", (256, 256))
      for n in ("chromium", "chromium_doc", "chromium_pdf", "app_list")],
    (f"{THEME}/win/tiles/Logo.png", "tile", (600, 600)),
    (f"{THEME}/win/tiles/SmallLogo.png", "tile", (176, 176)),
    *[(f"{THEME}/mac/Assets.xcassets/AppIcon.appiconset/appicon_{s}.png", "logo", (s, s))
      for s in (16, 32, 64, 128, 256, 512, 1024)],
    (f"{THEME}/mac/Assets.xcassets/Icon.iconset/icon_256x256.png", "logo", (256, 256)),
    (f"{THEME}/mac/Assets.xcassets/Icon.iconset/icon_256x256@2x.png", "logo", (512, 512)),
    *[(f"{P100}/{n}.png", "logo", (s, s))
      for n, s in (("product_logo_16", 16), ("product_logo_32", 32),
                   ("linux/product_logo_16", 16), ("linux/product_logo_32", 32))],
    (f"{P100}/product_logo_name_22.png", "name", (97, 22)),
    (f"{P100}/product_logo_name_22_white.png", "name_white", (97, 22)),
    (f"{P200}/product_logo_16.png", "logo", (32, 32)),
    (f"{P200}/product_logo_32.png", "logo", (64, 64)),
    (f"{P200}/product_logo_name_22.png", "name", (194, 44)),
    (f"{P200}/product_logo_name_22_white.png", "name_white", (194, 44)),
    (f"{ICONS_DIR}/product.icon", "vector", (24, 24)),
    (f"{ICONS_DIR}/product_refresh.icon", "vector", (24, 24)),
]


def mark(size: int, mono: bool = False) -> Image.Image:
    """The mark drawn at 4x and scaled down, for smooth edges at every size."""
    scale = size * 4 / 256
    big = Image.new("RGBA", (size * 4, size * 4), (0, 0, 0, 0))
    draw = ImageDraw.Draw(big)
    pts = [(x * scale, y * scale) for x, y in V_SHAPE]
    if mono:
        draw.polygon(pts, fill=BLACK)
    else:
        draw.rounded_rectangle([c * scale for c in SQUARE], radius=RADIUS * scale, fill=TEAL)
        draw.polygon(pts, fill=WHITE)
    return big.resize((size, size), Image.LANCZOS)


def tile(size: tuple[int, int]) -> Image.Image:
    image = Image.new("RGBA", size, (0, 0, 0, 0))
    inner = int(size[0] * 0.6)
    image.alpha_composite(mark(inner), ((size[0] - inner) // 2, (size[1] - inner) // 2))
    return image


def name_logo(size: tuple[int, int], white: bool) -> Image.Image:
    w, h = size
    image = Image.new("RGBA", size, (0, 0, 0, 0))
    image.alpha_composite(mark(h), (0, 0))
    draw = ImageDraw.Draw(image)
    font_size = int(h * 0.62)
    font = ImageFont.truetype(FONT, font_size)
    while draw.textlength("VietBrowser", font=font) > w - h - h // 6 and font_size > 6:
        font_size -= 1
        font = ImageFont.truetype(FONT, font_size)
    draw.text((h + h // 8, h / 2), "VietBrowser", font=font, anchor="lm",
              fill=WHITE if white else (32, 33, 36, 255))
    return image


def svg() -> str:
    path = "M" + " L".join(f"{x} {y}" for x, y in V_SHAPE) + " Z"
    x0, y0, x1, y1 = SQUARE
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256">'
            f'<!-- VietBrowser development placeholder logo -->'
            f'<rect x="{x0}" y="{y0}" width="{x1 - x0}" height="{y1 - y0}" rx="{RADIUS}" '
            f'fill="#0f766e"/><path d="{path}" fill="#fff"/></svg>\n')


def vector_icon() -> str:
    lines = ["// VietBrowser development placeholder icon (the \"V\" of the logo).",
             "// Drawn by fork/scripts/make_placeholder_icons.py.", "",
             "CANVAS_DIMENSIONS, 24,"]
    pts = [(round(x * 24 / 256, 2), round(y * 24 / 256, 2)) for x, y in V_SHAPE]
    lines.append(f"MOVE_TO, {pts[0][0]}, {pts[0][1]},")
    lines += [f"LINE_TO, {x}, {y}," for x, y in pts[1:]]
    lines.append("CLOSE")
    return "\n".join(lines) + "\n"


def xpm(image: Image.Image) -> str:
    """A small XPM writer, one character per pixel like Chromium's own file
    (Pillow reads XPM but does not write it)."""
    rgba = image.convert("RGBA")
    opaque = [a >= 128 for a in rgba.getchannel("A").getdata()]
    palette_image = rgba.convert("RGB").quantize(colors=60)
    palette = palette_image.getpalette()
    chars = ".#abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+@"
    codes: dict[int | None, str] = {None: " "}
    rows = []
    w, h = rgba.size
    indexes = list(palette_image.getdata())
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


def render(kind: str, size: tuple[int, int], dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if kind == "logo":
        mark(size[0]).save(dest, optimize=True)
    elif kind == "mono":
        mark(size[0], mono=True).save(dest, optimize=True)
    elif kind == "tile":
        tile(size).save(dest, optimize=True)
    elif kind in ("name", "name_white"):
        name_logo(size, kind == "name_white").save(dest, optimize=True)
    elif kind == "ico":
        mark(256).save(dest, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    elif kind == "xpm":
        dest.write_text(xpm(mark(size[0])), encoding="ascii")
    elif kind == "svg":
        dest.write_text(svg(), encoding="utf-8")
    elif kind == "vector":
        dest.write_text(vector_icon(), encoding="utf-8")
    else:
        raise ValueError(kind)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=REPO / "fork" / "branding" / "overrides")
    args = parser.parse_args(argv)
    for rel, kind, size in ICONS:
        render(kind, size, args.out / rel)
    print(f"wrote {len(ICONS)} placeholder files under {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
