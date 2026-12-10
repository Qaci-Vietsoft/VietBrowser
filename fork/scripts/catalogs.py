#!/usr/bin/env python3
"""Catalog check: VietBrowser ships Vietnamese and English only, both complete.

Task 4.1, spec localization/supported-ui-languages:
- the build's locale folder holds exactly the shipped interface languages
  (out/<target>/locales/en-US.pak and vi.pak);
- every message that goes into the Vietnamese locale pack has a Vietnamese
  translation, so none falls back to English.

How the second check works: the build's own ninja file names the per-catalog
packs that are repacked into locales/vi.pak, and the grit command that makes
each one (catalog, defines, platform). Each catalog is read with Chromium's
grit library and those same defines, so a message counts only if the build
includes it. A message fails when it has no Vietnamese translation, because
grit then writes the English text into the Vietnamese pack.

Two kinds of message are exempt, and are counted in the summary:
- messages with no words outside their placeholders (for example a message
  that is only "$1"): the text comes from somewhere else;
- locale-settings catalogs (file names containing "locale_settings"): font
  families, font sizes and dialog widths per language, not text.

English is the source language of every catalog, Chromium's and
VietBrowser's, so it needs no translation check.

Run: python3 fork/scripts/catalogs.py [--target linux-dev] [--lang vi]
(verify.py catalogs runs the same check.)
"""

from __future__ import annotations

import argparse
import contextlib
import os
import re
import shlex
import sys
from dataclasses import dataclass, field
from pathlib import Path

SHIPPED_LOCALES = ("en-US", "vi")
LOCALE_SETTINGS = re.compile(r"locale_settings")
GENDER_SUFFIX = re.compile(r"_(FEMININE|MASCULINE|NEUTER)$")


class CatalogError(Exception):
    """The check could not run (no build, no checkout, unreadable ninja file)."""


@dataclass
class CatalogResult:
    catalog: str
    messages: int = 0
    missing: list[tuple[str, str]] = field(default_factory=list)
    exempt_placeholder_only: int = 0
    exempt_locale_settings: int = 0


def locale_pack_inputs(ninja_text: str, lang: str) -> list[str]:
    """The per-catalog packs the build repacks into locales/<lang>.pak."""
    match = re.search(rf"^build locales/{re.escape(lang)}\.pak[ :][^\n]*?\| ([^\n]*)$",
                      ninja_text, re.M)
    if not match:
        raise CatalogError(f"no build step for locales/{lang}.pak in the ninja file")
    return [p for p in match.group(1).split() if p.endswith(f"_{lang}.pak")]


def grit_command(ninja_text: str, output: str) -> list[str]:
    """The grit command line that writes `output`, split into arguments."""
    build = re.search(rf"^build [^\n]*(?<=[ ]){re.escape(output)}(?=[ :])[^\n]*?: (\S+)",
                      ninja_text, re.M)
    if not build:
        raise CatalogError(f"no build step writes {output}")
    rule = re.search(rf"^rule {re.escape(build.group(1))}\n  command = ([^\n]*)$",
                     ninja_text, re.M)
    if not rule:
        raise CatalogError(f"no rule {build.group(1)} for {output}")
    args = shlex.split(rule.group(1))
    if "-i" not in args:
        raise CatalogError(f"{output} is not made by grit")
    return args[args.index("-i"):]


def parse_grit_args(args: list[str]) -> tuple[str, dict, dict, str, bool]:
    """Returns (catalog, defines, environment, target platform, genders)."""
    grd, defines, env, platform, genders = args[1], {}, {}, sys.platform, False
    i = 2
    while i < len(args):
        arg = args[i]
        if arg in ("-D", "-E", "-t") and i + 1 < len(args):
            value = args[i + 1]
            if arg == "-t":
                platform = value
            else:
                key, has_value, text = value.partition("=")
                if arg == "-E":
                    env[key] = text
                else:
                    defines[key] = ({"true": True, "false": False}.get(text, text)
                                    if has_value else True)
            i += 2
            continue
        if arg == "--translate-genders":
            genders = True
        i += 1
    return grd, defines, env, platform, genders


def has_words(message) -> bool:
    """True if the message has letters outside its placeholders."""
    return any(isinstance(part, str) and any(c.isalpha() for c in part)
               for part in message.GetContent())


@contextlib.contextmanager
def _in_directory(path: Path, env: dict):
    old_dir, old_env = os.getcwd(), {k: os.environ.get(k) for k in env}
    os.chdir(path)
    os.environ.update(env)
    try:
        yield
    finally:
        os.chdir(old_dir)
        for key, value in old_env.items():
            if value is None:
                os.environ.pop(key, None)
            else:
                os.environ[key] = value


