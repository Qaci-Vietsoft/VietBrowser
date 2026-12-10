"""Tests for fork/scripts/brand.py (add-vietsoft-visual-identity, tasks 1.2,
1.3 and 4.1; add-new-tab-page, task 1.1).

Most tests need only the standard library. The ones that render the artwork
need the tools in fork/scripts/requirements-brand.txt; run them with:

  ~/.venvs/vietbrowser-brand/bin/python -m unittest fork/scripts/tests/test_brand.py

Without those tools they are reported as skipped, never as passed.
"""

from __future__ import annotations

import io
import re
import shutil
import struct
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import brand  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
FIXTURES = Path(__file__).resolve().parent / "fixtures" / "brand"

try:
    import cairosvg  # noqa: F401
    from PIL import Image
    HAVE_RENDERER = True
except ImportError:
    HAVE_RENDERER = False


def ico_entries(data: bytes) -> list[tuple[int, int, bytes]]:
    """(size, bits per pixel, image data) for each image of an .ico file."""
    reserved, kind, count = struct.unpack("<HHH", data[:6])
    assert (reserved, kind) == (0, 1), "not an icon file"
    entries = []
    for i in range(count):
        w, h, _, _, planes, bpp, length, offset = struct.unpack(
            "<BBBBHHII", data[6 + 16 * i:22 + 16 * i])
        assert w == h
        entries.append((w or 256, bpp, data[offset:offset + length]))
    return entries


