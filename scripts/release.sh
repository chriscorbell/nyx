#!/usr/bin/env bash
# Build a signed Nyx release that can update itself, and publish it.
#
# Usage:
#   scripts/release.sh build VERSION      On a Mac: build, sign, check and pack .build/release/Nyx-VERSION-macos-arm64.zip.
#   scripts/release.sh publish VERSION    Create the GitHub release from that archive, then offer it to installed
#                                         copies through .github/workflows/release-feed.yml. Both are public.
#
# The signing key stays on the Mac that builds. Installed copies accept an update only if it is signed
# the way they are, so every release has to use the same certificate: `build` compares the new app with
# the release that is live and stops if they would not match.
#
# NYX_CODESIGN_ID picks the certificate. NYX_UPDATE_FEED overrides the feed, for a local test.
# To build from another machine: NYX_MAC_HOST=my-mac scripts/mac-remote.sh bash scripts/release.sh build VERSION
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
FEED="https://chriscorbell.github.io/nyx"
REPO="chriscorbell/nyx"

usage() { sed -n '4,7p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }
[ $# -eq 2 ] || usage
VERSION="$2"
[[ "$VERSION" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-[0-9A-Za-z.-]+)?$ ]] \
  || { echo "release.sh: '$VERSION' is not a version like 0.2.0 or 0.2.0-beta.1" >&2; exit 2; }
ZIP="$ROOT/.build/release/Nyx-$VERSION-macos-arm64.zip"
APP="$ROOT/.build/Nyx.app"

requirement() { codesign -d -r- "$1" 2>/dev/null | sed -n 's/^.*designated => //p'; }

# Fails if installed copies of the live release would refuse this one.
check_same_signer() {
  local dir="$1" status url req
  status="$(curl -sSL --max-time 30 -o "$dir/live.json" -w '%{http_code}' "$FEED/nyx/desktop/beta.json")"
  if [ "$status" = 404 ]; then
    echo "release.sh: no release is live yet, so there is no earlier signature to match"
    return
  fi
  [ "$status" = 200 ] || { echo "release.sh: could not read the live feed (HTTP $status)" >&2; exit 1; }
  url="$(plutil -extract release.targets.macos-arm64.url raw -o - "$dir/live.json")"
  curl -fsSL --max-time 300 -o "$dir/live.zip" "https://chriscorbell.github.io$url"
  ditto -x -k "$dir/live.zip" "$dir/live"
  req="$(requirement "$dir/live/Nyx.app")"
  codesign --verify -R "=$req" "$APP" \
    || { echo "release.sh: installed copies would refuse this build: it is not signed with the certificate of the live release" >&2; exit 1; }
  echo "release.sh: signed the same way as the live release"
}

case "$1" in
  build)
    [ "$(uname -s)" = Darwin ] || { echo "release.sh: build needs a Mac (see scripts/mac-remote.sh)" >&2; exit 1; }
    [ "$(uname -m)" = arm64 ] || { echo "release.sh: releases are built on Apple silicon" >&2; exit 1; }
    TMP="$(mktemp -d)"
    trap 'rm -rf "$TMP"' EXIT
    bash scripts/build.sh --release --version "$VERSION" --build-number "$(git rev-list --count HEAD)" \
      --update-feed "${NYX_UPDATE_FEED:-$FEED}" --zip "$ZIP"
    REQ="$(requirement "$APP")"
    [[ "$REQ" == *'identifier "com.chriscorbell.nyx"'* && "$REQ" == *"certificate "* ]] \
      || { echo "release.sh: this signature can't be matched by a later build, so updates would never install" >&2; exit 1; }
    [ -x "$APP/Contents/Helpers/polish/llama-server" ] \
      || { echo "release.sh: the engine for writing models is missing (scripts/fetch-polish-engine.sh)" >&2; exit 1; }
    check_same_signer "$TMP"
    shasum -a 256 "$ZIP"
    ;;
  publish)
    [ -f "$ZIP" ] || { echo "release.sh: $ZIP is missing; build it first" >&2; exit 1; }
    git fetch -q origin main
    [ -z "$(git status --porcelain)" ] && [ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] \
      || { echo "release.sh: publish from a clean checkout of main as it is on GitHub" >&2; exit 1; }
    gh release create "v$VERSION" "$ZIP" --repo "$REPO" --target "$(git rev-parse HEAD)" --title "Nyx $VERSION" --generate-notes
    gh workflow run release-feed.yml --repo "$REPO" --ref main
    ;;
  *) usage ;;
esac
