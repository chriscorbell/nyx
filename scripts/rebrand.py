#!/usr/bin/env python3
"""Rewrites an upstream `anomalyco/hex` `blood` checkout from Blood Hex to Nyx, in place.

Run by scripts/sync-upstream.sh on a clean upstream tree, never on our own branch: renaming upstream
before the merge keeps every later merge free of naming conflicts. The internal `hex`, `hex_dsp`,
`hex_asr`, `hex_net` and `hex_host` namespaces are left alone on purpose.

Usage: rebrand.py CHECKOUT_DIR
"""

import pathlib
import re
import subprocess
import sys

BUNDLE_ID = "com.chriscorbell.nyx"

# Credit and license text describes upstream's work and stays word for word.
KEEP_VERBATIM = {"LICENSE"}

# Upstream's publishing setup uses its own servers, signing keys and reviewers.
DROP = (".github/release/", ".github/workflows/release.yml", ".github/CODEOWNERS")

# Upstream's installed beta is another dictation app, so detection lists keep its real identifier.
PROTECTED = ("anomaly.blood-hex",)

RULES = [
    (re.compile(r"com\.kitlangton\.blood-hex"), BUNDLE_ID),
    # C string literals passed with a hand-counted length.
    (re.compile(r'"Blood Hex", 9\b'), '"Nyx", 3'),
    (re.compile(r'"Blood Hex HUD", 13\b'), '"Nyx HUD", 7'),
    (re.compile(r'rpn == 17 && memcmp\(tbuf, "use Blood Hex now", 17\)'), 'rpn == 11 && memcmp(tbuf, "use Nyx now", 11)'),
    # The prompt behind "Copy prompt" in Settings, which tells an agent where the app is.
    (re.compile(r"`/Applications/Hex\.app/Contents/MacOS/hex` \(or `/Applications/Hex\.app/Contents/MacOS/blood-hex`; or"), "`/Applications/Nyx.app/Contents/MacOS/nyx` (or"),
    (re.compile(r'"/Applications/Hex\.app/Contents/MacOS/hex"\n'), '"/Applications/Nyx.app/Contents/MacOS/nyx"\n'),
    (re.compile(r"my local Hex dictation history"), "my local Nyx dictation history"),
    (re.compile(r"BLOOD_HEX"), "NYX"),
    (re.compile(r"Blood[ -]Hex|BloodHex"), "Nyx"),
    # `blood hex_dsp` is the compiler acting on a package, not the product name.
    (re.compile(r"blood hex(?!_)"), "nyx"),
    (re.compile(r"blood[-_]?hex"), "nyx"),
    (re.compile(r"branches: \[blood\]"), "branches: [main]"),
    (re.compile(r"Maintainer: Anomaly <hex@anoma\.ly>"), "Maintainer: Nyx contributors <chriscorbell@users.noreply.github.com>"),
    (re.compile(r"https://anoma\.ly/hex/blood/"), "https://github.com/chriscorbell/nyx"),
]


def rebrand(text: str) -> str:
    for i, word in enumerate(PROTECTED):
        text = text.replace(word, f"\0{i}\0")
    for pattern, replacement in RULES:
        text = pattern.sub(replacement, text)
    for i, word in enumerate(PROTECTED):
        text = text.replace(f"\0{i}\0", word)
    return text


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    root = pathlib.Path(sys.argv[1]).resolve()
    listed = subprocess.check_output(["git", "-C", str(root), "ls-files", "-z"], text=True)
    edited = renamed = dropped = 0
    for rel in filter(None, listed.split("\0")):
        path = root / rel
        if rel.startswith(DROP):
            path.unlink()
            dropped += 1
            continue
        if path.is_symlink() or rel in KEEP_VERBATIM:
            continue
        data = path.read_bytes()
        if b"\0" not in data:
            try:
                old = data.decode("utf-8")
            except UnicodeDecodeError:
                old = None
            if old is not None and (new := rebrand(old)) != old:
                path.write_bytes(new.encode("utf-8"))
                edited += 1
        target = root / rebrand(rel)
        if target != path:
            if target.exists():
                print(f"rebrand.py: {rel} would overwrite {target.relative_to(root)}", file=sys.stderr)
                return 1
            target.parent.mkdir(parents=True, exist_ok=True)
            path.rename(target)
            renamed += 1
    print(f"rebrand.py: {edited} files edited, {renamed} renamed, {dropped} dropped")
    return 0


if __name__ == "__main__":
    sys.exit(main())
