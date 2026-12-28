# Meetings on Mac

Open **Meetings…** in the Nyx menu bar. Allow **Microphone** for your side and **System audio** for the other side. **Record Now** starts a single recording. **Enable Meetings** also lets Nyx detect calls. It asks before recording by default. You can change that choice per app.

A recording you start yourself during a call, or up to a minute before one, takes the name of the call app and ends with the call too.

While recording, choose **Stop Meeting Recording** in the menu bar or Stop in Meetings. You can dictate during a call. Dictation takes priority on the recognizer while both meeting tracks continue recording.

## Find a recording

Search in Meetings, open a result, then copy the Markdown or reveal the files in Finder. **You** comes from the microphone. **Them** covers the system mix, including other apps playing audio.

In a Slack huddle or a Microsoft Teams call on a Mac, remote lines carry the speaker's name instead of **Them**. Nyx reads the names and the active-speaker outline from the call window, so it needs **Accessibility** access, and the call has to stay open on screen. In Teams either the meeting window or the small floating one works. While both are minimized, or when Nyx can't tell who spoke, the line stays **Them**. Turn this off with **Use speaker names in turns**.

## Summaries

On a Mac with Apple silicon, Nyx writes a summary when a call ends: a title, a short overview, who will do what, what was decided, and the key points. The **Qwen3.5 4B** writing model does this on your computer, so choose it in **General** first. Nothing leaves your Mac. Summaries are for meetings in English.

- Click a point to go to the line it comes from.
- A task shows a name only when that person was part of the exchange it comes from. Otherwise it says nobody has taken it on.
- The arrow beside the summary writes it again. Deleting a line also removes the points that came from it, and renaming a speaker renames them in the summary.
- The summary goes into the Markdown export too.
- Dictation comes first: writing pauses while you dictate.
- Turn it off with **Write a summary after each call**. You can still ask for one on a meeting's page.

A call with only a few words, or one that is just friends catching up, gets no summary. A summary can still miss something or get it wrong, so check a point against its line before you rely on it.

## Files

The library lives next to the history database. Development builds use `~/.nyx-dev/meetings/`. Each folder holds two mono 16 kHz WAV files, `manifest.json`, and a rolling transcript. When transcription finishes, Nyx writes `transcript.md` and `transcript.ndjson` and exports a Markdown copy to `Nyx Meetings/` by default.

The default retention is **7 days**. On library refresh, expired completed recordings and their Markdown exports move to the Trash. Set retention to **Forever** to keep them. Interrupted recordings stay in the library. You can transcribe their saved WAVs into a new entry.

## Local commands

Run these from a built checkout. `meeting start` and `meeting stop` talk to the running app. Pass the ID returned by Start to avoid stopping a different recording.

```sh
./scripts/ctl.sh meeting status
./scripts/ctl.sh meeting start Design review
./scripts/ctl.sh meeting stop "$id"

.build/nyx --meetings list --json
.build/nyx --meetings show latest --from 01:00 --to 02:30
.build/nyx --meetings show latest --vtt
.build/nyx --meetings search "release date"
.build/nyx --meetings transcribe-tracks --system system.wav --mic microphone.wav
.build/nyx --meetings import recording.wav --title "Design review"
.build/nyx --meetings summarize latest          # print a summary
.build/nyx --meetings summarize latest --save   # and keep it with the meeting
```

Use `--db PATH` for another library. `--no-model` is for synthetic tests only. It substitutes fixture labels for recognized speech.

## Recording regressions

- The first port read from the dictation buffer. With the shortcut up the microphone track was empty, and pressing the shortcut could replay pre-roll. Both tracks now receive their own samples. The first packet is saved immediately, then roughly once per second, at gaps and at Stop.
- The recognizer cancels jobs through a generation number. A separate, high range for meetings could cancel future dictations. All clients now share the counter. After preemption the recorder keeps the interrupted chunk until its own result arrives.
- Two synthetic speakers started at 0 and 4 seconds. Both decoder windows began at zero, which put the shorter reply first. The same speech gate now dates the first and last voiced frames in live and imported audio.
- A second process could mistake a live call for a crash. The recorder holds a file lock until publication. Listing is read-only. If the writer exits before publication, readers report an interruption and keep the playable prefix.

Run `./scripts/store.sh test --timeout 100 src/meeting/meeting_tests.blood` for the synthetic cases. For a real call, check that both sides are audible in their respective files, that the first reply follows the question, and that a mid-call dictation pastes once.
