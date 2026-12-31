# Meeting summary benchmark

Scores the summaries Orphic writes for eleven invented meetings. Nothing here comes from a real person, and nothing leaves the computer.

## How it works

1. `cases/*.txt` are the transcripts, one line per turn. The meetings were read aloud by computer voices and transcribed by Orphic's speech model, so names, numbers and punctuation have real recognition mistakes. They cover a sales call, an incident review, an interview, a contractor visit, a long project meeting, a talk by one person and a chat between friends that should get no summary.
2. `orphic --meetings summarize --files` writes a summary of each, with the same code the app uses.
3. [`tools/summary_bench`](../../tools/summary_bench/main.blood) compares each one with `expect/*.txt`:

| Line | Meaning |
|---|---|
| `fact: 40, spreadsheet` | One note or sentence has both words. `a\|b` takes either |
| `task Dev: landlord` | A task with that owner. `Nobody` means nobody took it on |
| `never: 21st` | Nothing may say this |
| `never task: swim` | No task may say this |
| `at most: 4` | No more notes than this |

A summary that misses a point loses one. Something it must never say counts as wrong, which is worse.

## Run it

You need a build that includes the writing engine (Macs with Apple silicon) and the Qwen3.5 4B file, which Orphic downloads in General.

```sh
source scripts/lib.sh
"$BLOOD" --db .blood/store build summary_bench.main -o .build/summary-bench
.build/summary-bench --orphic .build/orphic --model "$MODEL"            # all of them
.build/summary-bench --orphic .build/orphic --model "$MODEL" --show sales
.build/summary-bench --orphic .build/orphic --model "$MODEL" --trace sales   # why notes were changed or left out
```

Change the prompts in `src/summary/prompt.blood` against this benchmark, and compare the totals before and after.

## Results, December 27, 2026

M5 Pro MacBook Pro, 48 GB. Times leave out loading the model.

| Model | Points found | Wrong | All eleven meetings |
|---|---:|---:|---:|
| Qwen3.5 4B | 99 of 108 | 1 | 128 s |
| Qwen3.5 2B | 56 of 108 | several, with tasks given to the wrong person | |

Orphic only writes summaries with the 4B for that reason. The one wrong point is in the interview, where someone who uses Oracle at work and needs a couple of weeks for Postgres is noted as needing them for Oracle. Recordings of about 45 minutes took 80 to 110 seconds and gave 36 to 40 notes.
