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

Cleanup v3 on a Linux PC, from `heard.jsonl`. "Before" is the first version without a language model, before the rules
for lists, emails, amounts and false starts.

| | Right | Before | Meaning kept | Before |
|---|---:|---:|---:|---:|
| Short | 112 of 124 | 100 | 124 of 124 | 124 |
| Rambling | 16 of 28 | 16 | 27 of 28 | 27 |
| Fresh short | 34 of 45 | 32 | 45 of 45 | 45 |
| Fresh rambling | 13 of 14 | 13 | 14 of 14 | 14 |
| All | 175 of 211 (83%) | 161 (76%) | 210 of 211 | 210 |

The rules were written from the dictations for tuning, so go by the fresh ones for what to expect: 47 of 59, from 45. Only
their totals were looked at.

A first version of these rules got 19 of the rambling ones by cutting more, and a review found sentences where that cost
a "not", a name or a promise. A false start now goes only when all of it is said again right after, and "okay so" stays
when a yes or a promise follows. That gave back three rambling dictations and no fresh ones.

What cleanup leaves as it was said, in the dictations for tuning:

- **Grammar.** "Me and him was" stays. That is 11 of the 12 short ones it gets wrong. In the other one, something is ordered
  and then taken back a sentence later.
- **Rambling.** It takes out fillers, repeats and false starts, but it doesn't shorten what is left (11 of the 12 rambling
  ones it gets wrong).
- **What was taken back out loud.** "I'm blocked on, well, not blocked, but" stays as it was said. The score counts that as
  a changed meaning, because the words "I'm blocked" are still there.

### Time

From what was heard to what gets pasted, per dictation, on the same PC, a fast desktop. It is the time between two lines that
`orphic --hear` prints, the best of 7 runs for each dictation. Speech recognition isn't in it.

| | Median | 95% are under | Slowest |
|---|---:|---:|---:|
| These 211 dictations | 3.9 ms | 6.1 ms | 6.5 ms |
| Before | 6.0 ms | 11.2 ms | 12.2 ms |
| The 97 sentences of the names benchmark | 2.1 ms | 3.7 ms | 3.8 ms |
| Before | 5.1 ms | 5.4 ms | 5.6 ms |

Nearly all of it is the cleanup model. The rules take about 0.3 ms. The median moves by about half a millisecond from one
run to the next.

Results from before January 2027, when Orphic had a language model, are in this file's history.

Limits: the speech is synthetic and cleaner than a person talking, and it's all English.
