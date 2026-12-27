#!/usr/bin/env python3
"""Holds the app's Polish (src/polish) to the versions measured here.

  parity.py --nyx PATH    compares the prompt, then runs the app's meaning check and guard.py over every saved
                          model answer, plus answers damaged on purpose
"""
import argparse
import json
import random
import re
import subprocess
import tempfile

import cases
import cases_fresh
import guard_test
from guard import check
from prompts import EXAMPLES, NYX_PROMPT
from run import HERE


def triples():
    seen = set()
    rng = random.Random(7)
    for folder, module in (("results", cases), ("results-fresh", cases_fresh)):
        for path in sorted((HERE / folder).glob("*.json")):
            if "+check" in path.stem:
                continue
            for r in json.loads(path.read_text())["rows"]:
                seen.add((r.get("given", r["heard"]), r["got"], r["heard"]))
        rows = json.loads((HERE / folder / "cleanup-v3.json").read_text())["rows"]
        source, raw = {r["id"]: r["got"] for r in rows}, {r["id"]: r["heard"] for r in rows}
        for case in module.CASES:
            for want in case["want"]:
                seen.add((source[case["id"]], want, raw[case["id"]]))
                for damage in (guard_test.swap_number, guard_test.drop_negation, guard_test.swap_name, guard_test.drop_hedge, guard_test.add_sentence, guard_test.drop_clause, guard_test.swap_word):
                    bad = damage(want, rng)
                    if bad:
                        seen.add((source[case["id"]], bad, raw[case["id"]]))
    return sorted(seen)


def prompt_differs():
    text = (HERE.parent.parent / "src/polish/prompt.blood").read_text(encoding="utf-8")
    in_app = re.findall(r'r#"(.*?)"#', text, re.S)
    return in_app != [NYX_PROMPT] + [part for pair in EXAMPLES for part in pair]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--nyx", required=True)
    args = parser.parse_args()
    if prompt_differs():
        raise SystemExit("the prompt in src/polish/prompt.blood is not the one in prompts.py")
    items = triples()
    with tempfile.NamedTemporaryFile("w", suffix=".jsonl", encoding="utf-8") as f:
        for before, after, raw in items:
            f.write(json.dumps({"before": before, "after": after, "raw": raw}, ensure_ascii=False) + "\n")
        f.flush()
        out = subprocess.run([args.nyx, "--polish-check", f.name], check=True, capture_output=True, text=True).stdout
    records = [json.loads(line) for line in out.splitlines()]
    assert len(records) == len(items), (len(records), len(items))
    different = 0
    for (before, after, raw), record in zip(items, records):
        why = check(before, after, raw)
        if bool(why) != bool(record["why"]):
            different += 1
            if different <= 15:
                print(f"before: {before!r}\nafter:  {after!r}\npython: {why}\nblood:  {record['why']}\n")
    rejected = sum(bool(r["why"]) for r in records)
    print(f"{len(items)} pairs, {rejected} rejected by the app, {different} different verdicts")
    raise SystemExit(1 if different else 0)


if __name__ == "__main__":
    main()
