# Releasing Nyx

A released build updates itself, and a build you make for yourself never does.

## How an update works

1. A released build has the feed's address in its resources, in `update-feed`. On the Mac the app's signature covers it.
2. Twenty seconds after launch and every six hours, it reads `nyx/desktop/beta.json` from GitHub Pages.
3. If that names a newer version, the menu and Settings → General → Updates offer it. The user clicks Update, then Restart.
4. The download has to match the size and SHA-256 in the feed, and Nyx has to have signed it. The next two sections say
   how each system knows that.
5. It's installed once no dictation, paste or meeting is in progress, and Nyx opens again.

The feed is not trusted. Someone who controlled it could hide an update, but could not install an app signed by anyone else
or go back to an older version.

### On the Mac

The update has to satisfy the **installed app's own designated requirement**. That is the rule macOS uses to decide that two
builds are the same app, so the microphone, accessibility and input monitoring permissions carry over. The new app replaces
the old one in a single step.

The rules are in `src/updater_feed.blood`, and the download, checks and swap in `vendor/release`.

### On Windows and Linux

These have no such rule, so Nyx has **its own key**. `tools/update_key` signs each download with the private half, and every
released build carries the public half in `update-key`. The signature covers what the download is for, its version, its size
and its SHA-256, so one download can't pass for another.

What an update looks like depends on how Nyx was installed. Each installer leaves that in the file `package` in the
resources. A copy that was only unpacked has no such file and never updates itself.

| Installed with | Name in the feed | How it's installed |
|---|---|---|
| Windows installer | `windows-x64` | The new installer runs without a window. It closes Nyx, replaces it and opens it again. |
| `.tar.gz` | `linux-x64-tar` | Its `install.sh` replaces the folder. |
| `.deb`, `.rpm`, Arch package | `linux-x64-deb`, `-rpm`, `-arch` | The system's package manager installs it, after `pkexec` asks for the password. |

With the password, `pkexec` runs only `/opt/nyx/bin/nyx --internal-update-install`, and
`packaging/linux/com.chriscorbell.nyx.policy` has the question it asks. That command doesn't trust the program that called it. It
copies the download to a folder only root can write to, then checks the signature, with the key from `/opt/nyx`, on that copy.
A desktop without a password dialog, such as a bare Sway, can't update a package this way: install the new one by hand.

The rules are in `src/update_package.blood`, and the download, checks and installing in `src/host/update_files.blood`.

## Before the first release

- **Choose the certificate, and keep it.** Installed copies refuse an update signed with a different one, so changing it later
  means every user reinstalls by hand and grants the permissions again. The name in the certificate is public.
- **Make the key for Windows and Linux, and keep it.** `update-key create FILE` makes the private half and prints the public
  one, which goes into `packaging/update-key.pub`. Whoever has the private half can make updates that every installed copy
  accepts, and without it no installed copy can be updated again. It stays off GitHub, and it needs a backup.
- In the repository's settings, under Pages, set the source to GitHub Actions.

## Each release

```sh
# On the Mac that has the certificate, or through scripts/mac-remote.sh:
NYX_CODESIGN_ID="..." bash scripts/release.sh build 0.2.0

# From a clean checkout of main, with the archive in .build/release/:
bash scripts/release.sh publish 0.2.0
```

`build` runs every test, signs and packs the app, and compares its signature with the release that is live. `publish` creates
the GitHub release and starts the `Release feed` workflow, which puts the archive and `beta.json` on GitHub Pages. The signing
key never leaves the Mac.

The script covers only the Mac so far.

## Trying an update without publishing

`scripts/update-test.sh` does it on Windows, and on Linux in a container of each distribution it's given. It makes a key, packs
two versions, serves the feed, installs the older one and has it update itself. CI runs it on every change.

On the Mac, build the older version with `NYX_UPDATE_FEED=http://127.0.0.1:8790/nyx`, build the newer one, and serve it there:

```sh
python3 scripts/release-feed.py --version 0.2.0 --out /tmp/feed/nyx .build/release/Nyx-0.2.0-macos-arm64.zip
cd /tmp/feed && python3 -m http.server --bind 127.0.0.1 8790
```

`scripts/ctl.sh --socket ~/.nyx/ctl.sock update` does what the Updates button does next, and `update status` reports where it is.
