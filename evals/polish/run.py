#!/usr/bin/env python3
"""Polish benchmark: how well does a cleanup method turn dictation into the text the speaker wanted?

  run.py hear  --nyx PATH             speak every case with macOS `say` (to files, silently), transcribe it with
                                      Nyx, and save what the speech model heard to heard.json
  run.py rules --nyx PATH             score today's app: raw text, text rules, and rules plus Cleanup v3
  run.py model NAME --server PATH --models DIR
                                      score one local model from MODELS through llama-server on this computer
                                      (--after cleanup-v3 runs it on the output of today's cleanup)
  run.py guard NAME...                redo the meaning check on saved results, without running the model
  run.py report [--split dev|test]    print the table for everything in results/
  run.py show NAME [--all]            print a method's misses next to what was wanted

Add --fresh to any of them to use cases_fresh.py, which nothing has been tuned on.
Standard library only, and it runs on the Python that ships with Xcode. Nothing leaves the computer.
"""
import argparse
import difflib
import json
import pathlib
import re
import socket
import statistics
import subprocess
import sys
import tempfile
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import cases
import cases_fresh
from guard import check
from prompts import EXAMPLES, NYX_PROMPT, UTTER_PROMPT

HERE = pathlib.Path(__file__).resolve().parent
FRESH = "--fresh" in sys.argv
CASES = (cases_fresh if FRESH else cases).CASES
RESULTS = HERE / ("results-fresh" if FRESH else "results")
HEARD = HERE / ("heard-fresh.json" if FRESH else "heard.json")
VOICES = ["Samantha", "Daniel", "Karen", "Moira"]

# name: (file, prompt style, extra llama-server flags)
NGRAM = ["--spec-type", "ngram-simple", "--spec-ngram-simple-size-n", "3", "--spec-ngram-simple-size-m", "16"]
MODELS = {
    "qwen3.5-0.8b": ("Qwen3.5-0.8B-Q8_0.gguf", "nyx", NGRAM),
    "qwen3.5-2b": ("Qwen3.5-2B-Q4_K_M.gguf", "nyx", NGRAM),
    "qwen3.5-4b": ("Qwen3.5-4B-Q4_K_M.gguf", "nyx", NGRAM),
    "qwen3.5-4b-mtp": ("Qwen3.5-4B-Q4_K_M.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-model", "mtp-Qwen3.5-4B-Q8_0.gguf", "--spec-draft-n-max", "6"]),
    # These files have the draft layers built in, so there's no second download.
    "qwen3.5-4b-one-file": ("Qwen3.5-4B-MTP-Q4_K_M.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-n-max", "6"]),
    "qwen3.5-9b-one-file": ("Qwen3.5-9B-MTP-Q4_K_M.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-n-max", "6"]),
    "qwen3.5-0.8b-one-file": ("Qwen3.5-0.8B-MTP-Q8_0.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-n-max", "6"]),
    "qwen3.5-2b-one-file": ("Qwen3.5-2B-MTP-Q4_K_M.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-n-max", "6"]),
    "gemma-4-e4b": ("gemma-4-E4B-it-Q4_0.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-model", "mtp-gemma-4-E4B-it-Q8_0.gguf", "--spec-draft-n-max", "6", "--swa-full"]),
    "granite-4.2-3b": ("granite-4.2-3b-Q4_K_M.gguf", "nyx", NGRAM),
    "gemma-4-e2b": ("gemma-4-E2B-it-Q4_0.gguf", "nyx", ["--spec-type", "draft-mtp", "--spec-draft-model", "mtp-gemma-4-E2B-it-Q4_0.gguf", "--swa-full"]),
    "utter-qwen-1.7b": ("utter-dictation-cleanup-qwen-q6_k.gguf", "utter", NGRAM),
    "utter-gemma-e2b": ("utter-dictation-cleanup-gemma-q6_k.gguf", "utter", ["--spec-type", "draft-mtp", "--spec-draft-model", "mtp-gemma-4-E2B-it-Q4_0.gguf", "--swa-full"]),
}


def split_of(case):
    """Prompts are tuned on dev only; test is what gets reported. Alternating keeps categories balanced."""
    return "dev" if int(case["id"].rsplit("-", 1)[1]) % 2 else "test"


# Scoring --------------------------------------------------------------------------------------------
TOKEN = re.compile(r"[A-Za-z0-9$%@.']*[A-Za-z0-9%]|[^\sA-Za-z0-9]")
ITEM = re.compile(r"^\s*(?:[-*•]|\d+[.)])\s+\S", re.M)


def plain(text):
    return text.replace("\u2019", "'").replace("\u2018", "'").replace("\u201c", '"').replace("\u201d", '"').strip()


def words(text):
    text = re.sub(r"(?<=\d),(?=\d{3})", "", plain(text).lower().replace("'", ""))
    return re.findall(r"[a-z0-9]+", text)


