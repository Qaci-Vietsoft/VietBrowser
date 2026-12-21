"""Tests for the Windows test VM helpers (fork/scripts/winvm.py) and the
Windows cross-build helpers in fork/scripts/build.py.

These cover the parts that run on this host only: no container, VM or WinRM
is started here. The live install and builds are recorded in
docs/architecture/fork-gates.md.
"""

from __future__ import annotations

import os
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build  # noqa: E402
import build_env  # noqa: E402
import winvm  # noqa: E402

sys.path.insert(0, str(winvm.TOOLS))
import boot_key  # noqa: E402


class PasswordTest(unittest.TestCase):
    def test_meets_windows_complexity(self):
        for _ in range(50):
            value = winvm.new_password()
            self.assertEqual(len(value), 20)
            self.assertTrue(value.isalnum())
            self.assertTrue(any(c.isupper() for c in value))
            self.assertTrue(any(c.islower() for c in value))
            self.assertTrue(any(c.isdigit() for c in value))

    def test_differs_each_time(self):
        self.assertEqual(len({winvm.new_password() for _ in range(20)}), 20)


class UnattendTest(unittest.TestCase):
    def test_fills_account_and_password(self):
        text = winvm.unattend_xml("Secret123abc")
        self.assertNotIn("@USER@", text)
        self.assertNotIn("@PASSWORD@", text)
        self.assertIn("<Name>vb</Name>", text)
        self.assertIn("Secret123abc", text)

    def test_is_well_formed_xml(self):
        import xml.etree.ElementTree as ET
        ET.fromstring(winvm.unattend_xml("Secret123abc"))


class ScreenshotTest(unittest.TestCase):
    def test_ppm_to_png(self):
        width, height = 3, 2
        pixels = bytes(range(width * height * 3))
        png = winvm.ppm_to_png(b"P6\n3 2\n255\n" + pixels)
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
        # IHDR: width, height, 8-bit RGB.
        self.assertEqual(png[8 + 4:8 + 8], b"IHDR")
        self.assertEqual(struct.unpack(">II", png[16:24]), (width, height))
        self.assertEqual(png[24:26], b"\x08\x02")
        idat_at = png.index(b"IDAT")
        length = struct.unpack(">I", png[idat_at - 4:idat_at])[0]
        rows = zlib.decompress(png[idat_at + 4:idat_at + 4 + length])
        self.assertEqual(rows, b"\0" + pixels[:9] + b"\0" + pixels[9:])

    def test_rejects_other_formats(self):
        with self.assertRaises(winvm.VmError):
            winvm.ppm_to_png(b"P5\n3 2\n255\n" + bytes(6))


class BootKeyTest(unittest.TestCase):
    WIDTH, HEIGHT = 1024, 768

    def screen(self, lit_rows, colour=b"\xc0\xc0\xc0", background=b"\0\0\0"):
        pixels = bytearray(background * (self.WIDTH * self.HEIGHT))
        for y in lit_rows:
            for x in range(8, 400, 3):
                at = (y * self.WIDTH + x) * 3
                pixels[at:at + 3] = colour
        return bytes(pixels)

    def test_prompt_text_alone_is_the_prompt(self):
        self.assertTrue(boot_key.looks_like_prompt(self.WIDTH, self.HEIGHT,
                                                   self.screen(range(4, 18))))

    def test_other_screens_are_not(self):
        cases = {
            "black": self.screen([]),
            "logo in the middle": self.screen(range(360, 410)),
            "text and logo": self.screen(list(range(4, 18)) + list(range(360, 410))),
            "Windows Setup, blue": self.screen([], background=b"\0\x5a\x9e"),
        }
        for name, pixels in cases.items():
            with self.subTest(name):
                self.assertFalse(boot_key.looks_like_prompt(self.WIDTH, self.HEIGHT, pixels))

    def test_read_ppm(self):
        self.assertEqual(boot_key.read_ppm(b"P6\n2 1\n255\n" + bytes(6)), (2, 1, bytes(6)))
        with self.assertRaises(ValueError):
            boot_key.read_ppm(b"P5\n2 1\n255\n")


