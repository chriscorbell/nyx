# Orphic

Native, local-only dictation and meeting notes written in **Blood**, for Macs with Apple silicon, Windows and Linux. Forked from the `blood` branch of `anomalyco/hex` and renamed. Work lands on `main`. The plan is in [docs/ROADMAP.md](docs/ROADMAP.md).

## Decisions that don't change

- **Local only, forever.** No cloud model, no hosted option, no bring-your-own endpoint, no telemetry. The only network use is downloading models the user asks for, and released builds checking for a new version of Orphic.
- **Say it better, meaning first.** The goal is to rewrite for clarity by default, within one to two seconds. Post-processing never changes a name, number, date, negation or commitment. When a check fails or a model is late, paste the simpler text.
- **Dictation and meetings, English only.** Screen captures, dropped audio files, pressing Return after a paste, voice commands, snippets, and scripts with the local API came from Hex and were removed on purpose: don't bring them back with a pick. The roadmap lists what isn't planned.
- **Ask before learning.** Orphic may read the current window and notice fixes after a paste, but adds a word only after a yes.
- **Keep the internal `hex` names.** The `hex`, `hex_dsp`, `hex_asr`, `hex_net` and `hex_host` namespaces stay so changes picked from upstream apply cleanly. Everything a user can see says Orphic.
- **Pick from upstream, don't merge it.** Bring over single changes that help, through `scripts/sync-upstream.sh --no-merge` and `git cherry-pick -m 1 upstream-orphic` as the roadmap describes. Never merge or pick from `upstream/blood` directly, because the script renames its tree first.
- **Updates come only from Orphic's own feed**, and only to builds made by `scripts/release.sh`. Never point the updater at
  upstream's. An update must satisfy the installed app's signing requirement, so every release uses the same certificate.
  On Windows and Linux it must be signed with Orphic's own key (`tools/update_key`), whose private half never goes into the
  repository or onto GitHub. After a change to updating or an installer, run `scripts/update-test.sh`.
  See [docs/releasing.md](docs/releasing.md).

## Quick Start

```sh
./scripts/install-toolchain.sh  # downloads + SHA-256-verifies Blood v0.0.25 and pinned pkg/* from anomalyco/blood
./scripts/bootstrap.sh          # links Blood v0.0.25 (bundled std-store), syncs pkg/*, checks transcribe.cpp & signing
./scripts/test.sh               # line budget (<=800), workspace tests (incl. purity/color/arch guards), blood lint (0), native host suites
./scripts/build.sh --dev        # compiles staged binary & signs isolated Orphic Dev.app on macOS
./scripts/run.sh                # launches isolated dev build (~/.orphic-dev, never disturbs Hex)
./scripts/mac-remote.sh setup   # build and test on a Mac over SSH (set ORPHIC_MAC_HOST)
./scripts/ctl.sh state          # headless control socket (state|mode|level|screenshot|transcribe|history|reload-shaders|quit)
./scripts/store.sh check        # semantic store inspection (check, test, lint, show, map)
```

On Linux, also run `./scripts/build-transcribe.sh linux-x86_64 --install` (or `linux-arm64`) before testing or building. See [docs/linux-and-windows.md](docs/linux-and-windows.md) for Linux, Windows, and Intel Mac details.

## Related Repositories

| Repo | Role |
|---|---|
| `anomalyco/hex` (`dev`) | Hex 3 (Rust) UX and numerical reference (`anomaly.hex`). Local GGUF models live in `~/Library/Application Support/hex/models/` on macOS. |
| `anomalyco/blood` | Blood compiler (`v0.0.25`), `std/`, and shared packages (`pkg/{abi,objc,ui,bsqlite,verify,color,gpu,motion}`). |
| `anomalyco/transcribe.cpp` | Local speech recognition engine (Metal, Vulkan, and CPU backends). |

## Architecture Boundaries

- **`libs/hex_dsp/` (pure Blood, `caps: [.Scheduler]`, cross-platform):** zero OS dependencies (only `.Scheduler` for `PoolTasks`; no FS/Net/Env/Process), `@budget(max_heap_allocs: 0)` on hot paths, `std.simd.f32x4`, `@repr(C, nopad) @derive(abi.C)` C-ABI exports (`hex_dsp.h`, `--emit cdylib`). Owns SPSC ring framing, DC-removed level/peak meters, adaptive noise-floor pause segmentation, resampling to 16 kHz mono, and pure-Blood NeMo log-Mel spectrogram.
- **`libs/hex_asr/` (pure Blood, `caps: []`):** ASR worker, job queue, cancellation, coalescing, and vocabulary; callers supply `AsrEngine`. `libs/hex_host/asr_bridge.blood` adapts it to `transcribe.cpp`.
- **`libs/hex_tagger/` (pure Blood, `caps: [.Scheduler]`):** runs the small cleanup model on the processor, the same way on
  every system. `libs/hex_host/tagger.blood` loads it and runs it on its own threads, behind `CleanupHost`. After a change,
  compare its answers with saved ones with `tools/tagger_bench`.