class IcoTest(unittest.TestCase):
    def test_committed_ico_files_have_every_size(self):
        icos = sorted((REPO / brand.THEME / "win").glob("*.ico"))
        self.assertEqual(len(icos), 4)
        for path in icos:
            with self.subTest(path.name):
                entries = ico_entries(path.read_bytes())
                self.assertEqual([size for size, _, _ in entries], list(brand.ICO_SIZES))
                for size, bpp, image in entries:
                    self.assertEqual(bpp, 32)
                    if size == 256:
                        self.assertTrue(image.startswith(b"\x89PNG"))
                    else:
                        header = struct.unpack("<IiiHH", image[:16])
                        self.assertEqual(header, (40, size, size * 2, 1, 32))
                        stride = ((size + 31) // 32) * 4
                        self.assertEqual(len(image), 40 + size * size * 4 + stride * size)


class VectorIconTest(unittest.TestCase):
    def test_artwork_matches_recorded_fixture(self):
        svg = (REPO / brand.ARTWORK).read_text(encoding="utf-8")
        self.assertEqual(brand.vector_icon(svg), (FIXTURES / "VietBrowser.icon").read_text(encoding="utf-8"))

    def test_committed_vector_icons_are_the_converted_artwork(self):
        expected = (FIXTURES / "VietBrowser.icon").read_text(encoding="utf-8")
        for name in ("product", "product_refresh"):
            self.assertEqual((REPO / brand.ICONS_DIR / f"{name}.icon").read_text(encoding="utf-8"), expected)

    def svg(self, body: str, view_box: str = "0 0 64 64") -> str:
        return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{view_box}">{body}</svg>'

    def test_refuses_unsupported_element(self):
        with self.assertRaisesRegex(brand.BrandError, "unsupported SVG element <polygon>"):
            brand.vector_icon(self.svg('<polygon points="0,0 1,1 1,0" fill="#000"/>'))

    def test_refuses_unsupported_attribute(self):
        with self.assertRaisesRegex(brand.BrandError, "unsupported attribute 'transform'"):
            brand.vector_icon(self.svg('<circle cx="1" cy="1" r="1" fill="#000" transform="scale(2)"/>'))

    def test_refuses_curves_and_named_colours(self):
        with self.assertRaisesRegex(brand.BrandError, "unsupported path command 'C'"):
            brand.vector_icon(self.svg('<path d="M0 0C1 1 2 2 3 3" fill="#000"/>'))
        with self.assertRaisesRegex(brand.BrandError, "unsupported colour 'red'"):
            brand.vector_icon(self.svg('<circle cx="1" cy="1" r="1" fill="red"/>'))

    def test_refuses_non_square_view_box(self):
        with self.assertRaisesRegex(brand.BrandError, "unsupported viewBox"):
            brand.vector_icon(self.svg("", view_box="0 0 64 32"))

    def test_path_first_relative_move_is_absolute_and_pairs_continue_as_lines(self):
        self.assertEqual(brand.path_commands("m1 2 3 4-5 6z"),
                         ["MOVE_TO, 1, 2,", "R_LINE_TO, 3, 4,", "R_LINE_TO, -5, 6,", "CLOSE,"])

    def test_stroke_inherits_from_group(self):
        text = brand.vector_icon(self.svg(
            '<g stroke="#FFF" fill="none" stroke-width="2"><circle cx="5" cy="5" r="3"/></g>'))
        self.assertIn("PATH_COLOR_ARGB, 0xFF, 0xFF, 0xFF, 0xFF,\nSTROKE, 2,\nCIRCLE, 5, 5, 3,", text)
        self.assertNotIn("NEW_PATH", text)


@unittest.skipUnless(HAVE_RENDERER, "needs fork/scripts/requirements-brand.txt (CairoSVG, Pillow)")
class ArtworkUnchangedTest(unittest.TestCase):
    """covers: visual-identity/application-icon-from-the-design-source#artwork-unchanged"""

    def render(self, size: int):
        data = cairosvg.svg2png(bytestring=(REPO / brand.ARTWORK).read_bytes(),
                                output_width=size, output_height=size)
        return Image.open(io.BytesIO(data)).convert("RGBA")

    def assertSamePixels(self, image, reference):
        self.assertEqual(image.size, reference.size)
        self.assertEqual(brand.pixels(image), brand.pixels(reference))

    def test_square_icons_are_the_artwork(self):
        for rel, size in ((f"{brand.THEME}/product_logo_256.png", 256),
                          (f"{brand.THEME}/linux/product_logo_48.png", 48),
                          (f"{brand.P100}/product_logo_16.png", 16)):
            with self.subTest(rel):
                self.assertSamePixels(Image.open(REPO / rel).convert("RGBA"), self.render(size))

    def test_macos_icon_inner_area_is_the_artwork(self):
        image = Image.open(REPO / brand.THEME / "mac/Assets.xcassets/AppIcon.appiconset/appicon_1024.png")
        image = image.convert("RGBA")
        inner = round(1024 * 824 / 1024)
        offset = (1024 - inner) // 2
        self.assertSamePixels(image.crop((offset, offset, offset + inner, offset + inner)), self.render(inner))
        # Outside the grid square, the canvas is transparent.
        self.assertEqual(image.getpixel((offset - 1, 512))[3], 0)

    def test_svg_copies_are_the_artwork_byte_for_byte(self):
        art = (REPO / brand.ARTWORK).read_bytes()
        for name in ("product_logo.svg", "product_logo_animation.svg"):
            self.assertEqual((REPO / brand.THEME / name).read_bytes(), art)


class CheckTest(unittest.TestCase):
    """brand.py check, on a small made-up repository with two outputs made
    from one source, generated without the renderer."""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="vb-brand-test-"))
        self.addCleanup(shutil.rmtree, self.root)
        for rel in brand.RECORDS:
            self.write(rel, "record\n")
        self.write("src/art.txt", "artwork v1\n")
        self.write(brand.PLACEHOLDERS, "# test\n" + brand.sha256(b"PLACEHOLDER") + "  out/a.png\n")
        self.outputs = [
            brand.Output("out/a.png", ("src/art.txt",), lambda ctx: b"A:" + ctx.read("src/art.txt")),
            brand.Output("out/b.icon", ("src/art.txt",), lambda ctx: b"B:" + ctx.read("src/art.txt")),
        ]
        brand.generate(self.root, self.outputs)

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def check(self) -> dict:
        return brand.check(self.root, self.outputs)

    def test_matching_files_pass(self):
        result = self.check()
        self.assertEqual(result["findings"], [])
        self.assertTrue(result["passed"])
        self.assertEqual(result["checked_outputs"], 2)

    def test_placeholder_left_in_a_build(self):
        """covers: visual-identity/application-icon-from-the-design-source#placeholder-left-in-a-build"""
        (self.root / "out/a.png").write_bytes(b"PLACEHOLDER")
        result = self.check()
        self.assertFalse(result["passed"])
        self.assertIn("out/a.png: still the development placeholder logo", result["findings"])

    def test_design_source_changed_without_regenerating(self):
        """covers: visual-identity/design-source-in-the-repository#design-source-changed-without-regenerating"""
        self.write("src/art.txt", "artwork v2\n")
        result = self.check()
        self.assertFalse(result["passed"])
        self.assertIn("src/art.txt: changed since the brand files were generated", result["findings"])
        self.assertIn("out/a.png: out of date (regenerate with brand.py generate)", result["findings"])
        self.assertIn("out/b.icon: out of date (regenerate with brand.py generate)", result["findings"])
        brand.generate(self.root, self.outputs)
        self.assertTrue(self.check()["passed"])

    def test_output_edited_by_hand(self):
        (self.root / "out/b.icon").write_bytes(b"edited")
        self.assertIn("out/b.icon: differs from the generated file (edited by hand?)", self.check()["findings"])

    def test_output_missing(self):
        (self.root / "out/a.png").unlink()
        self.assertIn("out/a.png: missing", self.check()["findings"])

    def test_new_output_not_generated(self):
        self.outputs.append(brand.Output("out/c.png", ("src/art.txt",), lambda ctx: b"C"))
        self.assertIn("out/c.png: not generated yet (regenerate with brand.py generate)", self.check()["findings"])

    def test_origin_and_licences_recorded(self):
        """covers: visual-identity/design-source-in-the-repository#origin-and-licences-recorded"""
        for rel in brand.RECORDS:
            with self.subTest(rel):
                path = self.root / rel
                saved = path.read_bytes()
                path.unlink()
                result = self.check()
                self.assertFalse(result["passed"])
                self.assertTrue(any(f.startswith(f"{rel} is missing") for f in result["findings"]))
                path.write_bytes(saved)

    def test_new_designer_raster_needs_regenerating(self):
        self.outputs = [brand.Output("out/a.png", (brand.ARTWORK,), lambda ctx: b"A")]
        self.write(brand.ARTWORK, "<svg/>")
        brand.generate(self.root, self.outputs)
        self.assertTrue(self.check()["passed"])
        self.write(f"{brand.SUPPLIED}/16.png", "designer")
        self.assertIn(f"{brand.SUPPLIED}/16.png: new designer file not used yet (regenerate)",
                      self.check()["findings"])

    def test_missing_manifest(self):
        (self.root / brand.MANIFEST).unlink()
        result = self.check()
        self.assertFalse(result["passed"])
        self.assertIn("is missing: run brand.py generate", result["findings"][0])