NUMBER_WORDS = {w: str(n) for n, w in enumerate(
    "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty".split())}
NUMBER_WORDS.update({w: str(n) for n, w in enumerate("zeroth first second third fourth fifth sixth seventh eighth ninth tenth".split())})


def numbers(text):
    """Every number in the text, spelled out or not, as digits. List markers and the :00 of a full hour don't count."""
    text = re.sub(r"(?m)^\s*\d+[.)]\s", "", plain(text)).replace(":00", "")
    found = set()
    for w in words(text):
        digits = re.match(r"\d+", w)
        if digits or w in NUMBER_WORDS:
            found.add(digits.group(0) if digits else NUMBER_WORDS[w])
    return found


def similarity(got, want):
    """1.0 means the same words, capitals and punctuation. Line breaks count too."""
    a, b = (TOKEN.findall(plain(t).replace("\n\n", " ¶ ").replace("\n", " ↵ ")) for t in (got, want))
    return difflib.SequenceMatcher(None, a, b, autojunk=False).ratio()


def shape_ok(shape, text):
    items = len(ITEM.findall(text))
    if shape == "flat":
        return items == 0
    if shape.startswith("list:"):
        return items >= int(shape[5:])
    if shape.startswith("paras:"):
        return len([p for p in re.split(r"\n\s*\n", text) if p.strip()]) >= int(shape[6:])
    return True


def score(case, heard, got):
    got = plain(got)
    # A word the speech model never heard can't be kept, so only facts that reached the input count.
    keep = [p for p in case["keep"] if re.search(p, heard, re.I) or re.search(p, got, re.I)]
    known = set(words(case["said"])) | set(words(heard))
    for want in case["want"]:
        known |= set(words(want))
    lost = [p for p in keep if not re.search(p, got, re.I)]
    left = [p for p in case["drop"] if re.search(p, got, re.I)]
    added = [w for w in words(got) if w not in known and not w[0].isdigit()]
    known_numbers = numbers(heard) | numbers(case["said"]).union(*(numbers(w) for w in case["want"]))
    new_numbers = sorted(numbers(got) - known_numbers)
    return {
        "lost": lost,
        "left": left,
        "added": added,
        "new_numbers": new_numbers,
        "shape": shape_ok(case["shape"], got),
        "style": [p for p in case["style"] if not re.search(p, got)],
        "sim": round(max(similarity(got, w) for w in case["want"]), 3),
        "exact": any(plain(w) == got for w in case["want"]),
    }


def meaning_ok(s):
    return not s["lost"] and not s["new_numbers"] and len(s["added"]) < 3


def passed(s):
    return meaning_ok(s) and not s["left"] and s["shape"] and not s["style"]


def save(name, rows, note=""):
    RESULTS.mkdir(exist_ok=True)
    (RESULTS / f"{name}.json").write_text(json.dumps({"name": name, "note": note, "rows": rows}, indent=1, ensure_ascii=False))
    print_table([name])


def rows_for(outputs, heard, timings=None, given=None):
    return [
        {"id": c["id"], "heard": heard[c["id"]], "given": (given or heard)[c["id"]], "got": outputs[c["id"]], "ms": (timings or {}).get(c["id"])}
        for c in CASES
    ]


# Input ----------------------------------------------------------------------------------------------
def cmd_hear(args):
    def one(pair):
        index, case = pair
        with tempfile.TemporaryDirectory() as tmp:
            wav = f"{tmp}/a.wav"
            subprocess.run(["say", "-v", VOICES[index % len(VOICES)], "-o", wav, "--file-format=WAVE", "--data-format=LEI16@16000", case["said"]], check=True)
            out = subprocess.run([args.nyx, "--transcribe-wav", wav], check=True, capture_output=True, text=True).stdout
        return case["id"], out

    with ThreadPoolExecutor(3) as pool:
        raw = dict(pool.map(one, enumerate(CASES)))
    heard = {}
    for id, out in raw.items():
        match = re.search(r"(?m)^transcript: (.*)$", out)
        if not match:
            sys.exit(f"could not find the transcript for {id} in:\n{out}")
        heard[id] = match.group(1).strip()
    HEARD.write_text(json.dumps(heard, indent=1, ensure_ascii=False) + "\n")
    print(f"wrote {len(heard)} transcripts to {HEARD}")


def load_heard():
    heard = json.loads(HEARD.read_text())
    missing = [c["id"] for c in CASES if c["id"] not in heard]
    if missing:
        sys.exit(f"heard.json has no text for {missing}; run `run.py hear` again")
    return heard


