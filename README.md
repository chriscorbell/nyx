<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/preview/logo-dark.svg">
    <img src="docs/preview/logo-light.svg" height="176" alt="Orphic">
  </picture>
</p>

<p align="center">
  Private voice dictation. Hold a key, talk, let go, and clean text lands in whatever app you're using.
</p>

<p align="center">
  <a href="https://github.com/chriscorbell/orphic/releases/latest"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/preview/download-dark.svg">
    <img src="docs/preview/download-light.svg" height="44" alt="Download for Mac, Windows and Linux">
  </picture></a>
</p>

<p align="center">
  <a href="docs/guide.md">How to use Orphic</a> ·
  <a href="docs/MEETINGS.md">Meetings</a> ·
  <a href="CONTRIBUTING.md">Build it and help</a> ·
  <a href="docs/ROADMAP.md">Roadmap</a>
</p>

<p align="center">
  <picture>
    <!-- No space in "scheme:dark" here. With one, GitHub shows this still to everyone who set GitHub itself to dark. -->
    <source media="(prefers-reduced-motion: reduce) and (prefers-color-scheme:dark)" srcset="docs/preview/demo-still-dark.webp">
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/preview/demo-still-light.webp">
    <source media="(prefers-color-scheme: dark)" srcset="docs/preview/demo-dark.webp">
    <img src="docs/preview/demo-light.webp" width="840" alt="You say: um so can you tell marta the new office opens on march first no wait april twelfth and uh the movers come on the ninth so she should have her desk packed by friday. Orphic types: Tell Marta the new office opens on April 12. The movers come on the 9th, so she should have her desk packed by Friday.">
  </picture>
</p>

> **Status:** early development, but daily-drivable.

## Local-only. Forever.

Speech recognition, cleanup and post-processing all happen on your own device.

Orphic has no account, no telemetry and no cloud option. And it won't get one.

It only uses your internet connection to:

1) Download models when you ask for them, and
2) Look for a new version of itself every six hours (this request contains **nothing** about you or your dictations, only what version you're currently running)

## What it can do

- **Dictates anywhere**: Hold a shortcut, or double-tap it for handsfree mode, and speak. The words appear in whatever
  you're typing in.
- **Automatically cleans up speech**: Fixes capitalization, takes out "um" and "uh", removes false starts and spoken
  corrections, formats numbers.
- **Says the signs**: "Slash compact" becomes `/compact`, "main dot py" becomes `main.py`, and "new line" starts one.
  "Slash the budget" stays as it is.
- **Says it better**: An optional additional model on your computer turns the way you talk into clear writing. Every
  rewrite is checked against what you said. The check isn't perfect, so reread what matters.
- **Modes**: Different styles and word replacements for each app or website.

<table>
  <tr>
    <td width="50%" valign="top">
      <picture>
        <source media="(prefers-color-scheme: dark)" srcset="docs/preview/history-dark.webp">
        <img src="docs/preview/history-light.webp" alt="A dictation in History, with the words Orphic took out in red and the ones it wrote in green">
      </picture>
      <p><b>Shows every change</b><br>
      History is searchable, and keeps the raw transcript next to the final text.</p>
    </td>
    <td width="50%" valign="top">
      <picture>
        <source media="(prefers-color-scheme: dark)" srcset="docs/preview/names-dark.webp">
        <img src="docs/preview/names-light.webp" alt="After Keelan is corrected to Kaelen in a message, Orphic asks: Remember Kaelen? The buttons say No and Remember">
      </picture>
      <p><b>Asks before it learns</b><br>
      Names are spelled the way your vocabulary does. On macOS it also reads the names in the window you're typing in,
      and asks whether to remember a word you corrected. It doesn't save the text it reads.</p>
    </td>
  </tr>
</table>

## Meetings

Orphic notices calls and asks before it records them, then transcribes both sides, with search. It also writes a summary
with decisions and tasks, each linked to the line in the transcript that it came from.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/preview/meetings-dark.webp">
  <img src="docs/preview/meetings-light.webp" width="880" alt="The summary of a recorded call about a new office, with a to-do list for each person and the decisions, each with its time in the transcript">
</picture>

## What it can't do (yet)

English only, and no Intel Macs. See [ROADMAP.md](docs/ROADMAP.md).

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

Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
