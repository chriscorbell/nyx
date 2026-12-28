#!/usr/bin/env python3
"""Writes src/words/common.blood from SCOWL, the word lists behind most open-source spell checkers.

    python3 scripts/common-words.py SCOWL_DIR > src/words/common.blood

SCOWL_DIR is an unpacked scowl-2020.12.07.tar.gz from https://wordlist.aspell.net. Words are kept as the
stems that `polish_stem` in src/polish/words.blood makes, so one entry covers "pack", "packs" and "packed".
"""
import os, re, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "evals", "polish"))
import guard

LEVELS = (10, 20, 35, 40, 50)
WIDTH = 480


def load(root, kinds):
    out = set()
    for kind in kinds:
        for level in LEVELS:
            path = os.path.join(root, "final", f"{kind}.{level}")
            if os.path.exists(path):
                with open(path, encoding="latin1") as f:
                    out |= {w.strip().lower() for w in f}
    return {w for w in out if re.fullmatch("[a-z]+", w)}


def block(name, doc, words):
    lines, line = [], ""
    for w in sorted(words):
        if line and len(line) + 1 + len(w) > WIDTH:
            lines.append(line)
            line = w
        else:
            line = f"{line} {w}" if line else w
    lines.append(line)
    return f"/// {doc}\npriv const {name}: str = \"" + "\n".join(lines) + '"\n'


def main():
    root = sys.argv[1]
    words = load(root, ("english-words", "american-words"))
    names = load(root, ("english-proper-names", "american-proper-names", "english-upper", "american-upper")) - words
    print("/// Ordinary English words and common names, for telling \"packs\" from a coworker called Pax.")
    print("/// Written by scripts/common-words.py from SCOWL, copyright 2000-2018 by Kevin Atkinson; the notice is in")
    print("/// THIRD_PARTY_NOTICES.md. Both lists are lowercase and sorted.")
    print("namespace hex\n")
    print(block("COMMON_STEMS", "Stems of the words most people know.", {guard.stem(w) for w in words}))
    print(block("COMMON_NAMES", "First names, surnames and places that aren't also ordinary words.", names), end="")


main()