class PageAssetsTest(unittest.TestCase):
    """The security server's page assets (task 4.1, design D6). Standard
    library only."""

    BUNDLE = """\
  /* ---------- base ---------- */
  body { margin:0; color:var(--vs-fg); }
  a { color:var(--vs-primary-strong); }
  :root[data-theme=dark] a:not([class]) { color:var(--vs-secondary); }
  @media (max-width: 640px) { .card { padding:20px; } .other { x:y; } }
  .card { background:var(--vs-card); }
/* Design-system preview frame only (not in base.html) */
  body { padding:20px; }
"""

    def test_css_rules(self):
        self.assertEqual(brand.css_rules("a{x:1}/* c { } */ @media (m) { b { y:2 } }"),
                         [("a", "x:1"), ("@media (m)", "b { y:2 }")])
        with self.assertRaises(brand.BrandError):
            brand.css_rules("a { x:1")
        with self.assertRaises(brand.BrandError):
            brand.css_rules("a { x:1 }}")

    def test_bundle_rules_come_from_base_html_only_with_their_media_rules(self):
        tokens = brand.json.loads((REPO / brand.TOKENS).read_text(encoding="utf-8"))
        served = {Path(f["file"]).name: Path(f["file"]).name for f in tokens["type"]["fonts"]}
        with unittest.mock.patch.object(brand, "BUNDLE_RULES", ("body", "a", ".card")):
            css = brand.page_css(tokens, self.BUNDLE, served)
        self.assertIn("body { margin:0; color:var(--vs-fg); }", css)
        self.assertNotIn("padding:20px; }\n", css.split("@media (max-width: 640px)")[0])
        self.assertIn("@media (max-width: 640px) {\n  .card { padding:20px; }\n}", css)
        self.assertNotIn(".other", css)
        self.assertNotIn("[data-theme", css)

    def test_bundle_without_a_listed_rule_is_refused(self):
        tokens = brand.json.loads((REPO / brand.TOKENS).read_text(encoding="utf-8"))
        served = {Path(f["file"]).name: Path(f["file"]).name for f in tokens["type"]["fonts"]}
        with unittest.mock.patch.object(brand, "BUNDLE_RULES", ("body", "label")):
            with self.assertRaisesRegex(brand.BrandError, "no rule for 'label'"):
                brand.page_css(tokens, self.BUNDLE, served)
        with self.assertRaisesRegex(brand.BrandError, "preview-only section"):
            brand.page_css(tokens, self.BUNDLE.split("/* Design-system")[0], served)

    def test_assets_are_named_by_their_content_hash(self):
        outputs = {o.path: o for o in brand.static_outputs()}
        assets = brand.json.loads(outputs[brand.ASSETS_JSON].make(None))["files"]
        self.assertEqual(len(assets), 12)
        for name, file in assets.items():
            data = outputs[f"{brand.STATIC}/{file}"].make(None)
            if name == "OFL-be-vietnam-pro.txt":
                self.assertEqual(file, name)
            else:
                self.assertIn("." + brand.sha256(data)[:10] + ".", file)

    def test_stale_asset_is_reported_then_removed_on_generate(self):
        root = Path(tempfile.mkdtemp(prefix="vb-brand-static-"))
        self.addCleanup(shutil.rmtree, root)
        for rel in brand.RECORDS + ("src/a.css",):
            (root / rel).parent.mkdir(parents=True, exist_ok=True)
            (root / rel).write_text("x\n", encoding="utf-8")
        outputs = [brand.Output(f"{brand.STATIC}/page.1.css", ("src/a.css",), lambda ctx: b"a")]
        brand.generate(root, outputs)
        stale = root / brand.STATIC / "page.0.css"
        stale.write_bytes(b"old")
        result = brand.check(root, outputs)
        self.assertEqual(result["findings"],
                         [f"{brand.STATIC}/page.0.css: not a generated file (regenerate, or remove it)"])
        self.assertEqual(brand.generate(root, outputs)["removed"], 1)
        self.assertFalse(stale.exists())
        self.assertTrue(brand.check(root, outputs)["passed"])


