<img src="docs/preview/icon.png" width="92" alt="">

# Orphic

Private voice dictation. Hold a key, talk, let go, and clean text lands in whatever app you're using.

<img src="docs/preview/settings.png" width="700" alt="The settings window of Orphic, with the dictation shortcut, the speech model, the writing model and the microphone">

**[Download the latest release](https://github.com/chriscorbell/orphic/releases/latest)** for Mac, Windows or Linux.

> **Status:** early development, but daily-drivable.

[How to use Orphic](docs/guide.md) · [Meetings](docs/MEETINGS.md) · [Build it and help](CONTRIBUTING.md) · [Roadmap](docs/ROADMAP.md)

## Local-only. Forever.

Speech recognition, cleanup and post-processing all happen on your own device.

Orphic has no account, no telemetry and no cloud option. And it won't get one.

It only uses your internet connection to:

1) Download models when you ask for them, and
2) Look for a new version of itself every six hours (this request contains **nothing** about you or your dictations, only what version you're currently running)

## What it can do

- **Dictates anywhere**: Hold a shortcut (or double-tap for handsfree mode), speak out loud, then let go (or tap again, in handsfree mode)
  for the words to appear in the focused input of any app.
- **Automatically cleans up speech**: Proper capitalization, takes out "um" and "uh", removes false starts and spoken corrections, formats numbers.
- **Says the signs**: "Slash compact" becomes `/compact`, "main dot py" becomes `main.py`, "dana at example dot
  com" becomes an email address, and "new line" starts one. Intelligent enough to understand "slash the budget" and leave it as-is.
- **Says it better**: An optional additional model on your computer turns the way you talk into clear writing:
  no rambling, no repeats, removes what you took back, and lists where you listed things. Setup suggests a model
  that suits your hardware. Every rewrite is checked against what you said.
- **Names and tech words**: Spells them the way your vocabulary does. On macOS it also reads the names in
  the window you're typing in, and when you correct a word after a paste, it asks whether to remember it.
  It doesn't save the text it reads, and it adds no word without your confirmation first.
- **Modes**: Different styles and word replacements for each app or website.
- **History**: Searchable, with the raw transcript kept next to the final text.
- **Meetings**: Notices calls and asks before it records them, then transcribes both sides, with search. It
  also writes a summary with decisions and tasks, each linked to the line in the transcript that it came from.

## What it can't do (yet)

See [ROADMAP.md](docs/ROADMAP.md).

## Where you can run it

| Platform | State |
|---|---|
| macOS 15+, Apple silicon | Dictation, rewriting and meetings - tested on an M5 Pro MacBook Pro |
| Windows x86_64 | Dictation, rewriting and meetings - tested on Windows 11 |
| Linux x86_64 | Dictation, rewriting and meetings - tested on GNOME, KDE Plasma and XFCE |

## Build from source

Orphic is written in [Blood](https://github.com/anomalyco/blood). See [Working on Orphic](CONTRIBUTING.md#build-it).

## Credits

Orphic was born from the `blood` branch of Anomaly's [Hex](https://github.com/anomalyco/hex), but **is not** affiliated
with or endorsed by Anomaly.

[MIT](LICENSE) license.

3PNs in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
