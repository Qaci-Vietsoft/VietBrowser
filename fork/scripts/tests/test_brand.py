"""Tests for fork/scripts/brand.py (add-vietsoft-visual-identity, tasks 1.2,
1.3 and 4.1; add-new-tab-page, task 1.1; add-vietbrowser-frame, tasks 2.1
and 2.2).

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

    CSS = NEW_TAB_CSS

    # Colour tokens the stylesheet may use for lines that carry no
    # information, besides vs-border and vs-shadow.
    DECORATIVE = ()

    # (what, foreground token, background token, minimum[, only in these themes])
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
            for what, fg, bg, minimum, *only in self.PAIRS:
                if only and theme not in only[0]:
                    continue
                f, b = brand.token(tokens, fg, theme), brand.token(tokens, bg, theme)
                ratio = contrast_ratio(f, b)
                print(f"contrast {theme}: {what}: {fg} {f} on {bg} {b} = {ratio:.2f}:1 (minimum {minimum})")
                if ratio < minimum:
                    failures.append(f"{theme}: {what}: {ratio:.2f}:1 < {minimum}")
        self.assertEqual(failures, [])

    def test_the_stylesheet_uses_only_the_listed_colours(self):
        """Keeps PAIRS in step with the page: every colour the stylesheet
        names is a token from PAIRS (or a border or shadow token, which
        carries no information), and it sets no literal colour."""
        css = re.sub(r"/\*.*?\*/", "", self.CSS.read_text(encoding="utf-8"), flags=re.S)
        used = set(re.findall(r"var\(--(vs-[a-z-]+)\)", css))
        listed = {t for _, fg, bg, *_ in self.PAIRS for t in (fg, bg)}
        decorative = {"vs-border", "vs-shadow", *self.DECORATIVE}
        self.assertEqual(used - listed - decorative, set())
        self.assertEqual(re.findall(r"#[0-9a-fA-F]{3,8}\b|rgba?\(", css), [])



class SummaryPanelContrastTest(NewTabContrastTest):
    """The same checks for the page summary panel's summary.css
    (add-ai-page-summary task 3.1, design D9), in the VietSoft pack's style.
    Text needs 4.5:1; the checkbox, the turning ring and the focus outline
    need 3:1. The secondary button has no border, as in the pack: its label
    identifies it."""

    CSS = REPO / "fork/src/vietbrowser/browser/ai_summary/resources/summary.css"

    PAIRS = (
        ("text on the panel", "vs-fg", "vs-bg", 4.5),
        ("'made by' line on the panel", "vs-muted-fg", "vs-bg", 4.5),
        ("headings and point text on a card", "vs-heading", "vs-card", 4.5),
        ("card text and the checkbox's label", "vs-fg", "vs-card", 4.5),
        ("'sources' label on a card", "vs-muted-fg", "vs-card", 4.5),
        ("point number, note and information message", "vs-info-fg", "vs-info-bg", 4.5),
        ("error message", "vs-bad-fg", "vs-bad-bg", 4.5),
        ("plain message", "vs-fg", "vs-muted", 4.5),
        ("source quotation", "vs-primary-strong", "vs-bg", 4.5, ("light",)),
        ("source quotation, hovered", "vs-primary-strong", "vs-muted", 4.5, ("light",)),
        ("source quotation", "vs-secondary", "vs-bg", 4.5, ("dark",)),
        ("source quotation, hovered", "vs-secondary", "vs-muted", 4.5, ("dark",)),
        ("primary button text", "vs-on-cta", "vs-cta", 4.5),
        ("primary button text, hovered", "vs-on-cta", "vs-cta-hover", 4.5),
        ("secondary button text", "vs-primary-strong", "vs-muted", 4.5, ("light",)),
        ("secondary button text", "vs-heading", "vs-muted", 4.5, ("dark",)),
        ("secondary button text, hovered", "vs-on-primary", "vs-primary-strong", 4.5),
        ("checkbox on a card", "vs-primary-strong", "vs-card", 3.0),
        ("turning ring on a card", "vs-cta", "vs-card", 3.0),
        ("focus outline on the panel", "vs-ring", "vs-bg", 3.0),
        ("focus outline on a card", "vs-ring", "vs-card", 3.0),
    )

    # The start-side line of a message and of a source: it stands beside
    # text that already says the same, so it carries no information.
    DECORATIVE = ("vs-primary", "vs-danger")

FRAME_SVG = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">{}</svg>')
STROKED = 'fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"'


class FrameIconSourcesTest(unittest.TestCase):
    """The icon sources in fork/branding/icons/ (add-vietbrowser-frame, task 2.1)."""

    def setUp(self):
        self.entries = brand.frame_icon_manifest(REPO)

    def test_every_manifest_entry_has_every_field(self):
        self.assertEqual(len(self.entries), 14)
        for entry in self.entries:
            with self.subTest(entry.get("name")):
                self.assertEqual(set(entry), set(brand.FRAME_FIELDS))
                for name in ("name", "source", "origin", "licence"):
                    self.assertTrue(entry[name].strip(), name)
                # Only the icons of VietBrowser's own buttons replace
                # nothing: Health (add-health-center, design D11) and the
                # Tiện ích AI (add-ai-side-panel, design D10).
                if entry["name"] in ("health", "ai_panel"):
                    self.assertIsNone(entry["replaces"])
                else:
                    self.assertTrue(entry["replaces"].strip())
                self.assertIn(entry["transform"], ("none", "mirror"))
                self.assertIsInstance(entry["flips_in_rtl"], bool)
        self.assertEqual(brand.frame_icon_findings(REPO), [])

    def test_pack_sources_resolve_to_the_pack_icons(self):
        pack = [e for e in self.entries if not e["source"].startswith(brand.FRAME_ICONS + "/")]
        self.assertEqual({Path(e["source"]).stem for e in pack}, {"arrow", "menu", "download", "search", "bot"})
        for entry in pack:
            with self.subTest(entry["name"]):
                self.assertEqual(str(Path(entry["source"]).parent), "design/vietsoft/assets/Icons")
                self.assertTrue((REPO / entry["source"]).is_file())
                self.assertIn("ISC", entry["licence"])

    def test_lucide_source_is_unchanged_and_recorded(self):
        """The Health icon (add-health-center, task 1.3): Lucide's activity,
        as served by the Lucide repository on 2026-12-16."""
        entry = next(e for e in self.entries if e["name"] == "health")
        self.assertEqual(entry["source"], f"{brand.FRAME_ICONS}/activity.svg")
        self.assertIn("Lucide", entry["origin"])
        self.assertIn("ISC", entry["licence"])
        self.assertTrue((REPO / "design/vietsoft/licenses/ISC-lucide.txt").is_file())
        root = brand.ET.fromstring((REPO / entry["source"]).read_text(encoding="utf-8"))
        self.assertEqual(root.get("viewBox"), "0 0 24 24")
        self.assertEqual(root.get("stroke-width"), "2")
        self.assertEqual(root.get("stroke-linecap"), "round")
        self.assertEqual(root.get("stroke-linejoin"), "round")
        paths = [e.get("d") for e in root.iter() if brand._local(e.tag) == "path"]
        self.assertEqual(paths, ["M22 12h-2.48a2 2 0 0 0-1.93 1.46l-2.35 8.36a.25.25 0 0 1-.48 0"
                                 "L9.24 2.18a.25.25 0 0 0-.48 0l-2.35 8.36A2 2 0 0 1 4.49 12H2"])

    def test_drawn_sources_follow_the_pack_style(self):
        lucide = {"activity"}   # Lucide's own file, unchanged: see above
        drawn = sorted(p for p in (REPO / brand.FRAME_ICONS).glob("*.svg") if p.stem not in lucide)
        self.assertEqual({p.stem for p in drawn},
                         {"reload", "close", "ribbon", "star", "star-filled", "plus"})
        used = {e["source"] for e in self.entries}
        for path in drawn:
            with self.subTest(path.name):
                rel = str(path.relative_to(REPO))
                self.assertIn(rel, used)
                root = brand.ET.fromstring(path.read_text(encoding="utf-8"))
                self.assertEqual(root.get("viewBox"), "0 0 24 24")
                for element in root.iter():
                    tag = brand._local(element.tag)
                    self.assertIn(tag, brand.FRAME_ELEMENTS)
                    if tag in ("svg", "g"):
                        continue
                    self.assertEqual(element.get("stroke-width"), "2")
                    self.assertEqual(element.get("stroke-linecap"), "round")
                    self.assertEqual(element.get("stroke-linejoin"), "round")
                    self.assertEqual(element.get("stroke"), "currentColor")


class FrameIconConverterTest(unittest.TestCase):
    """brand.frame_icon, the SVG to .icon converter (add-vietbrowser-frame, task 2.2)."""

    def body(self, svg: str, **options) -> list[str]:
        """The converted icon's lines after CANVAS_DIMENSIONS and STROKE."""
        lines = brand.frame_icon(FRAME_SVG.format(svg), **options).splitlines()
        lines = lines[lines.index("CANVAS_DIMENSIONS, 24,") + 1:]
        return [line for line in lines if line != "STROKE, 2,"]

    def test_every_absolute_path_command(self):
        d = "M2 3L4 5H6V7C8 7 9 8 9 9S10 11 12 11Q13 11 13 12T14 14A2 2 0 0 1 16 16Z"
        self.assertEqual(self.body(f'<path d="{d}" {STROKED}/>'), [
            "MOVE_TO, 2, 3,",
            "LINE_TO, 4, 5,",
            "LINE_TO, 6, 5,",
            "LINE_TO, 6, 7,",
            "CUBIC_TO, 8, 7, 9, 8, 9, 9,",
            "CUBIC_TO, 9, 10, 10, 11, 12, 11,",      # S reflects the last control point
            "QUADRATIC_TO, 13, 11, 13, 12,",
            "QUADRATIC_TO, 13, 13, 14, 14,",         # T reflects the last control point
            "ARC_TO, 2, 2, 0, 0, 1, 16, 16,",
            "LINE_TO, 2, 3,",
            "CLOSE,",
        ])

    def test_relative_commands_give_the_same_icon(self):
        absolute = "M2 3L4 5H6V7C8 7 9 8 9 9S10 11 12 11Q13 11 13 12T14 14A2 2 0 0 1 16 16Z"
        relative = "m2 3l2 2h2v2c2 0 3 1 3 2s1 2 3 2q1 0 1 1t1 2a2 2 0 0 1 2 2z"
        self.assertEqual(self.body(f'<path d="{relative}" {STROKED}/>'),
                         self.body(f'<path d="{absolute}" {STROKED}/>'))

    def test_arc_flags_without_separators(self):
        self.assertEqual(self.body(f'<path d="M2 3a2 2 0 012 2" {STROKED}/>'),
                         ["MOVE_TO, 2, 3,", "ARC_TO, 2, 2, 0, 0, 1, 4, 5,"])
        self.assertEqual(self.body(f'<path d="M2 3a2 2 30 1 0 2 2" {STROKED}/>'),
                         ["MOVE_TO, 2, 3,", "ARC_TO, 2, 2, 30, 1, 0, 4, 5,"])

    def test_pairs_after_a_move_are_lines_and_close_returns_to_the_start(self):
        self.assertEqual(self.body(f'<path d="m1 1 2 2zl0 4M5 5 6 6" {STROKED}/>'), [
            "MOVE_TO, 1, 1,", "LINE_TO, 3, 3,", "LINE_TO, 1, 1,", "CLOSE,",
            "MOVE_TO, 1, 1,", "LINE_TO, 1, 5,",
            "MOVE_TO, 5, 5,", "LINE_TO, 6, 6,",
        ])

    def test_smooth_curve_without_a_previous_curve_uses_the_current_point(self):
        self.assertEqual(self.body(f'<path d="M1 1S3 3 5 1" {STROKED}/>'),
                         ["MOVE_TO, 1, 1,", "CUBIC_TO, 1, 1, 3, 3, 5, 1,"])

    def test_line_polyline_circle_and_rect(self):
        cases = {
            '<line x1="1" y1="2" x2="3" y2="4"/>': ["MOVE_TO, 1, 2,", "LINE_TO, 3, 4,"],
            '<polyline points="1,1 5,1 5,5"/>': ["MOVE_TO, 1, 1,", "LINE_TO, 5, 1,", "LINE_TO, 5, 5,"],
            '<circle cx="12" cy="11" r="5"/>': ["CIRCLE, 12, 11, 5,"],
            '<rect x="3" y="4" width="10" height="8" rx="2"/>': ["ROUND_RECT, 3, 4, 10, 8, 2,"],
            '<rect x="3" y="4" width="10" height="8"/>': [
                "MOVE_TO, 3, 4,", "LINE_TO, 13, 4,", "LINE_TO, 13, 12,", "LINE_TO, 3, 12,",
                "LINE_TO, 3, 4,", "CLOSE,"],
        }
        for element, expected in cases.items():
            with self.subTest(element):
                self.assertEqual(self.body(f'<g {STROKED}>{element}</g>'), expected)

    def test_round_joins_split_each_segment_into_its_own_subpath(self):
        self.assertEqual(self.body(f'<path d="M2 2H12V12Z" {STROKED} stroke-linejoin="round"/>'), [
            "MOVE_TO, 2, 2,", "LINE_TO, 12, 2,",
            "MOVE_TO, 12, 2,", "LINE_TO, 12, 12,",
            "MOVE_TO, 12, 12,", "LINE_TO, 2, 2,",
        ])

    def test_mirror_transform(self):
        self.assertEqual(self.body(f'<path d="M5 12h14M13 6l6 6-6 6" {STROKED}/>', mirror=True), [
            "MOVE_TO, 19, 12,", "LINE_TO, 5, 12,",
            "MOVE_TO, 11, 6,", "LINE_TO, 5, 12,", "LINE_TO, 11, 18,",
        ])
        self.assertEqual(self.body(f'<path d="M18 8.5A7 7 20 1 1 12 5" {STROKED}/>', mirror=True),
                         ["MOVE_TO, 6, 8.5,", "ARC_TO, 7, 7, -20, 1, 0, 12, 5,"])
        self.assertEqual(self.body(f'<g {STROKED}><circle cx="8" cy="9" r="3"/>'
                                   '<rect x="2" y="3" width="4" height="5" rx="1"/></g>', mirror=True),
                         ["CIRCLE, 16, 9, 3,", "ROUND_RECT, 18, 3, 4, 5, 1,"])

    def test_flips_in_rtl(self):
        svg = FRAME_SVG.format(f'<path d="M5 12h14" {STROKED}/>')
        self.assertIn("FLIPS_IN_RTL,", brand.frame_icon(svg, flips_in_rtl=True).splitlines())
        self.assertNotIn("FLIPS_IN_RTL,", brand.frame_icon(svg).splitlines())

    def test_filled_icon_without_stroke(self):
        icon = brand.frame_icon(FRAME_SVG.format('<path d="M2 2h10v10z" fill="currentColor"/>'))
        self.assertNotIn("STROKE", icon)
        self.assertEqual(icon.splitlines()[1:], [
            "CANVAS_DIMENSIONS, 24,", "FILL_RULE_NONZERO,", "MOVE_TO, 2, 2,", "LINE_TO, 12, 2,",
            "LINE_TO, 12, 12,", "LINE_TO, 2, 2,", "CLOSE,"])

    def test_filled_and_stroked_shape_is_a_fill_then_a_stroke(self):
        lines = brand.frame_icon(FRAME_SVG.format(
            '<path d="M2 2h10v10z" fill="currentColor" stroke="currentColor" stroke-width="2" '
            'stroke-linecap="round"/>')).splitlines()
        self.assertLess(lines.index("FILL_RULE_NONZERO,"), lines.index("NEW_PATH,"))
        self.assertLess(lines.index("NEW_PATH,"), lines.index("STROKE, 2,"))

    def test_header_and_no_colour(self):
        icon = brand.frame_icon(FRAME_SVG.format(f'<path d="M5 12h14" {STROKED}/>'),
                                header=("// Generated from x.svg",))
        self.assertTrue(icon.startswith("// Generated from x.svg\n\nCANVAS_DIMENSIONS, 24,\n"))
        self.assertNotIn("PATH_COLOR", icon)

    def test_refusals(self):
        cases = {
            f'<text {STROKED}>x</text>': "unsupported SVG element <text>",
            f'<path d="M1 1h2" transform="scale(2)" {STROKED}/>': "unsupported attribute",
            '<path d="M1 1h2" fill="none" stroke="currentColor" stroke-width="2"/>': "stroke-linecap",
            f'<path d="M1 1h2" {STROKED}/><path d="M1 1h2" fill="none" stroke="#000" '
            'stroke-width="3" stroke-linecap="round"/>': "different widths",
            f'<path d="M1 1B2 2" {STROKED}/>': "unsupported path command",
            f'<path d="M1 1a2 2 0 2 0 3 3" {STROKED}/>': "arc flag",
            '<path d="M1 1h2" fill="none"/>': "draws nothing",
        }
        for body, message in cases.items():
            with self.subTest(body):
                with self.assertRaises(brand.BrandError) as caught:
                    brand.frame_icon(FRAME_SVG.format(body))
                self.assertIn(message, str(caught.exception))
        with self.assertRaises(brand.BrandError):
            brand.frame_icon('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 20"/>')


