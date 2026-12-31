# Using Orphic

Hold a key, talk, let go. Orphic types what you said into the app you're using. Everything runs on your computer. It understands English only.

- [Install](#install)
- [Set up](#set-up)
- [Dictate](#dictate)
- [Get names right](#get-names-right)
- [Change how it writes](#change-how-it-writes)
- [Your data](#your-data)
- [When something goes wrong](#when-something-goes-wrong)
- [Remove Orphic](#remove-orphic)

Recording calls has [its own page](MEETINGS.md).

## Install

Download the file for your computer from the [latest release](https://github.com/chriscorbell/orphic/releases/latest), or [build it yourself](../CONTRIBUTING.md#build-it).

| Your computer | Download |
|---|---|
| Mac with Apple silicon, macOS 15 or newer | `macos-arm64.zip` |
| Windows 10 or 11, 64-bit Intel or AMD | `windows-x64-setup.exe` |
| Ubuntu 24.04, Debian 13, or newer | `linux-x64.deb` |
| Fedora, openSUSE | `linux-x64.rpm` |
| Arch Linux | `linux-x64.pkg.tar.zst` |
| Other Linux, 64-bit Intel or AMD | `linux-x64.tar.gz` |

**Mac.** Open the zip, drag Orphic to Applications, and start it from there.

**Windows.** Run the installer. It installs Orphic for you alone and doesn't need an administrator. Windows shows "Windows protected your PC", because the installer isn't signed with a certificate yet. Check that the file came from the releases page above, then click **More info** and **Run anyway**.

**Linux.** Install the package from the folder you downloaded it to:

```sh
sudo apt install ./Orphic-*-linux-x64.deb                             # Ubuntu, Debian
sudo dnf install ./Orphic-*-linux-x64.rpm                             # Fedora
sudo zypper install --allow-unsigned-rpm ./Orphic-*-linux-x64.rpm     # openSUSE
sudo pacman -U ./Orphic-*-linux-x64.pkg.tar.zst                       # Arch
```

For the `.tar.gz`, unpack it and run `./install.sh`, without `sudo`. The package and the command are called `orphic`.

Orphic looks for a new version every six hours and installs it only after you click. You can also look under **Settings → General → Updates**.

## Set up

The first start walks you through it. The speech model (516 MB) downloads while you go.

1. **Permissions.** Orphic needs the microphone, and permission to notice its shortcut and type into other apps. On a Mac that's **Microphone** and **Accessibility**. GNOME and KDE Plasma ask with their own windows, first for your shortcuts and then for Esc to cancel: keep the keys they suggest or pick others. GNOME calls typing for you **Remote Desktop**. Turn on its switch, then press **Share**.
2. **The writing model.** This is what turns the way you talk into clear writing. Orphic suggests one that suits your computer:

   | | Download | Memory it uses | Dictations it got right in our tests |
   |---|---|---|---|
   | Qwen3.5 4B | 2.8 GB | 3.5 GB | 97% |
   | Qwen3.5 2B | 1.3 GB | 1.8 GB | 89% |
   | Basic cleanup, no writing model | 29 MB | Very little | 75% |

   You can change it later under **Settings → General → Writing model**.
3. **Try it.** Hold the key, say something, let go.

To see it all again, choose **Settings → General → Run setup again**.

## Dictate

| To | Do this |
|---|---|
| Dictate | Hold the shortcut, talk, let go |
| Dictate hands-free | Double-tap it. Press it once more when you're done |
| Cancel | Press Esc. On KDE Plasma, let go of the shortcut first |
| Paste the last text again | Option+Shift+V on a Mac, Alt+Shift+V elsewhere |

The shortcut starts out as Option on a Mac, the right Alt key on Windows and on Linux with X11, and Super+X on GNOME and KDE Plasma. If your right Alt key types characters (AltGr), it's the left one instead. Change it under **Settings → General → Dictation shortcut**. On a Mac the Fn key works too.

A canceled dictation isn't stored anywhere.

**Talk normally.** You don't have to say commas and periods. Pauses, "um" and starting over are fine. "Let's meet Tuesday, no, Wednesday" comes out as Wednesday.

**Say signs when you need them:**

| You say | Orphic types |
|---|---|
| slash compact | `/compact` |
| main dot py | `main.py` |
| my underscore variable | `my_variable` |
| dana at example dot com | `dana@example.com` |
| new line | A new line |

The same words in a normal sentence stay words, as in "slash the budget".

**Read what matters.** Orphic compares each rewrite with what you said. When a name, a number or the meaning seems to have changed, it tries again, and after that it types your own words with basic cleanup. That check catches most mistakes, not all of them. In our tests it let through 5 of 59 sentences that had lost a "not".

## Get names right

Names and jargon are what speech recognition gets wrong most. Three things help:

- **Vocabulary → Terms.** Add names, products and abbreviations the way they're spelled. If one keeps coming out wrong in the same way, add that under **Sounds like**.
- **Vocabulary → Replacements.** Always turns one phrase into another, such as "my address" into your address. Leave the second field empty to drop the phrase.
- **On a Mac, let Orphic look.** With **Names on screen**, it reads the names in the window you're typing in. With **Learn from fixes**, it asks whether to remember a word you corrected after a paste. It doesn't save what it reads, and it adds nothing without your yes.

## Change how it writes

**Modes** give an app or website its own style: Polished, Casual (no capital at the start, no period at the end), Notes (a list) or Verbatim (your words as they were heard).

These are under **Settings → General**:

- **When you're done** chooses between pasting the text, pasting and copying it, or only copying it.
- **Accented letters** types "café" and "naïve" instead of "cafe" and "naive". It starts turned off.
- **Other audio** can turn down, mute or pause what's playing while you talk.
- **Keep mic ready** starts listening a moment sooner. The microphone light then stays on.
- **Pause shortcuts** turns all dictation shortcuts off for a while.

Press ⌘K, or Ctrl+K on Windows and Linux, to search the settings.

## Your data

Nothing you say leaves your computer. Orphic goes online only to download the models you choose and to look for updates.

- **History** keeps the text of your dictations until you delete it. Next to each one you can see what was heard before the rewrite. Choose how long to keep them at the bottom of the page, or turn it off.
- **Recordings of your voice** aren't kept unless you turn on **Keep recordings**.
- **Everything is in one folder,** `.orphic` in your home folder: history, settings, models and meetings.

## When something goes wrong

Open the Orphic menu in the menu bar or tray first. When something keeps Orphic from listening, its first line says what.

### Nothing happens when I press the shortcut

- **"Shortcuts paused"** in the menu: choose **Resume Shortcuts**.
- **"No speech model installed"**: get one under **Settings → General → Speech model**.
- **"Secure Input active"** on a Mac: an app is protecting a password field, and macOS hides all keys from Orphic until it's done. Click out of the password field or close that app.
- **On a Mac,** open System Settings → Privacy & Security → Accessibility and check that Orphic is on. If it is and nothing works, remove Orphic from the list with the minus button and add it again. An entry from an older copy can block the new one.
- **On GNOME and KDE Plasma,** the desktop watches the keys for Orphic. Look for Orphic in its keyboard settings. Another shortcut may use the same keys.

### Esc doesn't cancel on GNOME or KDE Plasma

Turn on **Settings → General → More Shortcuts → Cancel with Esc** and say yes when your desktop asks.

- **On GNOME** Esc also works while you hold the shortcut. GNOME only tells Orphic that *some* other key was pressed, so any key does it, and with a shortcut like Super+X it only does so when X goes up before Super. A dictation that was already typed out stays.
- **On KDE Plasma** let go of the shortcut before you press Esc.

### The text gets copied, but not pasted

Orphic leaves the text on the clipboard when it can't paste, so you can always paste it yourself.

- **Mac, "Copied (enable Accessibility)":** Orphic lost its Accessibility permission. See above.
- **Windows, "Copied (paste blocked)":** the app in front runs as administrator, and Windows doesn't let other apps type into it.
- **Linux, "Copied to clipboard":** Orphic has no permission to press keys, or the desktop has no way to do it. Open **Settings → General** and choose **Ask Again**. On Sway and Hyprland, install `wtype`.

### Words come out wrong

Open **History** and compare the final text with the raw one.

- **Wrong in both:** the speech model misheard you. Add names to the vocabulary, and check that **Settings → General → Microphone** shows the right one.
- **Right in the raw text, wrong in the final one:** the rewrite did it. Please [report it](https://github.com/chriscorbell/orphic/issues), with a made-up sentence that shows the same mistake.
- **The first word is missing:** turn on **Keep mic ready**.

### It takes too long

- The first dictation after a start is slower, because the models are still loading.
- On Windows and Linux, a new writing model first spends up to a minute and a half finding out whether the processor or the graphics card is faster.
- If it stays slow, switch to the smaller writing model.

### Music sounds bad while I dictate

Bluetooth headphones switch to call quality when their microphone is on. Leave **Avoid Bluetooth mic** on, and Orphic uses another microphone when there is one.

### There's no icon or pill on Linux

- **No tray icon on GNOME:** install the AppIndicator extension. Ubuntu has it already.
- **No pill on GNOME:** Orphic needs Xwayland to show it there. Dictation works without it.

### A call isn't recorded, or has no names

See [Meetings](MEETINGS.md#which-calls-it-notices).

### Ask for help

[Open an issue](https://github.com/chriscorbell/orphic/issues). Say which system you have and which version of Orphic, which is at the bottom left of the settings window. Issues are public, so leave out private dictations, names and recordings.

## Remove Orphic

- **Mac:** quit Orphic and move it from Applications to the Trash.
- **Windows:** uninstall it under Settings → Apps. It asks whether to keep your transcripts and recordings.
- **Linux:** remove the package `orphic`, or run `./install.sh --remove` for the `.tar.gz`.

On Mac and Linux your data stays. To delete it too, delete the folder `.orphic` in your home folder. That removes all transcripts, meetings and settings for good.
