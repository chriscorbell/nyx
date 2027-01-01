# Writing

Scores how close Orphic's cleanup gets to the text the speaker would have typed: clear, without the rambling, and
still saying what they meant. Every dictation is invented, and nothing leaves the computer.

## How it works

1. macOS `say` speaks each dictation in `cases.jsonl` into a file, without playing it, and Orphic transcribes it. The
   transcripts are saved in `heard.jsonl`, real recognition mistakes included.
2. Orphic takes the transcript through the same steps as a live dictation (`orphic --hear`).
3. [`tools/writing_bench`](../../tools/writing_bench/main.blood) checks the result:

| Field | What it asks |
|---|---|
| `keep` | Every name, number and point that was heard is still there |
| `wrong` | Nothing says what the speaker didn't mean |
| `want` | At most two words that neither the speaker nor the wanted texts use, and no new number |
| `gone` | Fillers, repeats and taken-back words are gone |
| `most` | A rambling dictation got short enough |
| `exact`, `shape` | `3 PM`, `$45,000`, lists, paragraphs and email layout, where they belong and nowhere else |

There are 169 short dictations and 42 rambling ones. Rules may be tuned on the 152 numbered up to 50. The other 59 are
fresh: nothing should be tuned on them. Once someone has, renumber those and write new ones.

The dictations were written for a language model that rewrote the text, which Orphic no longer has. Some ask for more than
cleanup tries to do, such as fixing "them boxes" or cutting a ramble in half, so 100% isn't the goal. What has to hold is
the meaning: `keep`, `wrong` and `want`.

## Run it

You need a build of Orphic and its cleanup model, which setup downloads.

```sh
ROOT="$PWD"; source scripts/lib.sh
"$BLOOD" --db .blood/store build writing_bench.main -o .build/writing-bench
.build/writing-bench --orphic .build/orphic                   # from heard.jsonl
.build/writing-bench --orphic .build/orphic --fresh           # the fresh ones
.build/writing-bench --orphic .build/orphic --show ramble-03  # one result, right or wrong
```

Add `--speech "$ASR"` on a Mac to speak and listen again. Without the cleanup model only the rules run, and the scores are
lower. Read what it prints, not only the totals: a list of words can't notice every change of meaning. After changing
`src/cleanup/`, run the [names benchmark](../words/README.md) too.

## Results, January 1, 2027

Cleanup v3 on a Linux PC, from `heard.jsonl`.

| | Right | Meaning kept |
|---|---:|---:|
| Short | 100 of 124 | 124 of 124 |
| Rambling | 16 of 28 | 27 of 28 |
| Fresh short | 32 of 45 | 45 of 45 |
| Fresh rambling | 13 of 14 | 14 of 14 |
| All | 161 of 211 (76%) | 210 of 211 |

The one marked as a change of meaning kept what was said: "I'm blocked on, well, not blocked, but I'm waiting for".

What cleanup leaves as it was said, in the dictations for tuning:

- **Grammar.** "Me and him was" stays. That is 11 of the 24 short ones it gets wrong.
- **Layout.** Most lists and emails stay one paragraph (10 of the 24).
- **Rambling.** It takes out fillers and repeats, but it doesn't shorten what is left (11 of the 12 rambling ones).

Results from before January 2027, when Orphic had a language model, are in this file's history.

Limits: the speech is synthetic and cleaner than a person talking, and it's all English.
