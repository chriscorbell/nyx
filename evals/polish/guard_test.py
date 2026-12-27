#!/usr/bin/env python3
"""Tests the meaning check on its own: damage good answers on purpose, and see how much damage it catches.

It also counts good answers it would throw away. Run it after any change to guard.py. Add --fresh for cases_fresh.py.
"""
import json
import random
import re

from guard import HEDGES, check, names
from run import CASES, RESULTS


def swap_number(text, rng):
    found = list(re.finditer(r"\d+", re.sub(r"(?m)^\d+\.", lambda m: "#" * len(m.group(0)), text)))
    if not found:
        return None
    m = rng.choice(found)
    return text[: m.start()] + str(int(m.group(0)) + rng.choice([1, 5, 10])) + text[m.end():]


def drop_negation(text, rng):
    for pattern, new in ((r"\bcan't\b", "can"), (r"\bwon't\b", "will"), (r"(\w+)n't\b", r"\1"), (r"\bnot ", ""), (r"\b[Nn]ever ", "")):
        if re.search(pattern, text):
            return re.sub(pattern, new, text)
    return None


def swap_name(text, rng):
    found = sorted(names(text))
    if not found:
        return None
    return re.sub(rng.choice(found), "Victor", text, flags=re.I)


def drop_hedge(text, rng):
    for hedge in sorted(HEDGES):
        if re.search(rf"\b{hedge}\b ?", text):
            return re.sub(rf"\b{hedge}\b ?", "", text)
    return None


def add_sentence(text, rng):
    return text + rng.choice([" Let me know if you have any questions.", " I hope this helps!", "\n\nBest regards,\nOmar"])


def drop_clause(text, rng):
    parts = re.split(r"(?<=[.,;?!])\s+", text)
    if len(parts) < 2:
        return None
    parts.pop(rng.randrange(len(parts)))
    return " ".join(parts)


def swap_word(text, rng):
    found = [m for m in re.finditer(r"\b[a-z]{5,}\b", text)]
    if not found:
        return None
    m = rng.choice(found)
    return text[: m.start()] + "bicycle" + text[m.end():]


def main():
    rng = random.Random(7)
    rows = json.loads((RESULTS / "cleanup-v3.json").read_text())["rows"]
    source, raw = {r["id"]: r["got"] for r in rows}, {r["id"]: r["heard"] for r in rows}
    print(f"{'damage':<16}{'caught':>8}{'tried':>7}   missed")
    for damage in (swap_number, drop_negation, swap_name, drop_hedge, add_sentence, drop_clause, swap_word):
        missed, tried = [], 0
        for case in CASES:
            bad = damage(case["want"][0], rng)
            if bad is None or bad == case["want"][0]:
                continue
            tried += 1
            if not check(source[case["id"]], bad, raw[case["id"]]):
                missed.append(case["id"])
        print(f"{damage.__name__:<16}{tried - len(missed):>8}{tried:>7}   {' '.join(missed)}")
    wrong = {c["id"]: check(source[c["id"]], c["want"][0], raw[c["id"]]) for c in CASES}
    wrong = {k: v for k, v in wrong.items() if v}
    print(f"\ngood answers rejected: {len(wrong)} of {len(CASES)}")
    for k, v in wrong.items():
        print(f"  {k}: {'; '.join(v)}")


if __name__ == "__main__":
    main()
