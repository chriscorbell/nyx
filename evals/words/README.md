# Names and tech words

Scores whether Orphic spells the names and tech words in a dictation exactly right, and whether it leaves
ordinary words alone when they only sound like one. Every sentence, person, company and project is invented.

## How it works

1. macOS `say` speaks each sentence in `cases.jsonl` into a file, without playing it. Orphic transcribes the
   file as if the matching text in `screens.jsonl` were on the screen. The transcripts are saved in
   `heard.jsonl`, real recognition mistakes included.
2. Orphic takes the transcript through the same steps as a live dictation (`orphic --hear`).
3. [`tools/word_bench`](../../tools/word_bench/main.blood) looks for the words in `want`, in that exact
   spelling, and for the ones in `avoid`, which must not be there.

About a third of the sentences are traps, such as "He packs light when he travels" with a coworker called Pax
on the screen. Prompts and rules may be tuned on the `tune` sentences. Nothing should be tuned on the `fresh`
ones. Once someone has, rename those to `tune` and write new ones.

## Run it

You need a build that includes the writing engine (Macs with Apple silicon) and the Qwen3.5 4B file, which
Orphic downloads in General.

```sh
ROOT="$PWD"; source scripts/lib.sh
"$BLOOD" --db .blood/store build word_bench.main -o .build/word-bench
.build/word-bench --orphic .build/orphic --model "$MODEL"                      # from heard.jsonl
.build/word-bench --orphic .build/orphic --model "$MODEL" --speech "$ASR"      # speak and listen again
.build/word-bench --orphic .build/orphic --model "$MODEL" --show fresh         # every result, not only the wrong ones
```

Run it after changing `src/words/`, and compare the totals. Then run the [writing
benchmark](../writing/README.md) too: ordinary dictations shouldn't change.

## Results, December 27, 2026

M5 Pro MacBook Pro, 48 GB, Parakeet Unified and Qwen3.5 4B.

| Sentences | Words right | Sentences right |
|---|---:|---:|
| All | 133 of 142 | 88 of 97 |
| Fresh | 29 of 32 | 21 of 24 |

A rewrite takes 178 ms at the median. When a word could be meant either way, asking the model first adds about
140 ms.

What still goes wrong is mostly words heard as something that sounds different ("Gruffanouf" for Grafana, "V" for
Vite). Teaching Orphic the word helps, because the speech model then listens for it. The model also picks the wrong
version now and then: "I need one drive to hold all of the photos" became OneDrive.

### Other speech models

The same sentences with other speech models, all as Q8_0 files:

| Speech model | Size | Words right | Sentences right |
|---|---:|---:|---:|
| Qwen3-ASR 1.7B | 2.2 GB | 135 of 142 | 90 of 97 |
| Cohere Transcribe 2.0 | 2.4 GB | 134 of 142 | 89 of 97 |
| **Parakeet Unified 0.6B** (default) | 0.7 GB | 133 of 142 | 88 of 97 |
| Whisper large-v3-turbo | 0.9 GB | 131 of 142 | 86 of 97 |

The maintainer also read 42 sentences full of their own names aloud, and those recordings stay private. With the
names on the screen, this is what each model's text looked like after Orphic had fixed and rewritten it:

| Speech model | Wrong words | Sentences without a mistake | Median time to transcribe |
|---|---:|---:|---:|
| **Parakeet Unified 0.6B** (default) | 1.0% | 38 of 42 | 37 ms |
| Cohere Transcribe 2.0 | 1.0% | 38 of 42 | 77 ms |
| Whisper large-v3-turbo | 1.2% | 37 of 42 | 326 ms |
| Qwen3-ASR 1.7B | 1.4% | 37 of 42 | 233 ms |
| Parakeet TDT 0.6B v2 | 1.9% | 35 of 42 | 22 ms |
| Nemotron Labs Unified 0.6B | 2.1% | 34 of 42 | 62 ms |
| Granite Speech 4.1 2B | 3.1% | 31 of 42 | 240 ms |
| Parakeet TDT 1.1B | 3.3% | 31 of 42 | 26 ms |

Whisper alone hears best (3.9% wrong words before any fixing, Parakeet Unified 4.3%), but most of that lead is
gone after the fixes. The top four are too close to call on this few sentences. Parakeet Unified stays the
default: it is the smallest of them, the quickest, and shows words while you talk.

### Smaller files of the same model

Parakeet Unified comes in several sizes. The maintainer's 42 sentences were each heard twice, with and without names on
the screen, along with 32 of their real dictations. "Wrong words" is what the speech model itself got wrong in the 42
sentences, before any fixing.

| File | Size | Wrong words, names on the screen | Without | Same words as Q8_0 | Median, M5 Pro | 11 seconds of speech on 8 CPU cores |
|---|---:|---:|---:|---:|---:|---:|
| Q8_0 | 731 MB | 4.1% | 5.1% | | 35 ms | 488 ms |
| Q6_K | 602 MB | 4.1% | 5.1% | 116 of 116 | 43 ms | |
| **Q5_K_M** (default) | 541 MB | 4.1% | 5.1% | 115 of 116 | 43 ms | 456 ms |
| Q4_K_M | 477 MB | 4.3% | 5.3% | 114 of 116 | 42 ms | 455 ms |

Q5_K_M also gets 133 of 142 words right in the benchmark above, the same as Q8_0. It is a quarter smaller, so a new
user can dictate sooner. Orphic keeps using a Q8_0 file that is already there.

Limits: the speech is synthetic and cleaner than a person talking, and the tech words are ones Orphic already lists
in `src/words/tech.blood`.