- **`libs/hex_net/` (pure Blood, `caps: []`):** loopback-only control socket and HTTP client. Only `cmd/hex` provides `hex_net.Live`.
- **`libs/hex_host/` (thin OS shims):** per-OS host bridges (`mac/` via `pkg/objc` + ObjC, `linux/`, `windows/`) compiled with `-Wall -Wextra -Werror`. Zero business logic.
- **`src/polish/` (writing model):** rewrites a dictation so it reads as if it had been typed with care. Holds the
  tested models (`catalog.blood`), prompt, meaning check (`guard.blood`, `suggest.blood`, `words.blood`), the second try when that
  check finds something (`again.blood`), and the live wiring. Measure changes to any of them with `tools/writing_bench` on
  `evals/writing`, and never tune on its fresh dictations. The model runs in `orphic --internal-polish-engine`, which owns
  a bundled `llama-server` on loopback with a random port and key. Never link llama.cpp into the app: its `ggml`
  clashes with `transcribe.cpp`'s. `scripts/fetch-polish-engine.sh` pins the engine, and `POLISH_ENGINE_VERSION` in
  `place.blood` has to match it. On Windows and Linux the first start times the processor and the graphics card
  (`place.blood`, `start.blood`). Never paste model output that skipped `polish_check`.
- **`src/words/` (names and tech words):** finds what the speech model misspelled, from the user's vocabulary, the screen
  and `tech.blood`. A spelling that means nothing in English is fixed outright; ordinary words that only sound like a
  known one go to the writing model as a choice between two versions (`choose.blood`), before the rewrite. Measure
  changes with `tools/word_bench` on `evals/words`. `common.blood` is generated by `scripts/common-words.py`.
  `letters.blood` knows the plain letter for each accented one, for matching and for typing with **Accented letters** off.
  `libs/hex_host/mac/ax_window.h` reads the window being typed in; long pages must not bend words that were heard
  right. After a paste, `fix.blood` watches the text box for a corrected name and `ask.blood` asks whether to
  remember it. Never add a word without that yes, and never keep or log the text that was read.
- **`src/summary/` (meeting summaries):** reads a transcript in sections with the same writing model and checks every
  note against its lines (`check.blood`, `write.blood`) before keeping it. It runs in
  `orphic --internal-summary-engine`, which stops while the user dictates. Measure prompt changes with
  `tools/summary_bench` on `evals/meetings` first. Never save a note that skipped `summary_checked`.
- **`vendor/release/` (vendored Blood package):** standalone Release v1 desktop auto-updater (`namespace release`).
- **`cmd/hex/` (binary root):** the only package holding `.Net`; wires `hex_net.Live` and host layers into the `hex` core so `src/` stays `.Net`-free.
- **`src/` (pure cross-platform Blood, single `hex` namespace, `.Net`-free):** grouped into `src/<area>/` subfolders (`live/`, `meeting/`, `host/`, `onboarding/`, ...). The `src/*.blood` glob in `src/package.blood` already crosses `/`; never write `src/**/*.blood`. Owns the dictation state machine, shortcut chord decoder, streaming deadline policy, text pipeline, paste settle gate, `pkg/bsqlite` history/settings, and `Capabilities`-gated views (never call OS APIs directly; missing capabilities omit UI rather than faking it). Only `src/host/*.blood` touches `hex_host` (enforced by `src/core_purity_tests.blood`).
- **Architecture guide & guardrails ([docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)):** Read `docs/ARCHITECTURE.md` before modifying live lifecycle, state machines, settings, timers, or host bridges. Keep these rules intact (`src/arch_guard_tests.blood` and `src/core_purity_tests.blood` enforce the lexical/structural checks automatically; see `docs/ARCHITECTURE.md` for the exact enforced vs. convention split):
  - **7-stage event loop & single wake registry:** `run_live_app` (`src/live/app.blood`) executes the 7 named stages in `src/live/stages.blood`. Every timed subsystem registers its deadline in `collect_live_wake_plan` (`src/live/wake.blood`) and returns `.None` when idle or suspended.
  - **Sealed state machines & single authorities:** Mutate all 15 sealed runtime owners (`DictationMachine`, `AsrBroker`, `FinishingPipeline`, `VocabularyStore`, `WarmModelPool`, `PasteCoordinator`, `AudioArchiveCoordinator`, `FixWatch`, `WordAsk`, `MediaGuard`, `MediaEngageGate`, `MediaHead`, `UpdaterRuntime`, `PolishRuntime`, `SummaryRuntime`) only through their owning methods. Query cross-cutting quit/admission/quiescence policy only from `AppActivity` (`src/live/activity.blood`).
  - **End-to-end destination ownership:** Freeze `PasteTargetAuth` (`Verified { app_bundle, pid }`, `Unverified`, `Unsupported`) at capture across all three paste origins (dictation, Paste Last, picker), preserve it through delivery and `FixWatch`, bind all async AX/URL/correction workers via `_pid` entry points, and route every native paste through `hex_mac_send_cmd_v_target` (never adding an unchecked paste binding).
  - **One-way UI projection & zero view persistence:** Runtime owners (`VocabularyStore`, `LiveMeetingRuntime.settings`, `UpdaterRuntime`) project one-way into UI mirrors; auto-discovered presentation views never call SQLite or manifest writers, and UI mirrors are never copied back into runtime authorities.
  - **Typed Blood seams, exhaustive settings & wire codecs:** Use Blood `service`/`layer` (`AudioDevIo`, `AsrPollIo`, `AsrSubmitIo`, `PasteIo`, `PolishClock`) instead of `in_memory: bool` flags; use `Option<i64>` instead of `-1` sentinel IDs; keep `BoolSettingKey` matches exhaustive; map every host integer tag (`HostAsrKind`, `CapsuleKind`, `MeetingCapsuleAction`, `PickerAction`, `DownloadPhase`, `DownloadOutcome`, `PasteSendStatus`) through a typed enum with explicit unknown-tag handling; frame all helper subprocess stdout through `LineByteFramer` (`src/helper_proc.blood`).
  - **Bounded struct cohesion & narrow `LiveRuntime` surface:** Keep runtime structs `<= 35` fields via focused domain sub-structs, stay within per-file `mut LiveRuntime` ceilings, keep `*_for_test` helpers out of production files, and keep worker cancellation non-blocking on the UI thread.