class NewTabAssetsTest(unittest.TestCase):
    """The new-tab page's generated resources (add-new-tab-page task 1.1,
    design D4). Standard library only."""

    def outputs(self) -> dict[str, brand.Output]:
        return {o.path: o for o in brand.new_tab_outputs()}

    def test_fonts_logos_icons_and_licences_are_byte_for_byte_copies(self):
        outputs = self.outputs()
        copies = {p: o for p, o in outputs.items() if not p.endswith(".css")}
        names = sorted(Path(p).relative_to(brand.NEW_TAB).as_posix() for p in copies)
        self.assertEqual(len([n for n in names if n.endswith(".woff2")]), 9)
        self.assertIn("fonts/OFL-be-vietnam-pro.txt", names)
        self.assertEqual([n for n in names if n.startswith("logos/")],
                         sorted(f"logos/{Path(r).name}" for r in brand.NEW_TAB_LOGOS))
        self.assertEqual([n for n in names if n.startswith("icons/")],
                         sorted(["icons/ISC-lucide.txt"] + [f"icons/{Path(r).name}" for r in brand.NEW_TAB_ICONS]))
        for path, output in copies.items():
            (source,) = output.sources
            self.assertEqual(output.make(brand.Context(REPO)), (REPO / source).read_bytes(), path)

    def test_token_stylesheet_has_nine_faces_and_the_dark_block(self):
        css = self.outputs()[f"{brand.NEW_TAB}/vietsoft_tokens.css"].make(brand.Context(REPO)).decode()
        faces = re.findall(r'@font-face \{[^}]*src: url\("fonts/([^"]+)"\)[^}]*unicode-range: [^;]+; \}', css)
        self.assertEqual(len(faces), 9)
        for name in faces:
            self.assertTrue((REPO / brand.NEW_TAB / "fonts" / name).is_file(), name)
        self.assertIn("color-scheme: light dark;", css)
        self.assertIn("@media (prefers-color-scheme: dark) {\n  :root {", css)
        tokens = brand.json.loads((REPO / brand.TOKENS).read_text(encoding="utf-8"))
        self.assertIn(f"--vs-bg: {brand.token(tokens, 'vs-bg', 'light')};", css)
        self.assertIn(f"--vs-bg: {brand.token(tokens, 'vs-bg', 'dark')};", css.split("prefers-color-scheme: dark")[1])

    def test_server_stylesheet_shares_the_token_rules(self):
        tokens = brand.json.loads((REPO / brand.TOKENS).read_text(encoding="utf-8"))
        page = brand.page_css(tokens, (REPO / brand.BUNDLE).read_text(encoding="utf-8"),
                              {Path(f["file"]).name: Path(f["file"]).name for f in tokens["type"]["fonts"]})
        shared = brand.token_css(tokens, lambda name: f"/assets/{name}")
        self.assertIn("\n".join(shared), page)

    def test_stale_new_tab_file_is_reported_then_removed_on_generate(self):
        root = Path(tempfile.mkdtemp(prefix="vb-brand-new-tab-"))
        self.addCleanup(shutil.rmtree, root)
        for rel in brand.RECORDS + ("src/a.svg",):
            (root / rel).parent.mkdir(parents=True, exist_ok=True)
            (root / rel).write_text("x\n", encoding="utf-8")
        outputs = [brand.Output(f"{brand.NEW_TAB}/logos/a.svg", ("src/a.svg",), lambda ctx: b"a")]
        brand.generate(root, outputs)
        stale = root / brand.NEW_TAB / "logos" / "old.svg"
        stale.write_bytes(b"old")
        self.assertEqual(brand.check(root, outputs)["findings"],
                         [f"{brand.NEW_TAB}/logos/old.svg: not a generated file (regenerate, or remove it)"])
        self.assertEqual(brand.generate(root, outputs)["removed"], 1)
        self.assertFalse(stale.exists())
        self.assertTrue(brand.check(root, outputs)["passed"])


