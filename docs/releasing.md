# Releasing Nyx

Releases are for Macs with Apple silicon. A released build updates itself, and a build you make for yourself never does.

## How an update works

1. A released build has the feed's address in `Contents/Resources/update-feed`, which the app's signature covers.
2. Twenty seconds after launch and every six hours, it reads `nyx/desktop/beta.json` from GitHub Pages.
3. If that names a newer version, the menu and Settings → General → Updates offer it. The user clicks Update, then Restart.
4. The download has to match the size and SHA-256 in the feed, and satisfy the **installed app's own designated
   requirement**. That is the rule macOS uses to decide that two builds are the same app, so the microphone, accessibility
   and input monitoring permissions carry over.
5. The new app replaces the old one in a single step once no dictation, paste or meeting is in progress.

The feed is not trusted. Someone who controlled it could hide an update, but could not install an app signed by anyone else
or go back to an older version.

The rules are in `src/updater_feed.blood`, the interface in `src/updater.blood`, and the download, checks and swap in
`vendor/release`.

## Before the first release

- **Choose the certificate, and keep it.** Installed copies refuse an update signed with a different one, so changing it later
  means every user reinstalls by hand and grants the permissions again. The name in the certificate is public.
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

## Trying an update without publishing

Build the older version with `NYX_UPDATE_FEED=http://127.0.0.1:8790/nyx`, build the newer one, and serve it on the same Mac:

```sh
python3 scripts/release-feed.py --version 0.2.0 --zip .build/release/Nyx-0.2.0-macos-arm64.zip --out /tmp/feed/nyx
cd /tmp/feed && python3 -m http.server --bind 127.0.0.1 8790
```

`scripts/ctl.sh --socket ~/.nyx/ctl.sock update` does what the Updates button does next, and `update status` reports where it is.
