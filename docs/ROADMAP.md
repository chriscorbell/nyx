# Roadmap

Nyx writes down what you say, well: what you dictate, and what gets said in your meetings. Everything runs on your own computer.

This plan comes from the maintainer's answers on December 27, 2026. The goals, the scope and what is in or out are decided. The order of the steps is a proposal.

## What it's for

- **The test of success:** the maintainer uses it all day, every day, because it's the best tool of its kind.
- **Who else it's for:** everyday computer users, developers and people who talk to AI, and people who aren't allowed to use the cloud. When something would help one group and confuse another, it gets decided case by case.
- **Where it's used most:** talking to AI, and messages.
- **What stands in the way today:** names and tech words come out wrong. That is most of what still has to be fixed by hand after a paste, so it comes first.

## What it is

- **Two halves, equally important:** dictation, and meetings with transcripts and summaries.
- **Platforms:** Macs with Apple silicon, Windows and Linux.
- **Language:** English only, done very well.
- **Built in Blood**, with C and Objective-C only where an operating system needs them.

## Principles

- **Local only, permanently.** No cloud model, no hosted option and no bring-your-own endpoint.
- **Say it better.** By default Nyx rewrites for clarity and cuts repetition, and keeps the speaker's meaning and tone. It does the same in every app, AI chats included.
- **Meaning first.** Every rewrite is checked for changed names, numbers, dates, negations and commitments. When the check isn't sure, Nyx tries once more, more carefully. If that fails too, it pastes the speaker's own words with basic cleanup.
- **Good text is worth a second.** A rewrite may take one to two seconds after the key is released. It never holds up a paste for longer than that.
- **Ask before learning.** Nyx may read the window being typed in and notice fixes made after a paste, to learn names and tech words. It adds a word only after a yes, and nothing it reads leaves the computer.
- **Measured.** Changes to writing, recognition and summaries are compared on a repeatable benchmark first.

## Before the first release

The first release covers all three platforms and should come as soon as these steps are done.

### 1. Names and tech words

Nyx fixes words from the vocabulary, the window being typed in and its own list of tech words. When someone corrects a word after a paste, it asks whether to remember it. Reading the window and asking after a fix only work on the Mac so far.

