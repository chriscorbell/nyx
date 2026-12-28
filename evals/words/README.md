# Names and tech words

Scores whether Nyx spells the names and tech words in a dictation exactly right, and whether it leaves
ordinary words alone when they only sound like one. Every sentence, person, company and project is invented.

## How it works

1. macOS `say` speaks each sentence in `cases.jsonl` into a file, without playing it. Nyx transcribes the
   file as if the matching text in `screens.jsonl` were on the screen. The transcripts are saved in
   `heard.jsonl`, real recognition mistakes included.
2. Nyx takes the transcript through the same steps as a live dictation (`nyx --hear`).
3. [`tools/word_bench`](../../tools/word_bench/main.blood) looks for the words in `want`, in that exact
   spelling, and for the ones in `avoid`, which must not be there.

About a third of the sentences are traps, such as "He packs light when he travels" with a coworker called Pax
on the screen. Prompts and rules may be tuned on the `tune` sentences. Nothing should be tuned on the `fresh`
ones. Once someone has, rename those to `tune` and write new ones.

## Run it

You need a build that includes the writing engine (Macs with Apple silicon) and the Qwen3.5 4B file, which
Nyx downloads in General.

```sh
ROOT="$PWD"; source scripts/lib.sh
"$BLOOD" --db .blood/store build word_bench.main -o .build/word-bench
.build/word-bench --nyx .build/nyx --model "$MODEL"                      # from heard.jsonl
.build/word-bench --nyx .build/nyx --model "$MODEL" --speech "$ASR"      # speak and listen again
.build/word-bench --nyx .build/nyx --model "$MODEL" --show fresh         # every result, not only the wrong ones
```

Run it after changing `src/words/`, and compare the totals. Then run the [polish benchmark](../polish/README.md)
too: ordinary dictations shouldn't change.

## Results, December 27, 2026

M5 Pro MacBook Pro, 48 GB, Parakeet Unified and Qwen3.5 4B.

| Sentences | Words right | Sentences right |
|---|---:|---:|
| All | 133 of 142 | 88 of 97 |
| Fresh | 29 of 32 | 21 of 24 |

A rewrite takes 178 ms at the median. When a word could be meant either way, asking the model first adds about
140 ms.

What still goes wrong is mostly words heard as something that sounds different ("Gruffanouf" for Grafana, "V" for
Vite). Teaching Nyx the word helps, because the speech model then listens for it. The model also picks the wrong
version now and then: "I need one drive to hold all of the photos" became OneDrive.

Limits: the speech is synthetic and cleaner than a person talking, and the tech words are ones Nyx already lists
in `src/words/tech.blood`.