class FrameIconGenerateTest(unittest.TestCase):
    """brand.py icons, generate and check for the frame icons, on a small
    made-up repository (add-vietbrowser-frame, task 2.2)."""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="vb-frame-icons-test-"))
        self.addCleanup(shutil.rmtree, self.root)
        for rel in brand.RECORDS:
            self.write(rel, "record\n")
        self.write(brand.GENERATOR, "# generator\n")
        self.write(f"{brand.PACK_ICONS}/arrow.svg", FRAME_SVG.format(f'<path d="M5 12h14M13 6l6 6-6 6" {STROKED}/>'))
        self.write(f"{brand.FRAME_ICONS}/plus.svg", FRAME_SVG.format(
            f'<path d="M12 5v14M5 12h14" {STROKED} stroke-linejoin="round"/>'))
        self.entries = [
            {"name": "back", "source": f"{brand.PACK_ICONS}/arrow.svg", "transform": "mirror",
             "replaces": "components/vector_icons/back.icon", "flips_in_rtl": False,
             "origin": "test pack", "licence": "ISC"},
            {"name": "new_tab", "source": f"{brand.FRAME_ICONS}/plus.svg", "transform": "none",
             "replaces": "components/vector_icons/add.icon", "flips_in_rtl": False,
             "origin": "drawn for the test", "licence": "none needed"},
        ]
        self.write_manifest()
        self.write("fork/branding/branding.json", brand.json.dumps({"copy": {
            "frame-icons/components/vector_icons/back.icon": "components/vector_icons/back.icon",
            "frame-icons/components/vector_icons/add.icon": "components/vector_icons/add.icon"}}))
        self.first = brand.generate(self.root, brand.frame_icon_outputs(self.root))

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def write_manifest(self) -> None:
        self.write(brand.FRAME_MANIFEST, brand.json.dumps({"icons": self.entries}, indent=2))

    def check(self) -> dict:
        return brand.check(self.root, brand.frame_icon_outputs(self.root))

    def test_writes_the_copy_and_the_overlay_icon(self):
        self.assertEqual(self.first["written"], 4)
        copy = self.root / brand.FRAME_COPIES / "components/vector_icons/back.icon"
        overlay = self.root / brand.FRAME_OVERLAY / "vietbrowser_frame_back.icon"
        self.assertEqual(copy.read_bytes(), overlay.read_bytes())
        text = copy.read_text()
        self.assertIn(f"// Generated by fork/scripts/brand.py from {brand.PACK_ICONS}/arrow.svg", text)
        self.assertIn("// Origin: test pack", text)
        self.assertIn("// Licence: ISC", text)
        self.assertIn("MOVE_TO, 19, 12,", text)   # mirrored
        self.assertTrue(self.check()["passed"], self.check()["findings"])

    def test_second_generate_writes_nothing(self):
        manifest = (self.root / brand.MANIFEST).read_bytes()
        result = brand.generate(self.root, brand.frame_icon_outputs(self.root))
        self.assertEqual(result["written"], 0)
        self.assertEqual((self.root / brand.MANIFEST).read_bytes(), manifest)

    def test_source_without_a_recorded_origin(self):
        """covers: browser-frame/recorded-icon-sources#source-without-a-recorded-origin"""
        source = f"{brand.FRAME_ICONS}/plus.svg"
        for field_name, kind in (("origin", "recorded origin"), ("licence", "recorded licence")):
            with self.subTest(field_name):
                saved = self.entries[1][field_name]
                self.entries[1][field_name] = ""
                self.write_manifest()
                with self.assertRaises(brand.BrandError) as caught:
                    brand.generate(self.root, brand.frame_icon_outputs(self.root))
                self.assertIn(f"{source}: no {kind}", str(caught.exception))
                result = self.check()
                self.assertFalse(result["passed"])
                self.assertTrue(any(f.startswith(f"{source}: no {kind}") for f in result["findings"]))
                del self.entries[1][field_name]
                self.write_manifest()
                self.assertTrue(any(f.startswith(f"{source}: no {kind}") for f in self.check()["findings"]))
                self.entries[1][field_name] = saved
                self.write_manifest()
        self.assertTrue(self.check()["passed"])

    def test_generated_file_differs_from_its_source(self):
        """covers: browser-frame/recorded-icon-sources#generated-file-differs-from-its-source"""
        rel = f"{brand.FRAME_COPIES}/components/vector_icons/add.icon"
        path = self.root / rel
        path.write_text(path.read_text().replace("12, 19", "12, 20"))
        result = self.check()
        self.assertFalse(result["passed"])
        self.assertIn(f"{rel}: differs from the generated file (edited by hand?)", result["findings"])

    def test_changed_source_makes_both_outputs_stale(self):
        self.write(f"{brand.FRAME_ICONS}/plus.svg", FRAME_SVG.format(
            f'<path d="M12 4v16M5 12h14" {STROKED} stroke-linejoin="round"/>'))
        findings = self.check()["findings"]
        self.assertIn(f"{brand.FRAME_COPIES}/components/vector_icons/add.icon: out of date "
                      "(regenerate with brand.py generate)", findings)
        self.assertIn(f"{brand.FRAME_OVERLAY}/vietbrowser_frame_new_tab.icon: out of date "
                      "(regenerate with brand.py generate)", findings)

    def test_own_icon_is_written_to_the_overlay_only(self):
        """An icon that replaces nothing (add-health-center, design D11)."""
        self.entries.append({"name": "health", "source": f"{brand.FRAME_ICONS}/plus.svg",
                             "transform": "none", "replaces": None, "flips_in_rtl": False,
                             "origin": "test pack", "licence": "ISC"})
        self.write_manifest()
        outputs = brand.frame_icon_outputs(self.root)
        self.assertEqual([o.path for o in outputs if "health" in o.path],
                         [f"{brand.FRAME_OVERLAY}/vietbrowser_frame_health.icon"])
        self.assertEqual(len(outputs), 5)
        brand.generate(self.root, outputs)
        text = (self.root / brand.FRAME_OVERLAY / "vietbrowser_frame_health.icon").read_text()
        self.assertIn("// (VietBrowser's own icon, in fork/branding/icons/manifest.json).", text)
        self.assertEqual(brand.frame_icon_findings(self.root), [])
        self.assertEqual(brand.frame_copy_findings(self.root), [])
        self.assertTrue(self.check()["passed"], self.check()["findings"])
        # The field itself stays required.
        del self.entries[-1]["replaces"]
        self.write_manifest()
        self.assertIn(f"{brand.FRAME_ICONS}/plus.svg: no replaces in {brand.FRAME_MANIFEST} (icon 'health')",
                      brand.frame_icon_findings(self.root))

    def test_bad_manifest_entries(self):
        cases = [
            ({"transform": "rotate"}, "transform 'rotate' is not none or mirror"),
            ({"source": "elsewhere/plus.svg"}, "not an SVG in"),
            ({"source": f"{brand.FRAME_ICONS}/gone.svg"}, "source is missing"),
            ({"name": "back"}, "icon name 'back' is used twice"),
            ({"replaces": "components/vector_icons/back.icon"}, "is replaced twice"),
            ({"replaces": "components/vector_icons/add.png"}, "is not a .icon file"),
        ]
        original = dict(self.entries[1])
        for change, message in cases:
            with self.subTest(change):
                self.entries[1] = {**original, **change}
                self.write_manifest()
                self.assertTrue(any(message in f for f in brand.frame_icon_findings(self.root)),
                                brand.frame_icon_findings(self.root))
        self.entries[1] = original
        self.write_manifest()

    def test_branding_json_must_copy_every_icon(self):
        self.write("fork/branding/branding.json", brand.json.dumps({"copy": {
            "frame-icons/components/vector_icons/back.icon": "components/vector_icons/back.icon",
            "frame-icons/components/vector_icons/old.icon": "components/vector_icons/old.icon"}}))
        findings = self.check()["findings"]
        self.assertIn('fork/branding/branding.json: "copy" lacks frame-icons/components/vector_icons/add.icon'
                      " -> components/vector_icons/add.icon", findings)
        self.assertIn('fork/branding/branding.json: "copy" lists frame-icons/components/vector_icons/old.icon,'
                      " which no frame icon makes", findings)

    def test_stale_icon_is_reported_then_removed_on_generate(self):
        stale = f"{brand.FRAME_OVERLAY}/vietbrowser_frame_old.icon"
        self.write(stale, "old\n")
        self.assertIn(f"{stale}: not a generated file (regenerate, or remove it)", self.check()["findings"])
        self.assertEqual(brand.generate(self.root, brand.frame_icon_outputs(self.root))["removed"], 1)
        self.assertFalse((self.root / stale).exists())

    def test_icons_command_keeps_the_other_records(self):
        other = brand.Output("out/a.txt", (brand.GENERATOR,), lambda ctx: b"A")
        brand.generate(self.root, [other] + brand.frame_icon_outputs(self.root))
        manifest = brand.json.loads((self.root / brand.MANIFEST).read_text())
        manifest["generated_with"] = {"marker": "kept"}
        (self.root / brand.MANIFEST).write_text(brand.json.dumps(manifest))
        with unittest.mock.patch("sys.stdout", io.StringIO()):
            self.assertEqual(brand.main(["icons", "--root", str(self.root)]), 0)
        after = brand.json.loads((self.root / brand.MANIFEST).read_text())
        self.assertIn("out/a.txt", after["outputs"])
        self.assertEqual(after["generated_with"], {"marker": "kept"})
        self.assertEqual(set(after["outputs"]) - {"out/a.txt"},
                         {o.path for o in brand.frame_icon_outputs(self.root)})