class JobTest(unittest.TestCase):
    def test_names(self):
        for good in ("install-build-tools", "a", "x1-2"):
            self.assertRegex(good, winvm.JOB_NAME)
        for bad in ("", "Upper", "-lead", "a b", "a;b", "x" * 41, "..\\x"):
            self.assertNotRegex(bad, winvm.JOB_NAME)

    def test_launcher_runs_as_system_by_default(self):
        script = winvm.job_launcher("pack", interactive=False)
        self.assertIn("-UserId 'SYSTEM'", script)
        self.assertIn(r"C:\vb\jobs\pack.ps1", script)
        self.assertIn("http://10.0.2.2:8080/_logs/pack.log", script)
        self.assertIn("Start-ScheduledTask -TaskName 'vb-pack'", script)
        self.assertIn("-Priority 4", script)
        # Not "echo %code%> file": cmd.exe reads "1>" as a redirection.
        self.assertIn(r">C:\vb\logs\pack.exit echo %code%", script)
        # Short enough to pass on a WinRM command line without the exchange folder.
        self.assertLess(len(script), 2000)

    def test_launcher_interactive_uses_desktop_session(self):
        script = winvm.job_launcher("gui", interactive=True)
        self.assertIn("-UserId 'vb' -LogonType Interactive -RunLevel Highest", script)

    def test_launcher_interactive_without_admin_rights(self):
        script = winvm.job_launcher("user", interactive=True, elevated=False)
        self.assertIn("-UserId 'vb' -LogonType Interactive -RunLevel Limited", script)
        self.assertNotIn("Highest", script)


class ProgramNameTest(unittest.TestCase):
    def test_stages_the_installer_and_the_checks(self):
        with tempfile.TemporaryDirectory() as tmp:
            installer = Path(tmp) / "old" / "mini_installer.exe"
            installer.parent.mkdir()
            installer.write_bytes(b"MZ")
            folder = Path(tmp) / "exchange" / "_program"
            (folder / "stale.txt").parent.mkdir(parents=True)
            (folder / "stale.txt").write_text("from an earlier run")
            staged = winvm.stage_program_name(installer, folder)
            self.assertEqual(staged, ["fill-folder-dialog.ps1", "previous/mini_installer.exe",
                                      "profile_carryover_check.py"])
            self.assertEqual((folder / "previous" / "mini_installer.exe").read_bytes(), b"MZ")

    def test_needs_the_installer(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(winvm.VmError):
                winvm.stage_program_name(Path(tmp) / "missing.exe", Path(tmp) / "_program")

    def test_guest_script_fetches_what_is_staged(self):
        script = (winvm.TOOLS / "guest" / "program-name-check.ps1").read_text(encoding="utf-8")
        for name in ("previous/mini_installer.exe", "profile_carryover_check.py",
                     "fill-folder-dialog.ps1"):
            self.assertIn(name, script)
        self.assertIn("_results/program-name-windows.json", script)
        # Data is kept: the uninstall never asks to delete the profile.
        self.assertIn("--force-uninstall", script)
        self.assertNotIn("--delete-profile", script)


class PackagingScriptTest(unittest.TestCase):
    def test_adds_products(self):
        text = 'x = (\n    r"C:\\VS\\Installer"\n    r"\\vswhere.exe -prerelease"\n)\n'
        self.assertIn(r'r"\vswhere.exe -products * -prerelease"', winvm.packaging_script(text))

    def test_refuses_unexpected_text(self):
        with self.assertRaises(winvm.VmError):
            winvm.packaging_script('r"\\vswhere.exe -latest"')

    def test_matches_the_checkout(self):
        source = (Path(os.environ.get("VB_CHROMIUM_ROOT", Path.home() / "vb-chromium"))
                  / "src/third_party/depot_tools/win_toolchain/package_from_installed.py")
        if not source.is_file():
            self.skipTest(f"no Chromium checkout at {source}")
        self.assertIn("-products *", winvm.packaging_script(source.read_text(encoding="utf-8")))


class ToolchainInstallTest(unittest.TestCase):
    def test_env_maps_the_canonical_hash(self):
        env = winvm.toolchain_env("3bfcb536c8", "0123456789")
        self.assertIn("DEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL=/chromium/win-toolchain\n", env)
        self.assertIn("GYP_MSVS_HASH_3bfcb536c8=0123456789\n", env)
        # build.py reads it back as container options.
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "win-toolchain").mkdir()
            (Path(tmp) / "win-toolchain" / "env").write_text(env)
            options, _ = build.windows_options(Path(tmp))
            self.assertIn("GYP_MSVS_HASH_3bfcb536c8=0123456789", options)

    def test_canonical_hash_pattern(self):
        text = "x = 1\nTOOLCHAIN_HASH = '3bfcb536c8'\nSDK_VERSION = '10.0.28000.0'\n"
        self.assertEqual(winvm.CANONICAL_HASH.search(text).group(1), "3bfcb536c8")
        self.assertRegex("3bfcb536c8.zip", winvm.ZIP_NAME)
        self.assertNotRegex("out.zip", winvm.ZIP_NAME)