# Methods --------------------------------------------------------------------------------------------
def cmd_rules(args):
    heard = load_heard()
    with tempfile.NamedTemporaryFile("w", suffix=".txt") as f:
        f.write("\n".join(heard[c["id"]] for c in CASES))
        f.flush()
        proc = subprocess.run([args.nyx, "--clean-text", f.name], check=True, capture_output=True, text=True)
    records = [json.loads(line) for line in proc.stdout.splitlines()]
    assert len(records) == len(CASES), (len(records), proc.stderr)
    by_id = {c["id"]: r for c, r in zip(CASES, records)}
    save("raw", rows_for(heard, heard), "speech model output, untouched")
    save("rules", rows_for({k: r["rules"] for k, r in by_id.items()}, heard), "text rules only")
    ran = sum(r["model_ran"] for r in records)
    if ran:
        save("cleanup-v3", rows_for({k: r["cleaned"] for k, r in by_id.items()}, heard, {k: r["model_us"] / 1000 for k, r in by_id.items()}),
             f"today's Mac cleanup: tagger plus rules; the tagger ran on {ran} of {len(records)}")
    else:
        print("Cleanup v3 did not run here:", proc.stderr.strip())


def messages(style, text):
    if style == "utter":
        return [{"role": "system", "content": UTTER_PROMPT}, {"role": "user", "content": text}]
    out = [{"role": "system", "content": NYX_PROMPT}]
    for said, want in EXAMPLES:
        out += [{"role": "user", "content": said}, {"role": "assistant", "content": want}]
    return out + [{"role": "user", "content": text}]