- **Never fork `pkg/ui`:** `pkg/` is gitignored and synced from pinned upstream `anomalyco/blood` commits; send cross-platform UI fixes upstream to `anomalyco/blood`.
- **Strict `caps:`:** `src/package.blood` omits `.Net` (only tests may use it), so the compiler refuses ambient network access in the core.

## Invariants & Conventions

- **Blood `0.0.25` idioms:** strict ownership (zero `.copy()` — use `move`, views, or `.clone()`), explicit `pub`/`priv` on every def, `.len()` (never field `.len`), zero semicolon-packed lines across `cmd/`, `src/`, `libs/`, and `tools/` (enforced by `src/core_purity_tests.blood`), positional `.Some(x)` / `.None` / `.Ok(x)` / `.Err(e)`, inferred integer literals, char literals (`'\n'`, `'a'`), bare `@prelude` types, and linear handles closed via `defer`.
- **Keep `.blood/store` warm:** Blood `0.0.25` auto-syncs disk edits on `check`/`test`/`build`; scripts pass `--db` explicitly (default `.blood/store`, overridable via `BLOOD_DB`). Avoid cold reloads unless a layout change forces it.
- **Persistent macOS codesigning (TCC rule):** never launch an unsigned or ad-hoc `.app` locally — ad-hoc CDHashes force macOS to re-prompt for Microphone, Accessibility, and Input Monitoring on every rebuild. Set `ORPHIC_CODESIGN_ID` (or `ORPHIC_SIGN_IDENTITY` / `CODESIGN_IDENTITY`), or create a local `"Orphic Local Dev"` certificate in Keychain; `build.sh` falls back to `"Orphic Local Dev"` and then the first available `Developer ID Application:` identity. Pass `--unsigned` only for non-launched CI artifacts. Stage `blood build` outside `.app/Contents/MacOS/` so `.publish.lock` never breaks `codesign`.
- **Isolated Dev build:** `Orphic Dev.app` (`com.chriscorbell.orphic.dev`, `~/.orphic-dev`, separate control socket and hotkey) leaves installed `Hex` (`anomaly.hex`) untouched.
- **Headless debugging & silent audio:** never wake displays, steal focus, or play real audio in tests. Use `--headless-daemon --socket ...` with `scripts/ctl.sh` and `--audio-fixture clip.wav`.
- **One design system:** everything Orphic draws, Settings, the guide, the pill and the floating windows alike, is Vercel's
  Geist: colors from `src/theme.blood`, sizes, corners and buttons from `src/design_system.blood` and `src/mac_controls.blood`,
  fonts from `resources/icons/geist`. There is no accent color: controls, the pill and the logo are
  black, white and gray, and color is kept for red (errors, recording, anything that deletes), amber warnings,
  the word changes in History's Diff, and the setup guide's hearts, confetti and fireworks. Icons are Lucide's on every
  system, from one font:
  add one in `scripts/icon-font.py` and draw it with `push_symbol`, never with a system's own icons. Windows drawn in C
  take the same values from `libs/hex_host/mac/geist_host.h`, which `src/geist_tests.blood` compares with the palette
  and the font.
- **Visual craft & file hygiene:** `<= 800` lines per `.blood`, `.m`, and `.c` file (outside `vendor/`); semantic color tokens only (enforced outside `src/theme.blood` by `src/core_purity_tests.blood`); tie the 120 Hz display link to every active animation/meter flag; keep discrete list selection instant; no sparkle icons anywhere in UI.
- **Benchmarks & parity:** prove `libs/hex_dsp` changes against `transcribe.cpp` numerically (tolerance tests) and with `scripts/verify-dsp.sh` before wiring replacements.
- **Privacy:** no personal recordings, transcripts, local home paths, or private data in commits, fixtures, screenshots, or issues.
