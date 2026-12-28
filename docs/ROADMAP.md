# Roadmap

This fork starts from the `blood` branch of [anomalyco/hex](https://github.com/anomalyco/hex/tree/blood)
(4.0.0-beta.6, commit `7ce434b6`). The goal is the best open-source dictation app: text you can send
without editing, pasted fast, with nothing leaving the machine unless you ask for it.

## Where it stands (2026-12-27)

Measured on Linux x86_64 with a 32-core CPU unless noted:

| Check | Result |
|---|---|
| Test suite | 761/761 pass, 0 lint findings, C host tests clean under address and undefined-behavior sanitizers |
| Release build | 33 s compile, 18 MB binary |
| Parakeet 0.6B, CPU only | 11.0 s of speech in 491 ms, 12.0 s in 538 ms |
| macOS on an M5 Pro | 761/761 pass, dev app builds and signs in 20 s |
| Writing model on an M5 Pro | Qwen3.5 4B gets 146 of 149 test dictations right, about 240 ms median |
| Windows, live microphones, live paste | Not tested in this fork yet |

Upstream reports a 96 ms median from end of capture to paste for Parakeet on macOS.

### What post-processing does today

1. **Rules, all platforms.** Whitespace, sentence capitals, repeated function words, replacements,
   and joining onto the previous dictation. Opt-in Labs switches add filler removal, casing for
   tech terms, and spoken formatting.
2. **Smart Cleanup, macOS and English only.** A 29 MB ModernBERT tagger that can delete fillers,
   restarts and corrections, fix punctuation, and format numbers, emails and URLs. It can delete and
   reformat, but it can't write new words. It ships only as a CoreML bundle, so Linux and Windows
   have stubs.

3. **Writing model, Apple silicon and Linux, English only, optional.** Qwen3.5 4B or 2B, picked in setup
   or Settings and run by a bundled `llama-server` in its own process. It rewrites the raw transcript,
   and the result is pasted only if it passes the meaning check in time. Otherwise steps 1 and 2 stand.

The table shows why step 3 exists. These are real outputs of the rule stage alone, with the filler,
tech-word and spoken-formatting switches on (typed input, without the punctuation a speech model
would add):

| Said | Rules produce | Wanted |
|---|---|---|
| um so I think we should uh meet on Tuesday no wait Wednesday at three pm | So I think we should meet on Tuesday no wait Wednesday at three pm | I think we should meet on Wednesday at 3 PM. |
| their going to the store and me and him was thinking about joining | Their going to the store and me and him was thinking about joining | They're going to the store, and he and I were thinking about joining. |
| first we need to fix the login bug second update the docs and third ship the release | First we need to fix the login bug second update the docs and third ship the release | A three-item numbered list |
| let's use post gress and type script with next js | Let's use post gress and type script with next js | Let's use Postgres and TypeScript with Next.js. |

Smart Cleanup handles much of row 1 on macOS. Rows 2 and 3 need the writing model.

### Gaps against Hex 3

- Meeting summaries are written on Macs with Apple silicon only, because the writing engine is not built for other systems yet.

## Principles

- **Meaning first.** Never change a name, number, date, negation or commitment. When unsure, paste
  the cleaned text rather than the rewritten text.
- **Speed is a feature.** Every stage has a deadline and a fallback. A slow model never holds up a
  paste.
- **Local only, permanently.** No cloud model, no hosted option and no bring-your-own endpoint.
- **Always reversible.** The raw transcript is kept, and one shortcut swaps the pasted text back.
- **Measured.** No quality or speed claim without a repeatable benchmark in the repo.

## The polish pipeline

```mermaid
flowchart LR
    A[Speech model] --> B[Rules]
    B --> C[Tagger: fillers, corrections, numbers]
    C --> D{Needs a rewrite?}
    D -->|No: short or already clean| P[Paste]
    D -->|Yes| E[Local language model]
    E --> F{Meaning check}
    F -->|Pass| P
    F -->|Fail or too slow| G[Tagger output] --> P
```

- **Levels, chosen per app through the existing Modes:** *Verbatim*, *Clean* (fillers,
  corrections, punctuation), *Polish* (grammar and layout, same wording where possible), and
  *Restate* (says it better, and shorter).
- **Separate helper process for the language model.** The speech engine statically links its own
  `ggml`, so linking a second engine into the app would clash on symbols. A helper also keeps a
  model crash or memory spike out of the dictation path, and it can unload when idle.
- **Work while the user is still talking.** The app already decodes finished segments at pauses.
  Polishing those segments early hides most of the model's cost before the key is released.
- **Meaning check.** Compare numbers, dates, negations, names, URLs and code tokens before and
  after, bound the length change, and reject answers that respond to the text instead of
  rewriting it.
- **Context.** Vocabulary, the target app, and text before the caret where the platform exposes it.

Proposed targets, to be confirmed on real hardware: *Clean* adds under 40 ms; *Polish* pastes
within 500 ms of release at the median and 900 ms at the 95th percentile for dictations under 60
words; zero changed numbers, names or negations on the benchmark set.

## Phases

### 0. Foundation
- [x] Own name, bundle IDs and data folder, with upstream's update feed removed.
- [x] Repeatable upstream sync that renames before it merges.
- [x] Faster test script, and a macOS build-and-test loop over SSH.
- [x] CI on `main`: Linux, Windows and lint all pass.
- [x] Own icon and artwork, replacing Hex's.
- [ ] Own model folder. Nyx still reads and writes Hex 3's shared one.

### 1. Benchmark
- [x] A synthetic set of dictations with accepted outputs and facts that must survive, and a script that
  scores quality, meaning errors and speed. See [evals/polish](../evals/polish/README.md).
- [x] First comparison of small local models. Qwen3.5 4B is the current pick, with today's cleanup as the
  fallback.
- [ ] Grow it from 149 cases to about 300, with recorded human speech and more accents.
- [ ] Time it on a base M-series Mac with 8 or 16 GB, and on Linux and Windows.

### 2. Polish
- [x] A bundled engine in its own process, with a time limit, a meaning check and a fallback.
- [x] Setup and Settings offer the tested models, suggest one for the computer's chip and memory, and
  download it after the speech model.
- [ ] Bundle the engine on Windows and Intel Macs. They only have basic cleanup today.
- [ ] Suggest a model by measuring its speed on the computer. Plain M-series chips get the 2B by
  estimate, and Linux gets no suggestion.
- Add Apple's on-device model to the comparison.
- Fix the two cleanup bugs the benchmark found: "Wait 30 seconds" losing "Wait", and "so, so sorry"
  losing a "so".
- Polish finished segments while the user is still talking.
- Teach the meaning check to catch more dropped negations, hedges and clauses. `guard_test.py` counts
  what it misses.
- Settings: one clear level control, per-app overrides, and a live before-and-after preview.
- A shortcut to restore the raw words, and "polish the selected text" by voice.

### 3. Everywhere
- A cross-platform tagger so Linux and Windows get the *Clean* level.
- Done on Macs with Apple silicon: meeting summaries, decisions and tasks from the same local model, with every
  point linked to the transcript line it came from. See [Meetings on Mac](MEETINGS.md#summaries) and
  [evals/meetings](../evals/meetings/README.md).
- Languages other than English.

### 4. Experience
- Fix the beta's known macOS bugs, below.
- First run to first useful dictation in under two minutes, including the model download.
- Learn from edits: offer to remember a correction once it has been made twice.
- Accessibility pass: VoiceOver, reduced motion, contrast, keyboard-only use.

### 5. Launch
- Signed and notarized builds (the updater is ready, see [releasing.md](releasing.md)), website, documentation, contributor guide and
  published benchmark results.

## Known upstream bugs to fix early

Reported against upstream's beta.5 and still open there on 2026-12-27. Check each against beta.6 first.

- [#4508](https://github.com/anomalyco/hex/issues/4508): the microphone appears to stay on all the time
- [#4507](https://github.com/anomalyco/hex/issues/4507): pausing media opens Apple Music when nothing is playing
- [#4505](https://github.com/anomalyco/hex/issues/4505): resumes video that was already paused
- [#4504](https://github.com/anomalyco/hex/issues/4504): the dictation key also triggers macOS dictation
- [#4506](https://github.com/anomalyco/hex/issues/4506): function and navigation keys carry a stray Fn flag
- [#4511](https://github.com/anomalyco/hex/issues/4511): the "Show Dock icon" option is missing

## Risks

- **The language.** The app is about 148,000 lines of Blood plus 74,000 of C and Objective-C. Blood is
  at 0.0.25 and controlled by upstream. We pin the compiler and packages by checksum, and upgrade
  on our schedule. It also narrows who can contribute, so the contributor guide matters.
- **Divergence.** Upstream is moving quickly. New work goes in new modules where possible, and
  `upstream/blood` gets merged regularly.
- **The name.** Nyx is also a Tor status monitor that Debian ships as the `nyx` package, so our Linux
  package and command need a different name there. Do a proper trademark check before launch.

## Working with upstream

`bash scripts/sync-upstream.sh` fetches upstream's `blood` branch, renames it to Nyx on the
`upstream-nyx` branch, and merges that here. Our changes only conflict where upstream really edited
the same lines.

Nyx leaves out the upstream tests that catch nothing the other tests miss, and the ones that only
repeat a table of labels or values, so they fail when someone means to change it. They are listed in
`scripts/dropped-tests.txt`, and the sync removes them from upstream's tree before it merges, so they
stay gone. To get one back, take it off the list and copy it from upstream.