def check_catalog(src: Path, out_dir: Path, grit_args: list[str], lang: str) -> CatalogResult:
    """Reads one catalog the way the build does and lists untranslated messages."""
    grit_dir = str(src / "tools" / "grit")
    if grit_dir not in sys.path:
        sys.path.insert(0, grit_dir)
    from grit import grd_reader  # noqa: E402  (Chromium's grit library)
    from grit.node import message as message_node  # noqa: E402

    grd, defines, env, platform, genders = parse_grit_args(grit_args)
    result = CatalogResult(os.path.normpath(os.path.join(str(out_dir), grd)))
    try:
        rel = os.path.relpath(result.catalog, str(src))
        result.catalog = rel if not rel.startswith("..") else result.catalog
    except ValueError:
        pass
    with _in_directory(out_dir, env):
        res = grd_reader.Parse(grd, defines=defines, target_platform=platform,
                               translate_genders=genders)
        res.SetOutputLanguage("en")
        res.RunGatherers()
        locale_settings = bool(LOCALE_SETTINGS.search(os.path.basename(grd)))
        for node in res.ActiveDescendants():
            if not isinstance(node, message_node.MessageNode):
                continue
            for clique in node.GetCliques():
                if not clique.translateable:
                    continue
                result.messages += 1
                if any(key[0] == lang for key in clique.clique):
                    continue
                if locale_settings:
                    result.exempt_locale_settings += 1
                elif not has_words(clique.GetMessage()):
                    result.exempt_placeholder_only += 1
                else:
                    text = clique.GetMessage().GetPresentableContent()
                    result.missing.append((node.attrs.get("name", "?"), text[:80]))
    return result


def check_locales(out_dir: Path, ninja_text: str, shipped=SHIPPED_LOCALES) -> dict:
    """Compares the locales the build makes, and the files in out_dir/locales,
    with the shipped interface languages.

    Returns lists: "extra" and "missing" (locale packs the build makes, from
    its ninja file) and "stale" (locale files left in the folder by an older
    build; neither ninja nor siso deletes them, catalogs.py --remove-stale
    does). Chromium
    also writes gendered packs (vi_FEMININE.pak, vi_MASCULINE.pak,
    vi_NEUTER.pak) next to each locale's pack; they count as that locale.
    """
    built_files = set(re.findall(r"^build locales/(\S+)\.pak[ :]", ninja_text, re.M))
    built = {GENDER_SUFFIX.sub("", name) for name in built_files}
    folder = out_dir / "locales"
    present = {p.name[:-4] for p in folder.glob("*.pak")} if folder.is_dir() else set()
    return {"extra": sorted(built - set(shipped)),
            "missing": sorted(set(shipped) - built),
            "stale": sorted(present - built_files)}


def check(src: Path, out_dir: Path, lang: str = "vi") -> list[CatalogResult]:
    ninja = out_dir / "toolchain.ninja"
    if not ninja.is_file():
        raise CatalogError(f"no build in {out_dir} (toolchain.ninja missing)")
    text = ninja.read_text()
    return [check_catalog(src, out_dir, grit_command(text, pak), lang)
            for pak in locale_pack_inputs(text, lang)]


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--target", default="linux-dev")
    parser.add_argument("--lang", default="vi")
    parser.add_argument("--limit", type=int, default=20)
    parser.add_argument("--remove-stale", action="store_true",
                        help="delete locale files the build no longer makes, then check")
    args = parser.parse_args(argv)
    src = Path(os.environ.get("VB_CHROMIUM_ROOT", "~/vb-chromium")).expanduser() / "src"
    out_dir = src / "out" / args.target
    try:
        if args.remove_stale:
            stale = check_locales(out_dir, (out_dir / "toolchain.ninja").read_text())["stale"]
            for name in stale:
                for path in (out_dir / "locales").glob(f"{name}.pak*"):
                    path.unlink()
            print(f"removed {len(stale)} stale locale packs (with their .info files)")
        results = check(src, out_dir, args.lang)
        locales = check_locales(out_dir, (out_dir / "toolchain.ninja").read_text())
    except CatalogError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    failed = any(locales.values())
    print(f"locales built: {', '.join(SHIPPED_LOCALES)} expected; extra "
          f"{', '.join(locales['extra']) or 'none'}; missing {', '.join(locales['missing']) or 'none'}")
    if locales["stale"]:
        print(f"locales folder: {len(locales['stale'])} files from an older build "
              f"(remove with --remove-stale): {', '.join(locales['stale'][:8])}...")
    for r in results:
        failed |= bool(r.missing)
        print(f"{r.catalog}: {r.messages} messages, {len(r.missing)} without {args.lang}"
              f" (exempt: {r.exempt_placeholder_only} placeholder-only,"
              f" {r.exempt_locale_settings} locale settings)")
        for name, text in r.missing[:args.limit]:
            print(f"    {name}: {text}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
