# Say it better

Scores whether Orphic turns a dictation into the text the speaker would have typed: clear, without the rambling, and
still saying what they meant. Every dictation is invented, and nothing leaves the computer.

## How it works

1. macOS `say` speaks each dictation in `cases.jsonl` into a file, without playing it, and Orphic transcribes it. The
   transcripts are saved in `heard.jsonl`, real recognition mistakes included.
2. Orphic takes the transcript through the same steps as a live dictation (`orphic --hear`), with the same time limit. That
   includes the meaning check, the second try, and the simpler text when neither try passes.
3. [`tools/writing_bench`](../../tools/writing_bench/main.blood) checks the result:

| Field | What it asks |
|---|---|
| `keep` | Every name, number and point that was heard is still there |
| `wrong` | Nothing says what the speaker didn't mean |
| `want` | At most two words that neither the speaker nor the wanted texts use, and no new number |
| `gone` | Fillers, repeats and taken-back words are gone |
| `most` | A rambling dictation got short enough |
| `exact`, `shape` | `3 PM`, `$45,000`, lists, paragraphs and email layout, where they belong and nowhere else |

There are 169 short dictations and 42 rambling ones. Rules and prompts may be tuned on the 152 numbered up to 50. The
other 59 are fresh: nothing should be tuned on them. Once someone has, renumber those and write new ones.

## Run it

You need a build that includes the writing engine and a model file, which Orphic downloads in General.

```sh
ROOT="$PWD"; source scripts/lib.sh
"$BLOOD" --db .blood/store build writing_bench.main -o .build/writing-bench
.build/writing-bench --orphic .build/orphic --model "$MODEL"                   # from heard.jsonl
.build/writing-bench --orphic .build/orphic --model "$MODEL" --fresh           # the fresh ones
.build/writing-bench --orphic .build/orphic --model "$MODEL" --show ramble-03  # one result, right or wrong
.build/writing-bench --orphic .build/orphic                                    # basic cleanup, without a model
.build/writing-bench --orphic .build/orphic --check                            # the meaning check on its own
```

Add `--speech "$ASR"` on a Mac to speak and listen again. Run models one at a time, or they slow each other down.
Read what it prints, not only the totals: a list of words can't notice every change of meaning. After changing
`src/polish/`, run the [names benchmark](../words/README.md) too.

## Results, December 28, 2026

M5 Pro MacBook Pro, 48 GB. "Before" is Orphic 0.1.12, which only fixed grammar, punctuation and layout.

| | Short | Rambling | Fresh short | Fresh rambling | All | Median |
|---|---:|---:|---:|---:|---:|---:|
| **Qwen3.5 4B** | 111 of 112 | 24 of 28 | 37 of 37 | 14 of 14 | 97% | 223 ms |
| Qwen3.5 2B | 104 | 21 | 32 | 13 | 89% | 148 ms |
| Before, Qwen3.5 4B | 109 | 16 | 36 | 10 | 90% | 217 ms |
| Basic cleanup on a Mac | 90 | 16 | 24 | 13 | 75% | |
| Basic cleanup elsewhere | 71 | 11 | 18 | 8 | 57% | |

Basic cleanup uses no writing model. On a Mac it has a 29 MB cleanup model, which setup fetches right after the speech
model. Windows and Linux have only the rules so far, which got 42% right before they took out "um" and the words said
again after it.

"All" is what the app shows. It lives in `src/polish/catalog.blood`; change it only from a new run. With the 4B, 95% of
the rewrites were done within 1.4 seconds. About one dictation in six got a second try, and one in 32 ended up as the
simpler text.

### On Windows and Linux

The engine and the models are the same, so the answers are about as good. What differs is the time.