- [x] Build a private test set from the maintainer's own recordings, dictation history and project names. It stays on their computers and never goes into this repo.
- [x] Measure what goes wrong and where: in the speech model, the correction from nearby text, or the rewrite.
- [x] Fix names and tech words Nyx knows, all the way to the pasted text, and leave ordinary words that sound alike as they are. [`evals/words`](../evals/words/README.md) measures it.
- [x] Read more of the current window than the text around the cursor, such as the conversation above it.
- [x] When someone fixes a word after a paste, ask right then whether to remember it.
- [x] Compare speech models on these words. [Eight models](../evals/words/README.md#other-speech-models) end up about as good once Nyx has fixed the names, so the default stays the small, fast one.

### 2. Say it better

- [x] Extend the [writing benchmark](../evals/writing/README.md) with rambling dictations, and score clarity as well as meaning.
- [x] Make *Say it better* the default. The rewrite used to fix only grammar, punctuation and layout.
- [x] Add the second, more careful try when the meaning check isn't sure.
- [x] Compare models up to about 6 GB, and Apple's built-in one. [None is clearly better](../evals/writing/README.md#other-models) than the ones Nyx already offers.
- [x] Fix two cleanup bugs: "Wait 30 seconds" could lose "Wait", and "so, so sorry" could lose a "so".

### 3. A simpler app

- [x] Remove screen captures, recording, annotations and their routing.
- [x] Remove four smaller features that came from Hex: transcribing dropped audio files, pressing Return after a paste, voice commands, and scripts with the local API.
- [x] Sort out Labs. The page is gone. Pasting or copying, the menu bar icon and the recording time next to it are normal
  settings now. Signs said out loud ("slash compact", "dana at example.com"), taking out "um", and freeing memory on small
  computers happen by themselves. A canceled dictation is never stored. The rest was removed.
- [x] Give Nyx its own folder for speech models, so removing Hex can't break it.
- [x] Get from download to a first useful dictation in about two minutes. The speech model is a quarter smaller now, and the Mac's cleanup model comes with it. Both download while the guide runs, which takes about 90 seconds at 50 Mbit/s.
- [x] Check the Mac bugs still open against Hex. All four are fixed in Nyx:
  [microphone stays on](https://github.com/anomalyco/hex/issues/4508),
  [paused video starts again](https://github.com/anomalyco/hex/issues/4505),
  [the dictation key also starts macOS dictation](https://github.com/anomalyco/hex/issues/4504),
  [no "Show Dock icon" option](https://github.com/anomalyco/hex/issues/4511).

### 4. Windows and Linux

All of these have to work on both.

- [ ] **Dictation:** hold a key, talk, and text lands in any app, tested on real desktops and microphones. Works on Windows, and on Linux with [GNOME, KDE Plasma and Xfce](linux-and-windows.md#linux-desktops). Linux still needs a try with a real microphone.
- [x] **The writing model.** The first start finds out whether the processor or the graphics card runs it better.
- [x] **The small cleanup model.** With it, basic cleanup gets 75% of our test dictations right, up from 57%.
- [x] **Meetings** with recording, transcripts and summaries.
- [x] **Names in calls**, as in Teams and Slack on the Mac. Works in [real Teams calls and two-person Slack huddles](MEETINGS.md#who-said-what) on both. When a hidden Slack window stops showing who is talking, lines in a bigger huddle say **Them** instead of a wrong name.

### 5. Release

- [x] Sign and notarize with an Apple Developer ID. The choice is final, because [updates must come from the same Apple team](releasing.md#before-the-first-release).
- [x] Installers and updates for Windows and Linux. The [Windows installer](linux-and-windows.md#the-installer) and the [Linux packages](linux-and-windows.md#the-linux-packages) are done, both [update themselves](releasing.md#on-windows-and-linux), and [one script](releasing.md#each-release) makes a release for all three systems. The Windows installer isn't signed with a certificate for now, so [Windows warns about every new version](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation). With one, that would stop once enough people have installed Nyx.
- [x] [User docs](guide.md): setup, tips and answers to common problems.
- [x] A [contributor guide](../CONTRIBUTING.md) that starts with how to build Nyx.

## After the first release

- **Writing:** rewrite finished sentences while someone is still talking, and edit selected text by voice.
- **Meetings:** names everywhere (Zoom, Google Meet, and Teams while its window is hidden), more accurate transcripts, and better summaries. [Summaries](MEETINGS.md#summaries) score 99 of 108 on [invented meetings](../evals/meetings/README.md) today.
- **Smaller Macs:** test on 8 and 16 GB of memory. So far everything is measured on 48 GB.
- **Outside help:** decide what to accept once people show up.

## Not planned

Different rewriting levels per app, a shortcut that brings back the raw words, other languages, Intel Macs, a website, and published comparisons with other apps. The raw words stay in History.

## Working with Hex

Nyx started from the `blood` branch of [anomalyco/hex](https://github.com/anomalyco/hex/tree/blood). It no longer merges everything Hex does. Look through its changes now and then, and bring over the fixes and ideas that help. To take one commit:

```sh
bash scripts/sync-upstream.sh --ref "$COMMIT^" --no-merge   # rename Hex's tree as it was before the change
bash scripts/sync-upstream.sh --ref "$COMMIT" --no-merge    # and after it
git cherry-pick -m 1 upstream-nyx                           # take only the difference
```

The script renames Hex to Nyx and leaves out the tests listed in `scripts/dropped-tests.txt`, which catch nothing the other tests miss. The internal `hex` names stay, so picked changes keep applying cleanly.

## Risks

- **Windows and Linux decide the date.** They need the most work before the first release, above all names in calls.
- **The language.** Blood is at 0.0.25 and controlled by others. We pin the compiler and packages by checksum and upgrade on our own schedule. Few people know it, so the contributor guide matters.
- **Rewriting more can shift meaning.** The benchmark and the meaning check have to get stricter along with it.
- **The name.** Most Linux distributions ship another program as the `nyx` package, so ours is called `nyx-dictation` there.
