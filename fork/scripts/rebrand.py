#!/usr/bin/env python3
"""Generate VietBrowser's branding inside a Chromium checkout (task 2.2).

Called by apply.py; reads fork/branding/branding.json. Every file it writes
is a new file beside Chromium's own (Chromium's files are never changed), so
the build selects VietBrowser's branding with Chromium's own build arguments
`branding_path_component` and `branding_path_product` (set in
fork/src/vietbrowser/build/args.gni):

  mirror   copy a Chromium branding folder (for example
           chrome/app/theme/chromium) to a VietBrowser folder
           (chrome/app/theme/vietbrowser), replacing the files that have an
           override under fork/branding/overrides/<destination path>. Files in
           the destination that are no longer expected are removed.
  strings  generate VietBrowser product-string catalogs from Chromium's
           (chromium_strings.grd -> vietbrowser_strings.grd, its .grdp parts
           and every .xtb translation file). The product name is replaced in
           the English messages and in their translations, except in the
           messages and places listed as attribution. Translation IDs are
           fingerprints of the English text, so they are recomputed with the
           checkout's own grit (tools/grit) and the translations are moved to
           the new IDs.

Both steps are idempotent: a file is written only when its content differs.
"""

from __future__ import annotations

import fnmatch
import os
import filecmp
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


class BrandingError(Exception):
    pass


def load_config(fork: Path) -> dict:
    path = fork / "branding" / "branding.json"
    if not path.exists():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def tracked_files(src: Path, paths: list[str]) -> list[str]:
    """Chromium files (tracked by git) under the given paths."""
    if not paths:
        return []
    result = subprocess.run(["git", "-C", str(src), "ls-files", "--", *paths],
                            capture_output=True, text=True, check=True)
    return result.stdout.split()


def write_if_changed(dest: Path, data: bytes, check: bool) -> bool:
    """Write data to dest unless it already holds it. Returns True if it differs."""
    if dest.exists() and dest.read_bytes() == data:
        return False
    if not check:
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    return True


# --------------------------------------------------------------------------
# mirror


def mirror(src: Path, fork: Path, cfg: dict, check: bool) -> list[dict]:
    overrides_root = fork / "branding" / cfg.get("overrides", "overrides")
    results = []
    for entry in cfg.get("mirror", []):
        origin, dest_rel = src / entry["from"], entry["to"]
        dest = src / dest_rel
        if not origin.is_dir():
            raise BrandingError(f"mirror source {entry['from']} is missing in the checkout")
        if tracked_files(src, [dest_rel]):
            raise BrandingError(f"mirror destination {dest_rel} holds Chromium files; "
                                "branding must only add new files")
        skip = entry.get("skip", [])
        expected: dict[str, Path] = {}
        for path in sorted(p for p in origin.rglob("*") if p.is_file()):
            rel = path.relative_to(origin).as_posix()
            if not any(fnmatch.fnmatch(rel, pattern) for pattern in skip):
                expected[rel] = path
        overridden = 0
        override_dir = overrides_root / dest_rel
        if override_dir.is_dir():
            for path in sorted(p for p in override_dir.rglob("*") if p.is_file()):
                rel = path.relative_to(override_dir).as_posix()
                if rel not in expected:
                    raise BrandingError(
                        f"override {path.relative_to(fork)} replaces nothing: "
                        f"{entry['from']}/{rel} does not exist (or is skipped)")
                expected[rel] = path
                overridden += 1
        written = 0
        for rel, source in expected.items():
            target = dest / rel
            if target.exists() and filecmp.cmp(source, target, shallow=False):
                continue
            written += 1
            if not check:
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, target)
        removed = 0
        if dest.is_dir():
            for path in sorted(p for p in dest.rglob("*") if p.is_file()):
                if path.relative_to(dest).as_posix() not in expected:
                    removed += 1
                    if not check:
                        path.unlink()
        results.append({"to": dest_rel, "files": len(expected), "overridden": overridden,
                        "written": written, "removed": removed})
    return results


# --------------------------------------------------------------------------
# strings

# The opening tag skips quoted values whole: a description may hold ">" ("tab -> page info").
MESSAGE_RE = re.compile(r'(<message\b(?=(?:"[^"]*"|[^">])*?\bname\s*=\s*"([^"]+)")(?:"[^"]*"|[^">])*>)'
                        r'(.*?)(</message>)', re.DOTALL)
