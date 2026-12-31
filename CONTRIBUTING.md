# Working on Orphic

- [Before you write code](#before-you-write-code)
- [Build it](#build-it)
- [Run it](#run-it)
- [Test it](#test-it)
- [Find your way around](#find-your-way-around)
- [Blood in five minutes](#blood-in-five-minutes)
- [Rules](#rules)
- [Send a change](#send-a-change)

## Before you write code

- **Found a bug?** [Open an issue](https://github.com/chriscorbell/orphic/issues) with your system, the version of Orphic, what you did and what happened. Issues are public. Use made-up sentences instead of real dictations, and leave out recordings, transcripts and names.
- **Want to add something?** Open an issue first. How much Orphic takes from outside isn't decided yet, and the [roadmap](docs/ROADMAP.md) lists what is planned and what isn't.
- **Some things won't change.** Orphic has no cloud, no accounts and no telemetry. It's English only, and it never changes the meaning of what someone said to make it read better.

## Build it

Orphic is written in [Blood](https://github.com/anomalyco/blood), with a little C and Objective-C where an operating system needs it. The scripts download the right compiler, so you don't install Blood yourself. Everything they fetch stays inside the checkout, about 2 GB with a build.

### Mac

You need a Mac with Apple silicon, macOS 15 or newer, and Xcode.

```sh
git clone https://github.com/chriscorbell/orphic && cd orphic
bash scripts/install-toolchain.sh
bash scripts/bootstrap.sh
bash scripts/test.sh
bash scripts/build.sh --dev
```

**You need a signing certificate, even for yourself.** macOS ties the microphone and accessibility permissions to it. Without a lasting one, it asks for all of them again after every build. A free one is enough: in Keychain Access, choose Certificate Assistant → Create a Certificate, name it `Orphic Local Dev`, and set the type to Code Signing. The build finds a certificate with that name by itself. To use another one, put its name in `ORPHIC_CODESIGN_ID`.

If your Mac isn't the computer you write code on, `scripts/mac-remote.sh` builds and tests on it over SSH.

### Linux

You need Clang 19 or newer and a few libraries. On Debian and Ubuntu:

```sh
sudo apt install clang-19 git cmake curl unzip libwayland-dev libxcb1-dev libxkbcommon-dev \
  libfreetype-dev libharfbuzz-dev libfontconfig-dev mesa-vulkan-drivers
git clone https://github.com/chriscorbell/orphic && cd orphic
bash scripts/install-toolchain.sh
bash scripts/bootstrap.sh
bash scripts/build-transcribe.sh linux-x86_64 --install
bash scripts/test.sh
bash scripts/build.sh --dev --fast
```

On a fast desktop all of this takes under three minutes. [Arch and the details](docs/linux-and-windows.md#build-dependencies-linux-ui--wgpu-native-v29) are in the Linux and Windows notes.

### Windows

Windows needs Git Bash, Clang and the Visual Studio Build Tools. The [steps for Windows](docs/linux-and-windows.md#building-and-testing-on-windows) have the list.

## Run it

```sh
bash scripts/run.sh          # start the development build
bash scripts/ctl.sh state    # ask it what it's doing
bash scripts/ctl.sh quit
```

A development build is separate from an installed Orphic. It has its own data in `~/.orphic-dev` and its own shortcut, so you can keep dictating with the one you use. It never updates itself.

To see a page without opening a window, draw it into a picture with invented data:

```sh
.build/orphic --headless-render page.png --settings-view    # also --history-view, --vocabulary-view, --meetings-view
```

## Test it

```sh
bash scripts/test.sh                                                   # everything
bash scripts/store.sh check                                            # only the types, in a few seconds
bash scripts/store.sh test --timeout 100 src/spoken_signs_tests.blood  # one file
```

Tests never play sound, open a window or use the real microphone. Keep it that way.

Three benchmarks measure what the models do, with invented sentences:

| | Measures | Run it after changing |
|---|---|---|
| [`evals/writing`](evals/writing/README.md) | Rewriting | `src/polish/` |
| [`evals/words`](evals/words/README.md) | Names and tech words | `src/words/` |
| [`evals/meetings`](evals/meetings/README.md) | Meeting summaries | `src/summary/` |

Changes to a prompt or a rule there need the numbers from before and after.

## Find your way around

| Folder | What's in it |
|---|---|
| `cmd/hex/` | Where the program starts |
| `src/` | The app: dictation, text, settings, meetings. The same on every system |
| `src/host/` | The only part of `src/` that talks to the operating system |
| `libs/hex_host/` | The code for each system: `mac/`, `linux/`, `windows/` |
| `libs/hex_dsp/`, `libs/hex_asr/` | Sound, and running the speech model |
| `libs/hex_tagger/` | The small cleanup model |
| `tools/` | Benchmarks and helpers |
| `packaging/` | Installers and packages |

`hex` in a name means Orphic. The app started as a fork of [Hex](https://github.com/anomalyco/hex), and the old names stay in the code so that fixes from there still apply. Everything a user can read says Orphic.

[AGENTS.md](AGENTS.md) describes each part and its limits in more detail. It's written for coding agents and just as useful to people.

**What happens to a dictation**, in order: `src/hotkey/` notices the key, `src/audio_pipe.blood` records, `libs/hex_asr/` turns sound into text, `src/words/` fixes names, `src/cleanup/` and `src/spoken_signs.blood` tidy up, `src/polish/` rewrites and checks the meaning, and `src/paste/` puts it into your app.

## Blood in five minutes

If you know Rust, Swift or Go, you can read it.

```
/// Drops the period that ends a casual message.
priv fn without_period(text: str) -> str {
    if text.ends_with(".") { text[0..text.len() - 1].clone() } else { text.clone() }
}

test "a casual message loses its period" {
    assert without_period("on my way.") == "on my way"
}
```

- **Every definition says `pub` or `priv`.**
- **A value has one owner.** Hand it over with `move`, lend it, or make a copy with `.clone()`.
- **A function says what it touches.** `needs { std.sys.Fs }` means it uses files. Code without `needs` can't reach files, the network or other programs, and the compiler checks that.
- **Results are `.Ok(x)` or `.Err(e)`,** and optional values `.Some(x)` or `.None`. Handle both.
- **Tests sit next to the code,** in a file that ends in `_tests.blood`.

The best reference is the code around the place you're changing. The compiler's messages usually say how to fix a problem.

## Rules

`scripts/test.sh` checks most of these:

- **Only `src/host/` calls the operating system.** The rest of `src/` stays the same everywhere.
- **At most 800 lines per file.**
- **No raw colors.** Use the named ones, so light and dark both work.
- **C code compiles without a single warning.**
- **Nothing skips the meaning check.** Text from the writing model is pasted only after `polish_check`, and a meeting note is saved only after `summary_checked`.
- **Never store or log what Orphic reads in someone's window.**
- **No personal data in the repository:** no real dictations, recordings, names or paths from your computer.

## Send a change

1. Keep it to one thing.
2. Add a test that fails without it.
3. Run `bash scripts/test.sh`.
4. Say in the pull request what was wrong, what changes for the person using Orphic, and what you tried it on. For something you can see, add a picture with invented data.

GitHub Actions runs the test suite on Linux and Windows; macOS changes are verified locally on Apple Silicon or over SSH via `scripts/mac-remote.sh`.

How releases are made is in [docs/releasing.md](docs/releasing.md).