class RepositoryTest(unittest.TestCase):
    def test_committed_brand_files_match_the_design_source(self):
        result = brand.check()
        self.assertEqual(result["findings"], [])
        self.assertEqual(result["checked_outputs"], len(brand.all_outputs()))

    def test_frame_icons_are_the_converted_sources(self):
        ctx = brand.Context(REPO)
        outputs = brand.frame_icon_outputs()
        # 12 replaced icons, twice each, and the Health and Tiện ích AI icons
        # in the overlay.
        self.assertEqual(len(outputs), 26)
        for output in outputs:
            with self.subTest(output.path):
                self.assertEqual((REPO / output.path).read_bytes(), output.make(ctx))

    def test_overlay_build_file_lists_every_frame_icon(self):
        build = (REPO / brand.FRAME_OVERLAY).parent / "BUILD.gn"
        listed = set(re.findall(r'"(icons/vietbrowser_frame_\w+\.icon)"', build.read_text()))
        folder = Path(brand.FRAME_OVERLAY).parent
        self.assertEqual({str(folder / rel) for rel in listed},
                         {brand.frame_overlay_name(e) for e in brand.frame_icon_manifest(REPO)})

    def test_every_override_icon_is_generated(self):
        generated = {o.path for o in brand.all_outputs()}
        on_disk = {str(p.relative_to(REPO)) for p in (REPO / brand.OVERRIDES).rglob("*")
                   if p.is_file() and p.name != "BRANDING"}
        self.assertEqual(on_disk - generated, set())


if __name__ == "__main__":
    unittest.main()
