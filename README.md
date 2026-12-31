<img src="docs/preview/icon.png" width="92" alt="">

# Orphic

Private voice dictation. Hold a key, talk, let go, and clean text lands in whatever app you're using.

<img src="docs/preview/settings.png" width="700" alt="The settings window of Orphic, with the dictation shortcut, the speech model, the writing model and the microphone">

**[Download the latest release](https://github.com/chriscorbell/orphic/releases/latest)** for Mac, Windows or Linux.

[How to use Orphic](docs/guide.md) · [Meetings](docs/MEETINGS.md) · [Build it and help](CONTRIBUTING.md) · [Roadmap](docs/ROADMAP.md)

## Local only, permanently

Speech recognition, cleanup and rewriting all run on your own computer. Orphic has no account, no
telemetry and no cloud option, and it won't get one. It uses the network only to download models
when you ask for them and, in released builds, to look for a new version of itself every six hours.
That request carries the app's version and nothing about you or what you dictate, and nothing is
downloaded until you click Update. A build you make yourself never checks.

## What it does today

- **Dictate anywhere.** Hold a shortcut, or double-tap for hands-free. The words appear as you speak.
- **Clean up speech.** Fixes capitals and spacing, and takes out "um" and "uh". A small model, a 29 MB
  download, also removes false starts and spoken corrections, and formats numbers.
- **Say the signs.** "Slash compact" becomes `/compact`, "main dot py" becomes `main.py`, "dana at example dot
  com" becomes an address, and "new line" starts one. "Slash the budget" stays as it is. English only.
- **Say it better.** An optional language model on your computer turns the way you talk into clear writing:
  no rambling, no repeats, nothing you took back, and lists where you listed things. Setup suggests a model
  that suits your hardware. Every rewrite is checked against what you said. When a number, name or meaning
  seems to have changed, the model tries once more, and if that fails too, Orphic pastes your own words with
  basic cleanup. The check catches most changes, not all, so reread what matters.
  English only for now, and not on Intel Macs.
- **Names and tech words.** Spells them the way your vocabulary does. On macOS it also reads the names in
  the window you're typing in, and when you correct a word after a paste, it asks whether to remember it.
  It doesn't save the text it reads, and it adds no word without your yes.
- **Modes.** Different styles and word replacements for each app or website.
- **History.** Searchable, with the raw transcript kept next to the final text.
- **Meetings.** Notices calls and asks before it records them, then transcribes both sides, with search. It
  also writes a summary with decisions and tasks, each linked to the line it came from.

What comes next is in the [roadmap](docs/ROADMAP.md).

| Platform | State |
|---|---|
| macOS 15+, Apple silicon | Main platform. Builds, and passes the full test suite |
| Windows x86_64 | Dictation, rewriting and meetings work, tested on a Windows 11 laptop |
| Linux x86_64 | Dictation, rewriting and meetings work, tested on GNOME, KDE Plasma and Xfce |

## Build from source

[Working on Orphic](CONTRIBUTING.md#build-it) has the steps for macOS, Linux and Windows. The scripts download the right
compiler, so there's nothing to set up for Blood itself.

## Credits

Orphic is built on [Hex](https://github.com/anomalyco/hex) by Kit Langton and Anomaly, starting from its
`blood` branch, and is written in [Blood](https://github.com/anomalyco/blood). It isn't affiliated
with or endorsed by them.

[MIT](LICENSE). Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
