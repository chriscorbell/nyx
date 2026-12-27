#!/usr/bin/env python3
"""Removes the tests named in scripts/dropped-tests.txt from a checkout, in place.

We cut upstream tests that don't earn their run time. Upstream still ships them, so
scripts/sync-upstream.sh runs this on upstream's tree before every merge. A dropped test then stays
gone, even when upstream has edited it. To drop another test, add it to the list and run this on our
own tree.

The list has a file path on its own line, then the titles of the tests to drop, indented. A helper
that only dropped tests used goes with them, and so does a test file with no tests left.

Usage: drop_tests.py CHECKOUT_DIR
"""

import pathlib
import re
import sys
from collections import Counter

LIST = pathlib.Path(__file__).with_name("dropped-tests.txt")
TEST = re.compile(r'test "((?:[^"\\]|\\.)*)"')
HELPER = re.compile(r"priv (?:fn|const|struct|enum) (\w+)")
WORD = re.compile(r"\w+")
TOP_LEVEL = re.compile(r"(test |priv |pub |fn |const |struct |enum |@|//)")


def read_list() -> dict[str, list[str]]:
    wanted: dict[str, list[str]] = {}
    path = ""
    for line in LIST.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        if line[0].isspace():
            wanted[path].append(line.strip())
        else:
            path = line.strip()
            wanted[path] = []
    return wanted


def item_end(lines: list[str], start: int) -> int:
    """The line after a top-level item. A `}` in column 0 only ends it if another item follows."""
    first = lines[start].rstrip()
    if first.endswith("}") or (first.startswith("priv const") and not first.endswith(("[", "{", "("))):
        return start + 1
    if first.endswith("["):
        return next(i for i in range(start + 1, len(lines)) if lines[i].startswith("]")) + 1
    for i in range(start + 1, len(lines)):
        if lines[i].rstrip() == "}":
            rest = next((line for line in lines[i + 1 :] if line.strip()), "//")
            if TOP_LEVEL.match(rest):
                return i + 1
    raise SystemExit(f"drop_tests.py: no end found for: {lines[start]}")


def cut(lines: list[str], start: int) -> None:
    """Removes the item at `start` with its comments and attributes, leaving one blank line."""
    end = item_end(lines, start)
    while start > 0 and lines[start - 1].startswith(("//", "@")):
        start -= 1
    while end < len(lines) and not lines[end].strip():
        end += 1
    while start > 0 and not lines[start - 1].strip():
        start -= 1
    lines[start:end] = [""] if start > 0 and end < len(lines) else []


def drop(text: str, titles: list[str]) -> tuple[str, list[str]]:
    lines = text.rstrip("\n").split("\n")
    missing = []
    for title in titles:
        at = next((i for i, line in enumerate(lines) if (m := TEST.match(line)) and m[1] == title), None)
        if at is None:
            missing.append(title)
        else:
            cut(lines, at)
    return "\n".join(lines) + "\n", missing


def drop_helpers(root: pathlib.Path, before: dict[pathlib.Path, str]) -> None:
    """Removes helpers that something used before the cut and nothing uses now.

    A namespace spans folders, so any file in the checkout may use a helper.
    """
    sources = (p for p in root.glob("[!.]*/**/*.blood") if p.is_file() and p.relative_to(root).parts[0] != "pkg")
    words = {path: Counter(WORD.findall(path.read_text(encoding="utf-8"))) for path in sources}
    total = sum(words.values(), Counter())
    again = True
    while again:
        again = False
        for path, old in before.items():
            text = path.read_text(encoding="utf-8")
            lines = text.rstrip("\n").split("\n")
            used = Counter(WORD.findall(old))
            names = [name for name in HELPER.findall(text) if total[name] == 1 < used[name]]
            for name in names:
                cut(lines, next(i for i, line in enumerate(lines) if re.match(rf"priv \w+ {name}\b", line)))
            if names:
                again = True
                path.write_text("\n".join(lines) + "\n", encoding="utf-8")
                now = Counter(WORD.findall(path.read_text(encoding="utf-8")))
                total += now - words[path]
                total -= words[path] - now
                words[path] = now


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    root = pathlib.Path(sys.argv[1]).resolve()
    dropped = files = 0
    changed: dict[pathlib.Path, str] = {}  # path -> its text before the cut
    for rel, titles in read_list().items():
        path = root / rel
        if not path.is_file():
            continue
        before = path.read_text(encoding="utf-8")
        after, missing = drop(before, titles)
        dropped += len(titles) - len(missing)
        for title in missing if len(missing) < len(titles) else []:
            print(f"drop_tests.py: {rel} has no test named: {title}", file=sys.stderr)
        if after == before:
            continue
        path.write_text(after, encoding="utf-8")
        changed[path] = before
    drop_helpers(root, changed)
    for path in changed:
        if path.name.endswith("_tests.blood") and not re.search(r"^(test|priv|pub) ", path.read_text(encoding="utf-8"), re.M):
            path.unlink()
            files += 1
    print(f"drop_tests.py: {dropped} tests dropped, {files} empty files removed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