TRANSLATION_RE = re.compile(r'<translation id="(\d+)"([^>]*)>(.*?)</translation>', re.DOTALL)
PART_RE = re.compile(r'(<part file=")([^"]+)(")')
XTB_FILE_RE = re.compile(r'(<file path=")([^"]+)(")')
# The text just before an address that is a link's target, as catalogs write
# it (&lt;a href="chrome://extensions"&gt;) and as pages do.
LINK_TARGET_RE = re.compile(r'\b(?:href|src)\s*=\s*(?:"|\'|&quot;|&#39;|&#x27;)?$')


class Rebrander:
    """Replaces product names in message text.

    replace       [word, replacement] or a list of them, applied in order to
                  whole words
    keep_phrases  regular expressions for text that stays as it is (names of
                  other products, attribution), in any language
    keep_before   (older form) keep the first word when this text follows it
    keep_messages message names whose text stays as it is
    rename        [old, new] for the file names of generated catalogs
    addresses     [old, new] address prefixes ("chrome://", "vietbrowser://"):
                  an address shown in the text takes the new prefix; one that
                  is a link's target (href, src) keeps the old one, since it is
                  followed as a navigation (change
                  rebrand-addresses-and-program-name, design D4)
    """

    def __init__(self, scfg: dict, names: dict | None = None) -> None:
        """scfg is a step's settings; names the shared product_names rules.

        The step's own replace list wins over the shared one; keep_phrases of
        both apply.
        """
        names = names or {}
        scfg = {**scfg, "replace": scfg.get("replace", names.get("replace")),
                "keep_phrases": list(names.get("keep_phrases", [])) + list(scfg.get("keep_phrases", []))}
        if not scfg["replace"]:
            raise BrandingError("no product-name replacements configured (product_names.replace)")
        pairs = scfg["replace"]
        if pairs and isinstance(pairs[0], str):
            pairs = [pairs]
        self.pairs = [(re.compile(rf"\b{re.escape(word)}\b"), repl) for word, repl in pairs]
        keeps = list(scfg.get("keep_phrases", []))
        keeps += [rf"\b{re.escape(pairs[0][0])}\b(?={re.escape(k)})" for k in scfg.get("keep_before", [])]
        self.keep_re = re.compile("|".join(f"(?:{k})" for k in keeps)) if keeps else None
        self.keep_messages = set(scfg.get("keep_messages", []))
        self.rename = scfg.get("rename")
        addresses = scfg.get("addresses", names.get("addresses"))
        self.addresses = (re.compile(re.escape(addresses[0])), addresses[1]) if addresses else None

    def shown_addresses(self, value: str) -> str:
        """Gives every address shown in `value` the new prefix, keeping link targets."""
        if not self.addresses:
            return value
        pattern, new = self.addresses

        def address(m: re.Match) -> str:
            before = value[max(0, m.start() - 16):m.start()]
            return m.group(0) if LINK_TARGET_RE.search(before) else new
        return pattern.sub(address, value)

    def text(self, value: str) -> str:
        saved: list[str] = []
        if self.keep_re:
            def mask(m: re.Match) -> str:
                saved.append(m.group(0))
                return f"\x00{len(saved) - 1}\x00"
            value = self.keep_re.sub(mask, value)
        for pattern, replacement in self.pairs:
            value = pattern.sub(replacement, value)
        value = self.shown_addresses(value)
        if saved:
            value = re.sub("\x00(\\d+)\x00", lambda m: saved[int(m.group(1))], value)
        return value

    def renamed(self, name: str) -> str:
        old, new = self.rename
        if old not in name:
            raise BrandingError(f"cannot rename {name}: it does not contain {old!r}")
        return name.replace(old, new)

    def catalog(self, xml: str, rename: bool = True) -> str:
        """Rebrand the messages of a .grd or .grdp; optionally rename its part and xtb references."""
        def message(m: re.Match) -> str:
            if m.group(2) in self.keep_messages:
                return m.group(0)
            return m.group(1) + self.text(m.group(3)) + m.group(4)
        xml = MESSAGE_RE.sub(message, xml)
        if not rename:
            return xml
        xml = PART_RE.sub(lambda m: m.group(1) + self.renamed(m.group(2)) + m.group(3), xml)
        return XTB_FILE_RE.sub(lambda m: m.group(1) + self.renamed(m.group(2)) + m.group(3), xml)


