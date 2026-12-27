# Polish benchmark

Scores how well a cleanup method turns dictation into the text the speaker wanted. Every case is
invented. Nothing here comes from a real person, and nothing leaves the computer.

## How it works

1. macOS `say` speaks each case into a file, without playing it. Nyx transcribes the file, so the input
   has real recognition mistakes. The transcripts are saved in `heard.json` and `heard-fresh.json`.
2. A method turns the transcript into finished text.
3. The scorer checks the result against the case:

| Column | Meaning |
|---|---|
| pass | Everything below is right |
| meaning | Facts survived, no number changed, and nothing was added |
| cleaned | Fillers and taken-back words are gone |
| shape | Lists, paragraphs and email layout where they belong, and nowhere else |
| style | Finishing such as `3 PM`, `$45,000` or `Next.js` |
| close, exact | Similarity to the best accepted answer, and how often it's identical |

`cases.py` has 112 cases that prompts and checks may be tuned on. `cases_fresh.py` has 37 that nothing
should be tuned on. Trust the fresh score more. Once someone has tuned on those, move them to
`cases.py` and write new ones.

`guard.py` is the meaning check. It compares the text before and after a rewrite and never sees the
wanted answer. `guard_test.py` damages good answers on purpose and counts what the check catches.

## Run it

You need a Mac, a Nyx build, [llama.cpp](https://github.com/ggml-org/llama.cpp) (tested with
`b13729`) and the model files listed in `run.py`.

```sh
cd evals/polish
python3 run.py hear --nyx "$NYX"          # only after changing cases
python3 run.py rules --nyx "$NYX"         # today's app
python3 run.py model qwen3.5-4b-mtp --server "$LLAMA_SERVER" --models "$MODELS"
python3 run.py --fresh report             # drop --fresh for the tuning cases
python3 guard_test.py
```

Run models one at a time, or the timings interfere with each other.

## Results, December 27, 2026

M5 Pro MacBook Pro, 48 GB. "Checked" means the meaning check ran and rejected rewrites fell back to
today's cleanup. Times cover the model only, after it has loaded and warmed up.

| Method | Tuning cases | Fresh cases | Median | 95th percentile | Files |
|---|---:|---:|---:|---:|---:|
| Speech model, untouched | 55 of 112 | 16 of 37 | | | |
| Today's cleanup (tagger and rules) | 88 | 24 | 3 ms | 7 ms | 33 MB |
| Qwen3.5 4B, checked | 106 | 36 | 235 ms | 836 ms | 3.6 GB |
| Qwen3.5 4B after today's cleanup, checked | 111 | 35 | 294 ms* | 1227 ms* | 3.6 GB |
| Gemma 4 E4B, checked | 107 | 35 | 172 ms | 577 ms | 4.7 GB |
| Gemma 4 E2B, checked | 105 | 30 | 115 ms | 474 ms | 2.9 GB |
| Qwen3.5 2B, checked | 99 | 33 | 155 ms | 610 ms | 1.3 GB |
| Utter's Qwen3 1.7B fine-tune, after cleanup, checked | 103 | 31 | 116 ms | 490 ms | 1.4 GB |

Times are from the fresh cases. *Measured without the draft model, which gives the same text faster.

What it shows:

- **The 4B-class models are a tie.** Qwen3.5 4B and Gemma 4 E4B differ by a case or two, which this many
  cases can't separate. Qwen is the smaller download, so it's the current pick. Gemma E4B is faster.
- **Whether the model should see the raw transcript or today's cleanup is still open.** The cleanup
  can delete "I mean" and leave both versions behind, which hides the correction from the model.
- **Every general model obeyed some dictated requests.** One wrote the poem instead of typing "write me
  a poem". The meaning check caught all of those, so no model output should be pasted without it.
- **The check isn't perfect.** Among the 4B-class results it let through two real changes of meaning. "Make
  the button blue, no, use the primary color" became "make the button blue, or use the primary color",
  and "ask Teresa if she can. Actually, ask Leon" became "ask Teresa to ask Leon". The meaning column
  misses both, so read the failures too (`run.py show NAME`).

Limits: the speech is synthetic and cleaner than a person talking, all of it is English, and it was
timed on one fast Mac. The check's rules were adjusted after the first look at the fresh cases, and
its scores there use the adjusted rules. With the original rules, Qwen3.5 4B after today's cleanup
passed 33 of 37 and Gemma 4 E2B passed 29.

Bugs this found in today's cleanup, both still open:

- "2. Wait 30 seconds" loses "Wait", which it takes for a correction.
- "I'm so, so sorry" becomes "I'm so sorry".
