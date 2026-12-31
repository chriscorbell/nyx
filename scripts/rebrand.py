#!/usr/bin/env python3
"""Rewrites an upstream `anomalyco/hex` `blood` checkout from Blood Hex to Orphic, in place.

Run by scripts/sync-upstream.sh on a clean upstream tree, never on our own branch: renaming upstream
before the merge keeps every later merge free of naming conflicts. The internal `hex`, `hex_dsp`,
`hex_asr`, `hex_net` and `hex_host` namespaces are left alone on purpose.

Usage: rebrand.py CHECKOUT_DIR
"""

import pathlib
import re
import subprocess
import sys

BUNDLE_ID = "com.chriscorbell.orphic"

# Credit and license text describes upstream's work and stays word for word.
KEEP_VERBATIM = {"LICENSE"}

# Upstream's publishing setup uses its own servers, signing keys and reviewers.
DROP = (".github/release/", ".github/workflows/release.yml", ".github/CODEOWNERS")

# Upstream's installed beta is another dictation app, so detection lists keep its real identifier.
PROTECTED = ("anomaly.blood-hex",)

RULES = [
    (re.compile(r"com\.kitlangton\.blood-hex"), BUNDLE_ID),
    # C string literals passed with a hand-counted length.
    (re.compile(r'"Blood Hex", 9\b'), '"Orphic", 6'),
    (re.compile(r'"Blood Hex HUD", 13\b'), '"Orphic HUD", 10'),
    (re.compile(r'rpn == 17 && memcmp\(tbuf, "use Blood Hex now", 17\)'), 'rpn == 14 && memcmp(tbuf, "use Orphic now", 14)'),
    # The prompt behind "Copy prompt" in Settings, which tells an agent where the app is.
    (re.compile(r"`/Applications/Hex\.app/Contents/MacOS/hex` \(or `/Applications/Hex\.app/Contents/MacOS/blood-hex`; or"), "`/Applications/Orphic.app/Contents/MacOS/orphic` (or"),
    (re.compile(r'"/Applications/Hex\.app/Contents/MacOS/hex"\n'), '"/Applications/Orphic.app/Contents/MacOS/orphic"\n'),
    (re.compile(r"my local Hex dictation history"), "my local Orphic dictation history"),
    (re.compile(r"BLOOD_HEX"), "ORPHIC"),
    (re.compile(r"Blood[ -]Hex|BloodHex"), "Orphic"),
    # "Hex" where it means this app. It stays where it means the other app, which Orphic can import from.
    (re.compile(r"\bHex (?=(?:Screenshot|Recording|Meetings|Annotation|editor|contact sheet|config object|is up to date|is still recording|is recording)\b)"), "Orphic "),
    (re.compile(r"\bHex (?=\$\{cap_kind_label)"), "Orphic "),
    (re.compile(r"(?<=Open in )Hex\b|(?<=open )Hex(?= again)"), "Orphic"),
    (re.compile(r'(?<=@")Hex(?=")'), "Orphic"),
    (re.compile(r"\[hex-annotate\b"), "[orphic-annotate"),
    (re.compile(r"\bhex-meetings\b"), "orphic-meetings"),
    # The names of the dictation pill's styles.
    (re.compile(r'"Hex (?=(?:Pearl|Ember)")'), '"'),
    (re.compile(r"(?<= · )HEX (?=PEARL|EMBER)"), ""),
    (re.compile(r"warm pearl phosphor · exact Hex physics"), "warm pearl phosphor"),
    (re.compile(r"warm pearl · Hex match"), "warm pearl · original"),
    # `blood hex_dsp` is the compiler acting on a package, not the product name.
    (re.compile(r"blood hex(?!_)"), "orphic"),
    (re.compile(r"blood[-_]?hex"), "orphic"),
    (re.compile(r"branches: \[blood\]"), "branches: [main]"),
    (re.compile(r"Maintainer: Anomaly <hex@anoma\.ly>"), "Maintainer: Orphic contributors <chriscorbell@users.noreply.github.com>"),
    (re.compile(r"https://anoma\.ly/hex/blood/"), "https://github.com/chriscorbell/orphic"),
]


# Exact text the app shows. These name products Orphic has nothing to do with, or a file type only Hex uses.
WORDING = {
    # Sending a screen annotation to a coding agent's session.
    '"Checking OpenCode…"': '"Checking sessions…"',
    '"OpenCode offline"': '"No sessions found"',
    '"Couldn\'t undo (OpenCode unreachable)"': '"Couldn\'t undo (session unreachable)"',
    '"Choose an OpenCode session"': '"Choose a session"',
    '"No active OpenCode sessions", "Start OpenCode locally and refresh."': '"No active sessions", "Start one on this computer, then refresh."',
    '"Checking OpenCode sessions…"': '"Checking sessions…"',
    '"Refreshing OpenCode sessions…"': '"Refreshing sessions…"',
    '"OpenCode loopback unreachable; queued for retry"': '"Session unreachable; queued for retry"',
    '"OpenCode loopback unreachable; failed to save retry record"': '"Session unreachable; failed to save retry record"',
    '"Invalid OpenCode endpoint"': '"Invalid session server address"',
    '"Could not reach OpenCode server"': '"Could not reach the session server"',
    '"OpenCode server not reachable"': '"Session server not reachable"',
    '"Could not refresh OpenCode sessions"': '"Could not refresh sessions"',
    '"No active OpenCode sessions found"': '"No active sessions found"',
    # Vocabulary export. `.hexwords` files are JSON, and importing one still works.
    '"square.and.arrow.up", ".hexwords"': '"square.and.arrow.up", "JSON"',
    '"Export Vocabulary (.hexwords)", "vocabulary.hexwords", "hexwords"': '"Export Vocabulary", "vocabulary.json", "json"',
    'term(s) to .hexwords"': 'term(s) to JSON"',
    '"Could not export .hexwords file."': '"Could not export JSON file."',
    "import a CSV or .hexwords file.": "import a CSV or JSON file.",
    '"invalid or unsupported .hexwords v1 JSON"': '"invalid or unsupported vocabulary JSON"',
    "Try “open code” → “OpenCode”": "Try “next js” → “Next.js”",
    # Messages in the typing game during setup, and sample data for screenshots.
    'from: "Dax", place: "#opencode", slack: true, body: "can you look at the effect PR before 5"': 'from: "Lena", place: "#eng", slack: true, body: "can you look at my PR before 5"',
    'from: "Adam", place: "#hex", slack: true, body: "hex just typed my standup into figma"': 'from: "Omar", place: "#eng", slack: true, body: "the bot just typed my standup into figma"',
    'from: "Frank", place: "#hex"': 'from: "Kai", place: "#eng"',
    'app_bundle: "com.anomaly.opencode", model_name: model_label.clone()': 'app_bundle: "com.mitchellh.ghostty", model_name: model_label.clone()',
    'st.rules = parse_replacements_setting("open code=>OpenCode\\norphic=>Orphic': 'st.rules = parse_replacements_setting("next js=>Next.js\\norphic=>Orphic',
}


def rebrand(text: str) -> str:
    for i, word in enumerate(PROTECTED):
        text = text.replace(word, f"\0{i}\0")
    for pattern, replacement in RULES:
        text = pattern.sub(replacement, text)
    for shown, replacement in WORDING.items():
        text = text.replace(shown, replacement)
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