def relative_luminance(hex_colour: str) -> float:
    def channel(c: int) -> float:
        c = c / 255
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    r, g, b = brand.parse_colour(hex_colour)
    return 0.2126 * channel(r) + 0.7152 * channel(g) + 0.0722 * channel(b)


def contrast_ratio(fg: str, bg: str) -> float:
    a, b = sorted((relative_luminance(fg), relative_luminance(bg)), reverse=True)
    return (a + 0.05) / (b + 0.05)


NEW_TAB_CSS = REPO / "fork/src/vietbrowser/browser/new_tab/resources/new_tab_page.css"


class NewTabContrastTest(unittest.TestCase):
    """Every colour pair new_tab_page.css uses meets WCAG 2.2 AA in light and
    dark mode (add-new-tab-page task 1.2;
    covers: new-tab-page/new-tab-page-in-vietsoft-style#contrast).
    Text needs 4.5:1; the search field's border, the search icon and the
    focus outline need 3:1."""

    # (what, foreground token, background token, minimum)
    PAIRS = (
        ("heading and tile names on the page", "vs-heading", "vs-bg", 4.5),
        ("'coming soon' on the page", "vs-muted-fg", "vs-bg", 4.5),
        ("card titles", "vs-heading", "vs-card", 4.5),
        ("card text and shortcut", "vs-muted-fg", "vs-card", 4.5),
        ("typed search text", "vs-heading", "vs-card", 4.5),
        ("search placeholder", "vs-muted-fg", "vs-card", 4.5),
        ("search button text", "vs-on-cta", "vs-cta", 4.5),
        ("search button text, hovered", "vs-on-cta", "vs-cta-hover", 4.5),
        ("search field border on the page", "vs-muted-fg", "vs-bg", 3.0),
        ("search icon in the field", "vs-muted-fg", "vs-card", 3.0),
        ("focus outline on the page", "vs-ring", "vs-bg", 3.0),
        ("focus outline on a card or the field", "vs-ring", "vs-card", 3.0),
    )

    def test_every_pair_meets_its_minimum_in_light_and_dark(self):
        tokens = brand.json.loads((REPO / brand.TOKENS).read_text(encoding="utf-8"))
        failures = []
        for theme in ("light", "dark"):
            for what, fg, bg, minimum in self.PAIRS:
                f, b = brand.token(tokens, fg, theme), brand.token(tokens, bg, theme)
                ratio = contrast_ratio(f, b)
                print(f"contrast {theme}: {what}: {fg} {f} on {bg} {b} = {ratio:.2f}:1 (minimum {minimum})")
                if ratio < minimum:
                    failures.append(f"{theme}: {what}: {ratio:.2f}:1 < {minimum}")
        self.assertEqual(failures, [])

    def test_the_stylesheet_uses_only_the_listed_colours(self):
        """Keeps PAIRS in step with the page: every colour new_tab_page.css
        names is a token from PAIRS (or a border or shadow token, which
        carries no information), and it sets no literal colour."""
        css = re.sub(r"/\*.*?\*/", "", NEW_TAB_CSS.read_text(encoding="utf-8"), flags=re.S)
        used = set(re.findall(r"var\(--(vs-[a-z-]+)\)", css))
        listed = {t for _, fg, bg, _ in self.PAIRS for t in (fg, bg)}
        self.assertEqual(used - listed - {"vs-border", "vs-shadow"}, set())
        self.assertEqual(re.findall(r"#[0-9a-fA-F]{3,8}\b|rgba?\(", css), [])


class RepositoryTest(unittest.TestCase):
    def test_committed_brand_files_match_the_design_source(self):
        result = brand.check()
        self.assertEqual(result["findings"], [])
        self.assertEqual(result["checked_outputs"], len(brand.all_outputs()))

    def test_every_override_icon_is_generated(self):
        generated = {o.path for o in brand.all_outputs()}
        on_disk = {str(p.relative_to(REPO)) for p in (REPO / brand.OVERRIDES).rglob("*")
                   if p.is_file() and p.name != "BRANDING"}
        self.assertEqual(on_disk - generated, set())


if __name__ == "__main__":
    unittest.main()