class StageTest(unittest.TestCase):
    def test_runtime_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "src"
            out = src / "out" / "win-dev"
            (out / "locales").mkdir(parents=True)
            (out / "vietbrowser.exe").write_bytes(b"MZ")
            (out / "locales" / "vi.pak").write_bytes(b"pak")
            (src / "net" / "data" / "ssl").mkdir(parents=True)
            (src / "net" / "data" / "ssl" / "a.pem").write_text("x")
            files = winvm.runtime_files(out, ["./vietbrowser.exe", "locales/", "../../net/data/ssl/", ""])
            self.assertEqual([name for _, name in files], [
                "src/net/data/ssl/a.pem", "src/out/win-dev/locales/vi.pak",
                "src/out/win-dev/vietbrowser.exe"])
            with self.assertRaises(winvm.VmError):
                winvm.runtime_files(out, ["../../../outside.txt"])
            # src/vietbrowser is a link to the overlay, outside the checkout:
            # its files keep their names under src/.
            overlay = Path(tmp) / "fork" / "vietbrowser"
            (overlay / "testdata").mkdir(parents=True)
            (overlay / "testdata" / "m.jsonl").write_text("{}")
            (src / "vietbrowser").symlink_to(overlay)
            files = winvm.runtime_files(out, ["../../vietbrowser/testdata/"])
            self.assertEqual([name for _, name in files],
                             ["src/vietbrowser/testdata/m.jsonl"])
            with self.assertRaises(winvm.VmError):
                winvm.runtime_files(out, ["missing.dll"])

    def test_gtest_script(self):
        script = winvm.gtest_script("unit", "win-dev", "vietbrowser_unittests.exe", 4, "A.*:B.c")
        self.assertIn(r".\vietbrowser_unittests.exe --test-launcher-summary-output=$summary", script)
        self.assertIn("--test-launcher-jobs=4 --gtest_filter=A.*:B.c", script)
        self.assertIn("http://10.0.2.2:8080/_results/unit.json", script)
        for bad in (("x.exe; rm", ""), ("ok.exe", "A.*; Remove-Item C:")):
            with self.assertRaises(winvm.VmError):
                winvm.gtest_script("unit", "win-dev", bad[0], 1, bad[1])


class BuildWindowsTest(unittest.TestCase):
    def test_is_windows_config(self):
        self.assertTrue(build.is_windows_config('import("//x.gni")\ntarget_os = "win"\n'))
        self.assertTrue(build.is_windows_config('  target_os="win"'))
        self.assertFalse(build.is_windows_config('target_os = "linux"\n'))
        self.assertFalse(build.is_windows_config('# target_os = "win"\n'))
        repo_config = build_env.REPO / "fork" / "config"
        self.assertTrue(build.is_windows_config((repo_config / "win-dev.gn").read_text()))
        self.assertFalse(build.is_windows_config((repo_config / "linux-dev.gn").read_text()))

    def test_windows_options(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaises(build_env.EnvError):
                build.windows_options(root)
            (root / "win-toolchain").mkdir()
            (root / "win-toolchain" / "env").write_text(
                "# toolchain\nDEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL=/chromium/win-toolchain\n\n"
                "GYP_MSVS_HASH_3bfcb536c8=abcdef0123\n")
            options, prefix = build.windows_options(root)
            self.assertEqual(options, [
                "--fuse",
                "--env", "DEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL=/chromium/win-toolchain",
                "--env", "GYP_MSVS_HASH_3bfcb536c8=abcdef0123"])
            self.assertEqual(prefix[:2], ["bash", "-c"])
            self.assertIn("build/ciopfs", prefix[2])
            (root / "win-toolchain" / "env").write_text("NOT A PAIR\n")
            with self.assertRaises(build_env.EnvError):
                build.windows_options(root)


if __name__ == "__main__":
    unittest.main()
