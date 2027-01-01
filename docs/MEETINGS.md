# Meetings

Choose **Record Meeting** from the Orphic icon in the menu bar or tray to start recording. The first time, it opens the Meetings page instead. On a Mac, allow **Microphone** for your side there and **System audio** for the other side. Then **Record Now** starts a single recording, and **Enable Meetings** also lets Orphic notice calls. By default it asks before recording. You can change that for Slack, Zoom, Microsoft Teams and calls in a browser.

A recording you start yourself during a call, or up to a minute before one, takes the name of the call app and ends with the call too.

While recording, a small pill in the corner of the screen shows the time. Point at it to stop, pause or mute your microphone, or drag it to another corner. You can also choose **Stop Recording** in the menu, or Stop in Meetings. You can dictate during a call. Dictation takes priority on the recognizer while both meeting tracks continue recording.

### Which calls it notices

Orphic notices a call when one of these apps starts using the microphone.

| | Mac | Windows | Linux |
|---|---|---|---|
| Slack, Zoom, Teams and other call apps | Yes | Yes | Yes |
| Calls in a browser | Named after the site, such as Google Meet | Named after the site | Named after the site once Orphic [may read call windows](#who-said-what). Until then named after the browser, after 20 seconds |
| Keeps the pill out of a shared screen | Yes | Yes | No |

On Linux this needs `pactl`, which comes with `pulseaudio-utils`. On a page Orphic doesn't recognize it always asks, even if browser calls are set to record.

Don't mute your computer during a call in the Teams app on Windows. Teams stops playing the other side then, so Orphic can't record it. Turn the volume down low instead.

When someone in a Slack or Teams call is talking but Orphic gets no sound, the pill says **No sound from the call** after about eight seconds, and goes back to the time once it hears them. Orphic sees who is talking the same way it reads [their names](#who-said-what), so where names don't work there is no warning either.

## Find a recording

Search in Meetings, open a result, then copy the Markdown or show the files in their folder. **You** comes from the microphone. **Them** covers everything else the computer plays, including other apps.

When two people talk in quick turns, a line is split where the other side answered, so the transcript reads in the order things were said.

## Who said what

In a Slack huddle or a Microsoft Teams call, remote lines carry the speaker's name instead of **Them**. Orphic reads the names and the outline around whoever is speaking from the call window, so the call has to stay open on screen. In Teams either the meeting window or the small floating one works. In a Slack huddle with three or more people, keep the huddle window in view: a hidden one can stop updating. Orphic notices that and stops trusting it until it's back. While the call is out of sight, or when Orphic can't tell who spoke, the line stays **Them**. With only one other person in the huddle, their lines keep their name either way. Turn this off with **Use speaker names in turns**.

| | Mac | Windows | Linux |
|---|---|---|---|
| Works in | The Slack and Teams apps | The apps, and Teams or Slack in a browser | The apps, and Teams or Slack in Chrome, Edge and other browsers built on Chromium |
| Needs | **Accessibility** access | Nothing | Your desktop's accessibility service |

On Linux, apps only show Orphic what's in their windows while the desktop's accessibility service is on. Press **Allow** next to **Read names in call windows** in the Meetings settings, then restart your browser and Slack once. Orphic can then also tell which site a browser call is on. The desktop remembers the choice, and **Turn Off** in the same place takes it back. Firefox doesn't show who is speaking, so its calls get no names.

In real Teams calls, names were right in Chrome on Linux, in the Teams app on Windows and, apart from one line, in Edge on Windows. In real Slack huddles between two people, every name was right in the Slack app and Edge on Windows, and in Chrome on Linux. With only one other person there is just one name to choose, so those calls can't show how a bigger huddle does. The outline was on the right person for every line while the window was in view. It stood still once the window was covered in Edge on Windows or minimized in Chrome on Linux. With a third person added to the recorded calls, every line from that stretch said **Them** and none got a wrong name. A real huddle with three or more people and the Slack app on Linux haven't been tested yet.

## Files

The library lives next to the history database. Development builds use `~/.orphic-dev/meetings/`. Each folder holds two mono 16 kHz WAV files, `manifest.json`, and a rolling transcript. When transcription finishes, Orphic writes `transcript.md` and `transcript.ndjson` and exports a Markdown copy to `Orphic Meetings/` by default.

Orphic 0.2 and 0.3 also wrote summaries. They stay in `manifest.json` and in the Markdown copy as they were, also when you rename the meeting or a speaker. If Orphic can't read that copy, or can't tell where its summary ends, it renames nothing and says why. Deleting lines from a transcript deletes its summary too, because it may repeat what they said.

Renaming a meeting also renames its Markdown copy. If another file already has that name, Orphic renames nothing and says why. Deleting lines also takes them out of the Markdown copy. If that file can't be changed, Orphic deletes nothing and says why.

The default retention is **7 days**. On library refresh, expired completed recordings and their Markdown exports move to the Trash or Recycle Bin. Set retention to **Forever** to keep them. Interrupted recordings stay in the library. You can transcribe their saved WAVs into a new entry.

## Local commands

Run these from a built checkout. `meeting start` and `meeting stop` talk to the running app. Pass the ID returned by Start to avoid stopping a different recording.

```sh
./scripts/ctl.sh meeting status
./scripts/ctl.sh meeting start Design review
./scripts/ctl.sh meeting stop "$id"

.build/orphic --meetings list --json
.build/orphic --meetings show latest --from 01:00 --to 02:30
.build/orphic --meetings show latest --vtt
.build/orphic --meetings search "release date"
.build/orphic --meetings transcribe-tracks --system system.wav --mic microphone.wav
.build/orphic --meetings import recording.wav --title "Design review"
```

Use `--db PATH` for another library. `--no-model` is for synthetic tests only. It substitutes fixture labels for recognized speech.

## Recording regressions

- The first port read from the dictation buffer. With the shortcut up the microphone track was empty, and pressing the shortcut could replay pre-roll. Both tracks now receive their own samples. The first packet is saved immediately, then roughly once per second, at gaps and at Stop.
- The recognizer cancels jobs through a generation number. A separate, high range for meetings could cancel future dictations. All clients now share the counter. After preemption the recorder keeps the interrupted chunk until its own result arrives.
- Two synthetic speakers started at 0 and 4 seconds. Both decoder windows began at zero, which put the shorter reply first. The same speech gate now dates the first and last voiced frames in live and imported audio.
- A second process could mistake a live call for a crash. The recorder holds a file lock until publication. Listing is read-only. If the writer exits before publication, readers report an interruption and keep the playable prefix.

Run `./scripts/store.sh test --timeout 100 src/meeting/meeting_tests.blood` for the synthetic cases. For a real call, check that both sides are audible in their respective files, that the first reply follows the question, and that a mid-call dictation pastes once.