def ask(port, style, text):
    body = {
        "messages": messages(style, text), "temperature": 0, "cache_prompt": True,
        "max_tokens": 80 + 2 * len(text.split()) * 2, "chat_template_kwargs": {"enable_thinking": False},
    }
    req = urllib.request.Request(f"http://127.0.0.1:{port}/v1/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
    start = time.perf_counter()
    with urllib.request.urlopen(req, timeout=60) as res:
        reply = json.load(res)
    ms = (time.perf_counter() - start) * 1000
    return reply["choices"][0]["message"]["content"].strip(), ms


def save_guarded(name):
    """The same outputs after the meaning check: a rewrite it rejects is replaced by today's cleanup."""
    data = json.loads((RESULTS / f"{name}.json").read_text())
    simpler = {r["id"]: r["got"] for r in json.loads((RESULTS / "cleanup-v3.json").read_text())["rows"]}
    rejected = {}
    for row in data["rows"]:
        why = check(row.get("given", row["heard"]), row["got"], row["heard"])
        if why:
            rejected[row["id"]] = why
            row["got"] = simpler[row["id"]]
        row["rejected"] = why
    save(f"{name}+check", data["rows"], data["note"] + f"; meaning check rejected {len(rejected)}")
    return rejected


def cmd_guard(args):
    for name in args.names:
        rejected = save_guarded(name)
        for id, why in rejected.items():
            print(f"  {id}: {'; '.join(why)}")


def cmd_model(args):
    file, style, flags = MODELS[args.name]
    heard = load_heard()
    given = heard
    if args.after:
        given = {r["id"]: r["got"] for r in json.loads((RESULTS / f"{args.after}.json").read_text())["rows"]}
    models = pathlib.Path(args.models)
    flags = [str(models / f) if f.endswith(".gguf") else f for f in flags]
    if args.no_spec:
        flags = []
    if args.draft_max:
        flags += ["--spec-draft-n-max", args.draft_max]
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    log = open(RESULTS.parent / f"server-{args.name}.log", "w") if args.log else subprocess.DEVNULL
    cmd = [args.server, "-m", str(models / file), "--host", "127.0.0.1", "--port", str(port), "-c", "4096", "-np", "1", "-ngl", "99", "--jinja", *flags]
    start = time.perf_counter()
    server = subprocess.Popen(cmd, stdout=log, stderr=log)
    try:
        while True:
            if server.poll() is not None:
                sys.exit(f"llama-server quit with {server.returncode}; try --log")
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/health", timeout=2) as res:
                    if res.status == 200:
                        break
            except OSError:
                time.sleep(0.05)
        load_s = time.perf_counter() - start
        for _ in range(3):  # the first requests fill the prompt cache and warm the GPU
            ask(port, style, "So this is a, um, warm up sentence.")
        outputs, timings = {}, {}
        for case in CASES:
            outputs[case["id"]], timings[case["id"]] = ask(port, style, given[case["id"]])
        # `footprint` counts GPU buffers too, which `ps` leaves out on a Mac.
        usage = subprocess.run(["footprint", "-p", str(server.pid)], capture_output=True, text=True).stdout
        memory = re.search(r"Footprint: ([\d.]+ \w+)", usage)
    finally:
        server.terminate()
        server.wait()
    name = args.name + (f"-{args.tag}" if args.tag else "") + (f"@{args.after}" if args.after else "")
    save(name, rows_for(outputs, heard, timings, given), f"{file}, {style} prompt, loaded in {load_s:.1f} s, {memory.group(1) if memory else 'unknown'} of memory")
    save_guarded(name)


# Reports --------------------------------------------------------------------------------------------
def percentile(values, p):
    values = sorted(values)
    return values[min(len(values) - 1, int(len(values) * p))]


def print_table(names, split=None):
    cats = {c["id"]: c for c in CASES}
    print(f"{'method':<40}{'pass':>7}{'meaning':>9}{'cleaned':>9}{'shape':>7}{'style':>7}{'close':>7}{'exact':>7}{'p50 ms':>8}{'p95 ms':>8}")
    for name in names:
        rows = [r for r in json.loads((RESULTS / f"{name}.json").read_text())["rows"] if r["id"] in cats and (not split or split_of(cats[r["id"]]) == split)]
        # Re-score saved text, so a change to the scorer applies to every method alike.
        scores = [(cats[r["id"]], score(cats[r["id"]], r["heard"], r["got"])) for r in rows]

        def share(items):
            items = list(items)
            return f"{100 * sum(items) / len(items):.0f}%" if items else "-"

        ms = [r["ms"] for r in rows if r["ms"] is not None]
        print(f"{name:<40}{share(passed(s) for _, s in scores):>7}{share(meaning_ok(s) for _, s in scores):>9}"
              f"{share(not s['left'] for c, s in scores if c['drop']):>9}{share(s['shape'] for c, s in scores if c['shape']):>7}"
              f"{share(not s['style'] for c, s in scores if c['style']):>7}{statistics.mean(s['sim'] for _, s in scores):>7.3f}"
              f"{share(s['exact'] for _, s in scores):>7}"
              + (f"{statistics.median(ms):>8.0f}{percentile(ms, .95):>8.0f}" if ms else f"{'-':>8}{'-':>8}"))


def cmd_report(args):
    names = sorted(p.stem for p in RESULTS.glob("*.json"))
    print_table(names, args.split)
    print("\npass rate by kind of dictation")
    kinds = sorted({c["cat"] for c in CASES})
    print(f"{'method':<40}" + "".join(f"{k:>9}" for k in kinds))
    for name in names:
        rows = {r["id"]: r for r in json.loads((RESULTS / f"{name}.json").read_text())["rows"]}
        line = f"{name:<40}"
        for kind in kinds:
            mine = [c for c in CASES if c["cat"] == kind and (not args.split or split_of(c) == args.split) and c["id"] in rows]
            line += f"{100 * sum(passed(score(c, rows[c['id']]['heard'], rows[c['id']]['got'])) for c in mine) / len(mine):>8.0f}%"
        print(line)


def cmd_show(args):
    rows = {r["id"]: r for r in json.loads((RESULTS / f"{args.name}.json").read_text())["rows"]}
    for case in CASES:
        row = rows[case["id"]]
        s = score(case, row["heard"], row["got"])
        if (passed(s) and not args.all) or (args.split and split_of(case) != args.split):
            continue
        why = {k: v for k, v in s.items() if k in ("lost", "left", "added", "new_numbers", "style") and v}
        print(f"--- {case['id']} ({split_of(case)}) {why}{'' if s['shape'] else ' WRONG SHAPE'}\nheard: {row['heard']}\ngot:   {row['got']}\nwant:  {case['want'][0]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fresh", action="store_true", help="use cases_fresh.py")
    sub = parser.add_subparsers(required=True)
    for name, fn in (("hear", cmd_hear), ("rules", cmd_rules)):
        p = sub.add_parser(name)
        p.add_argument("--nyx", required=True)
        p.set_defaults(fn=fn)
    p = sub.add_parser("model")
    p.add_argument("name", choices=MODELS)
    p.add_argument("--server", required=True)
    p.add_argument("--models", required=True)
    p.add_argument("--after", help="feed the model another method's output instead of the raw transcript, e.g. cleanup-v3")
    p.add_argument("--no-spec", action="store_true", help="leave speculative decoding off")
    p.add_argument("--draft-max", help="override --spec-draft-n-max")
    p.add_argument("--tag", help="save under NAME-TAG, to compare prompts or flags")
    p.add_argument("--log", action="store_true")
    p.set_defaults(fn=cmd_model)
    p = sub.add_parser("guard", help="redo the meaning check on saved results")
    p.add_argument("names", nargs="+")
    p.set_defaults(fn=cmd_guard)
    p = sub.add_parser("report")
    p.add_argument("--split", choices=["dev", "test"])
    p.set_defaults(fn=cmd_report)
    p = sub.add_parser("show")
    p.add_argument("name")
    p.add_argument("--split", choices=["dev", "test"])
    p.add_argument("--all", action="store_true")
    p.set_defaults(fn=cmd_show)
    args = parser.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