def message_ids(src: Path, grd: Path) -> list[tuple[str, str]]:
    """(name, translation id) of every message of a .grd, in document order."""
    sys.path.insert(0, str(src / "tools" / "grit"))
    try:
        from grit import grd_reader  # type: ignore
        from grit.node import message  # type: ignore
    finally:
        sys.path.pop(0)
    res = grd_reader.Parse(str(grd), skip_validation_checks=True)
    res.SetOutputLanguage("en")
    return [(node.attrs["name"], node.GetCliques()[0].GetId())
            for node in res.Preorder() if isinstance(node, message.MessageNode)]


def rebrand_xtb(original: str, mapping: list[tuple[str, str, bool]], rb: Rebrander) -> str:
    """Move each translation to its message's new ID, rebranding its text."""
    first = TRANSLATION_RE.search(original)
    header = original[:first.start()] if first else original.split("</translationbundle>")[0]
    entries: dict[str, list[tuple[str, str]]] = {}
    for m in TRANSLATION_RE.finditer(original):
        entries.setdefault(m.group(1), []).append((m.group(2), m.group(3)))
    out, done = [], set()
    for old_id, new_id, keep in mapping:
        if new_id in done or old_id not in entries:
            continue
        done.add(new_id)
        for attrs, text in entries[old_id]:
            out.append(f'<translation id="{new_id}"{attrs}>{text if keep else rb.text(text)}</translation>')
    return header + "\n".join(out) + "\n</translationbundle>\n"


def strings(src: Path, cfg: dict, check: bool) -> list[dict]:
    scfg = cfg.get("strings")
    if not scfg:
        return []
    rb = Rebrander(scfg, cfg.get("product_names"))
    results = []
    for entry in scfg["files"]:
        grd_from, grd_to = src / entry["from"], src / entry["to"]
        if not grd_from.exists():
            raise BrandingError(f"string catalog {entry['from']} is missing in the checkout")
        base = grd_from.parent
        grd_xml = grd_from.read_text(encoding="utf-8")
        parts = [m.group(2) for m in PART_RE.finditer(grd_xml)]
        xtbs = [m.group(2) for m in XTB_FILE_RE.finditer(grd_xml)]

        generated = {grd_to: rb.catalog(grd_xml)}
        for part in parts:
            generated[base / rb.renamed(part)] = rb.catalog((base / part).read_text(encoding="utf-8"))
        rel_outputs = [p.relative_to(src).as_posix() for p in generated]
        rel_outputs += [(base / rb.renamed(x)).relative_to(src).as_posix() for x in xtbs]
        if tracked_files(src, rel_outputs):
            raise BrandingError(f"generated catalog paths for {entry['from']} hold Chromium files")

        # Compute old and new IDs with grit: parse the generated catalog from a
        # scratch copy laid out like the original folder.
        with tempfile.TemporaryDirectory() as tmp:
            scratch = Path(tmp)
            for path, xml in generated.items():
                (scratch / path.relative_to(base)).parent.mkdir(parents=True, exist_ok=True)
                (scratch / path.relative_to(base)).write_text(xml, encoding="utf-8")
            new_ids = message_ids(src, scratch / grd_to.relative_to(base))
        old_ids = message_ids(src, grd_from)
        if [n for n, _ in old_ids] != [n for n, _ in new_ids]:
            raise BrandingError(f"message order changed while rebranding {entry['from']}")
        mapping = [(old, new, name in rb.keep_messages)
                   for (name, old), (_, new) in zip(old_ids, new_ids)]
        changed = sum(1 for old, new, _ in mapping if old != new)

        for xtb in xtbs:
            original = (base / xtb).read_text(encoding="utf-8")
            generated[base / rb.renamed(xtb)] = rebrand_xtb(original, mapping, rb)

        written = sum(write_if_changed(path, xml.encode("utf-8"), check)
                      for path, xml in generated.items())
        results.append({"from": entry["from"], "to": entry["to"], "messages": len(mapping),
                        "messages_changed": changed, "files": len(generated), "written": written})
    return results


# --------------------------------------------------------------------------
# in_place_strings: Chromium catalogs that the branding arguments do not
# select (generated_resources.grd, components_strings.grd, ...) are rebranded
# where they are. Each run starts from the checkout's committed version of
# every file (git HEAD), so running again gives the same result. The English
# text of changed messages is rewritten in the .grd and .grdp files, and each
# changed message's translation is added to the existing .xtb files under its
# new ID (the old entries stay, unused); translations of unchanged messages
# are rebranded where they are. The list of files is unchanged, so Chromium's
# .gritdeps files stay valid.