| | Runs on | Short | Rambling | Median | 95% within |
|---|---|---:|---:|---:|---:|
| Windows PC, RTX 3080, 4B | Graphics card | 110 of 112 | 22 of 28 | 162 ms | 0.8 s |
| Linux PC, Threadripper, 2B | Processor | 104 | 22 | 415 ms | 1.7 s |
| Windows laptop, Core Ultra 9 185H, 2B | Processor | 104 | 21 | 813 ms | 3.1 s |

A computer where the model is slow gets more time for each word. Before that, the laptop used the simpler text for 31 of
the 140 dictations. Now it does for 9.

### The meaning check

`--check` gives the check the wanted texts, and the same texts damaged on purpose. On the tuning dictations it stops 13
of 140 good texts, which costs a second try, and lets this much through:

| Damage | Let through |
|---|---:|
| A changed number, name or other word | 0 of 277 |
| An added sentence | 0 of 140 |
| A dropped "maybe" | 0 of 12 |
| An added "not" | 1 of 81 |
| A dropped sentence | 6 of 147 |
| A dropped "not" | 5 of 59 |
| A dropped "only", "if" or "before" | 8 of 36 |

So it catches most changes of meaning, not all.

### Suggestions, December 31, 2026

"So I think we should, um, move the meeting to Friday" came out as "Move the meeting to Friday", because small models
cut "I think we should" as if it were wind-up. The check now asks for a second try when a suggestion became an order or
an "I think" went missing (`src/polish/suggest.blood`), and pastes the simpler text if it is still an order after that.
The 20 `suggest` dictations cover it. They came after the tables above, which don't count them.

| | Right before | Right now |
|---|---:|---:|
| Qwen3.5 4B, 12 for tuning | 9 | 12 |
| Qwen3.5 4B, 8 fresh | 7 | 8 |
| Qwen3.5 2B, 12 for tuning | 9 | 11 |
| Qwen3.5 2B, 8 fresh | 8 | 8 |

With `--check`, 1 of 10 suggestions made into orders gets through, where it was 4. That one is "We should call the plumber.
So please call him today", which says both. The one the 2B still gets wrong is "10am" instead of "10 AM". No more good texts are stopped than before. The other dictations came out
the same, and the median time didn't change.

### Other models

Everything up to about 6 GB that looked promising, with the same prompt, check and second try. This was a trial outside
the app with slightly stricter scoring, so compare the rows only with each other.

| Model | Download | Short | Fresh short | Rambling | Median |
|---|---:|---:|---:|---:|---:|
| **Qwen3.5 4B** | 2.8 GB | 110 of 112 | 37 of 37 | 23 of 28 | 215 ms |
| Qwen3.5 9B | 5.9 GB | 110 | 37 | 22 | 333 ms |
| Granite 4.2 8B | 5.3 GB | 105 | 33 | 23 | 409 ms |
| Gemma 4 E4B | 4.3 GB | 108 | 35 | 22 | 265 ms |
| **Qwen3.5 2B** | 1.3 GB | 103 | 32 | 21 | 123 ms |
| Ministral 3 8B | 5.2 GB | 105 | 30 | 20 | 434 ms |
| K2 Horizon 7B | 5.6 GB | 105 | 34 | 19 | 430 ms |
| K2 Horizon 3.7B | 3.2 GB | 95 | 30 | 19 | 254 ms |
| Apple's built-in model, macOS 27.2 | none | 104 | 30 | 15 | 784 ms |

- **Larger isn't better here.** None of the bigger models beats Qwen3.5 4B, so Orphic doesn't offer one.
- **Apple's model needs no download, but it is weaker and slower.** It only got one try in this trial. Orphic doesn't use it.
- **Every model obeys a dictated request now and then**, and writes the poem instead of typing "write me a poem". The
  check caught those, so no model's text may be pasted without it.

What still goes wrong with the 4B: a very tangled dictation can end up as the simpler text, and "I'm not totally sure"
sometimes goes missing next to an "I think".

Limits: the speech is synthetic and cleaner than a person talking, it's all English, and it was timed on one fast Mac.
