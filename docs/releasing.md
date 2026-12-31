# Releasing Orphic

A released build updates itself, and a build you make for yourself never does.

## How an update works

1. A released build has the feed's address in its resources, in `update-feed`. On the Mac the app's signature covers it.
2. Twenty seconds after launch and every six hours, it reads `orphic/desktop/beta.json` from GitHub Pages.
3. If that names a newer version, the menu and Settings → General → Updates offer it. The user clicks Update, then Restart.
4. The download has to match the size and SHA-256 in the feed, and Orphic has to have signed it. The next two sections say
   how each system knows that.
5. It's installed once no dictation, paste or meeting is in progress, and Orphic opens again.

The feed is not trusted. Someone who controlled it could hide an update, but could not install an app signed by anyone else
or go back to an older version.

### On the Mac

The update has to satisfy the **installed app's own designated requirement**. That is the rule macOS uses to decide that two
builds are the same app, so the microphone, accessibility and input monitoring permissions carry over. The new app replaces
the old one in a single step.

The rules are in `src/updater_feed.blood`, and the download, checks and swap in `vendor/release`.

### On Windows and Linux

These have no such rule, so Orphic has **its own key**. `tools/update_key` signs each download with the private half, and every
released build carries the public half in `update-key`. The signature covers what the download is for, its version, its size
and its SHA-256, so one download can't pass for another.

What an update looks like depends on how Orphic was installed. Each installer leaves that in the file `package` in the
resources. A copy that was only unpacked has no such file and never updates itself.

| Installed with | Name in the feed | How it's installed |
|---|---|---|
| Windows installer | `windows-x64` | The new installer runs without a window. It closes Orphic, replaces it and opens it again. |
| `.tar.gz` | `linux-x64-tar` | Its `install.sh` replaces the folder. |
| `.deb`, `.rpm`, Arch package | `linux-x64-deb`, `-rpm`, `-arch` | The system's package manager installs it, after `pkexec` asks for the password. |

With the password, `pkexec` runs only `/opt/orphic/bin/orphic --internal-update-install`, and
`packaging/linux/com.chriscorbell.orphic.policy` has the question it asks. That command doesn't trust the program that called it. It
copies the download to a folder only root can write to, then checks the signature, with the key from `/opt/orphic`, on that copy.
A desktop without a password dialog, such as a bare Sway, can't update a package this way: install the new one by hand.

The rules are in `src/update_package.blood`, and the download, checks and installing in `src/host/update_files.blood`.

## Before the first release

- **Get the Mac's certificate, and stay with its team.** It has to be a "Developer ID Application" certificate, because
  `publish` refuses an app that Apple hasn't notarized. Installed copies accept updates from the same Apple team only. A renewed
  certificate is fine, but with another team every user reinstalls by hand and grants the permissions again. The name in the
  certificate is public. If Xcode says "This operation can only be performed by the Account Holder" to the account holder, make
  it on Apple's developer site with a certificate request instead.
- **Let the Mac notarize.** Once, on that Mac: `xcrun notarytool store-credentials orphic`. It asks for the Apple account, its
  team and an app-specific password, and keeps them in the keychain.
- **Make the key for Windows and Linux, and keep it.** `update-key create FILE` makes the private half and prints the public
  one, which goes into `packaging/update-key.pub`. Whoever has the private half can make updates that every installed copy
  accepts, and without it no installed copy can be updated again. It stays off GitHub, and it needs a backup. The key in the
  repository now is the real one: don't replace it.
- In the repository's settings, under Pages, set the source to GitHub Actions.

## Each release

```sh
export ORPHIC_UPDATE_KEY=...   # the file with the private half of the key
export ORPHIC_MAC_HOST=...     # the Mac's SSH name, unless this is the Mac

bash scripts/release.sh build 0.2.0               # makes everything, publishes nothing
bash scripts/release.sh publish 0.2.0 notes.md    # makes it public
```

`build` starts from a commit that is on GitHub and leaves six downloads in `.build/release/0.2.0`:

1. GitHub runs every test in `ci.yml` and builds for Windows and Linux. It installs, uses and removes those exact files on
   Windows and on six distributions, and has test versions update themselves.
2. Meanwhile a Mac runs every test, then builds, signs and notarizes its own.
3. This computer fetches both and signs the files for Windows and Linux.

Both signatures have to match the release that is live, or `build` stops. After a failure, the same command goes on with what
is already done. A new commit starts over.

`publish` checks all of that again, creates the GitHub release and starts the `Release feed` workflow, which puts the downloads
and `beta.json` on GitHub Pages. It's done once the live feed offers all six. It wants a commit that is on `main`. If the
release is on GitHub but the feed didn't follow, the same command starts the feed again.

To rehearse `build`, push a branch with the public half of a throwaway key in `packaging/update-key.pub`, and build from that.
`publish` refuses it.

## Trying an update without publishing

`scripts/update-test.sh` does it on Windows, and on Linux in a container of each distribution it's given. It makes a key, packs
two versions, serves the feed, installs the older one and has it update itself. CI runs it on every change.

On the Mac, build the older version with `ORPHIC_UPDATE_FEED=http://127.0.0.1:8790/orphic bash scripts/release.sh mac 0.1.0`, build the
newer one, and serve it there:

```sh
python3 scripts/release-feed.py --version 0.2.0 --out /tmp/feed/orphic .build/release/0.2.0/Orphic-0.2.0-macos-arm64.zip
cd /tmp/feed && python3 -m http.server --bind 127.0.0.1 8790
```

`scripts/ctl.sh --socket ~/.orphic/ctl.sock update` does what the Updates button does next, and `update status` reports where it is.