def git_show(src: Path, rel: str) -> str:
    result = subprocess.run(["git", "-C", str(src), "show", f"HEAD:{rel}"], capture_output=True)
    if result.returncode != 0:
        raise BrandingError(f"{rel} is not a committed Chromium file: {result.stderr.decode().strip()}")
    return result.stdout.decode("utf-8")


def ids_in_tree(src: Path, files: dict[str, str], grd_rel: str) -> list[tuple[str, str]]:
    with tempfile.TemporaryDirectory() as tmp:
        for rel, text in files.items():
            path = Path(tmp) / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return message_ids(src, Path(tmp) / grd_rel)


def add_translations(original: str, mapping: list[tuple[str, str, bool]], rb: Rebrander) -> str:
    """Rebrand an .xtb in place for the catalog's messages.

    A message whose English text changed has a new ID: its translation is
    added under the new ID (rebranded), and the old entry stays, unused.
    A message whose English text did not change keeps its ID; its existing
    translation is rebranded where it is (translations sometimes name the
    product where the English does not, "Giúp bạn an toàn trên Chrome").
    Messages kept as they are (keep_messages) are left alone, and so is an ID
    that any kept or changed message also uses.
    """
    unchanged = {old for old, new, keep in mapping if old == new and not keep}
    unchanged -= {old for old, new, keep in mapping if old != new or keep}

    def rewrite(m: re.Match) -> str:
        if m.group(1) not in unchanged:
            return m.group(0)
        return f'<translation id="{m.group(1)}"{m.group(2)}>{rb.text(m.group(3))}</translation>'

    original = TRANSLATION_RE.sub(rewrite, original)
    entries: dict[str, list[tuple[str, str]]] = {}
    for m in TRANSLATION_RE.finditer(original):
        entries.setdefault(m.group(1), []).append((m.group(2), m.group(3)))
    added, done = [], set()
    for old_id, new_id, keep in mapping:
        if old_id == new_id or new_id in entries or new_id in done or old_id not in entries:
            continue
        done.add(new_id)
        for attrs, text in entries[old_id]:
            added.append(f'<translation id="{new_id}"{attrs}>{text if keep else rb.text(text)}</translation>')
    if not added:
        return original
    end = original.rindex("</translationbundle>")
    return original[:end] + "\n".join(added) + "\n" + original[end:]


def in_place(src: Path, cfg: dict, check: bool, patched: set[str]) -> list[dict]:
    icfg = cfg.get("in_place_strings")
    if not icfg:
        return []
    rb = Rebrander(icfg, cfg.get("product_names"))
    results = []
    for grd_rel in icfg["catalogs"]:
        pristine: dict[str, str] = {}
        todo = [grd_rel]
        while todo:
            rel = todo.pop()
            if rel in pristine:
                continue
            pristine[rel] = git_show(src, rel)
            folder = os.path.dirname(rel)
            todo += [os.path.normpath(os.path.join(folder, m.group(2)))
                     for m in PART_RE.finditer(pristine[rel])]
        rebranded = {rel: rb.catalog(text, rename=False) for rel, text in pristine.items()}
        old_ids = ids_in_tree(src, pristine, grd_rel)
        new_ids = ids_in_tree(src, rebranded, grd_rel)
        if [n for n, _ in old_ids] != [n for n, _ in new_ids]:
            raise BrandingError(f"message order changed while rebranding {grd_rel}")
        mapping = [(old, new, name in rb.keep_messages)
                   for (name, old), (_, new) in zip(old_ids, new_ids)]

        outputs = dict(rebranded)
        folder = os.path.dirname(grd_rel)
        for m in XTB_FILE_RE.finditer(pristine[grd_rel]):
            xtb = os.path.normpath(os.path.join(folder, m.group(2)))
            pristine[xtb] = git_show(src, xtb)
            outputs[xtb] = add_translations(pristine[xtb], mapping, rb)
        changed = {rel: text for rel, text in outputs.items() if text != pristine[rel]}
        overlap = sorted(set(changed) & patched)
        if overlap:
            raise BrandingError(f"{', '.join(overlap)} is both patched and rebranded; use one")
        written = sum(write_if_changed(src / rel, text.encode("utf-8"), check)
                      for rel, text in outputs.items())
        results.append({"catalog": grd_rel, "messages": len(mapping),
                        "messages_changed": sum(1 for o, n, _ in mapping if o != n),
                        "files": len(changed), "written": written,
                        "changed_files": sorted(changed)})
    return results
