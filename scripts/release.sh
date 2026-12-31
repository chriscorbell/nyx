#!/usr/bin/env bash
# Makes one release of Orphic for macOS, Windows and Linux, and publishes it.
#
# Usage:
#   scripts/release.sh build VERSION                Make and sign every download, in .build/release/VERSION.
#   scripts/release.sh publish VERSION [NOTES.md]   Put them on GitHub and offer them to installed copies. Both are public.
#   scripts/release.sh mac VERSION                  Only the Mac's part of `build`, on that Mac.
#
# `build` needs a commit that is on GitHub. There, ci.yml runs every test and makes the files for Windows and Linux,
# while a Mac tests, signs and notarizes its own. This computer signs what GitHub made with Orphic's own key. After
# something fails, the same command goes on with what is already done.
#
#   ORPHIC_UPDATE_KEY      The file with the private half of packaging/update-key.pub (tools/update_key).
#   ORPHIC_MAC_HOST        The Mac's SSH name, when this isn't one (scripts/mac-remote.sh).
#   ORPHIC_CODESIGN_ID     The Mac's certificate, by default its Developer ID.
#   ORPHIC_NOTARY_PROFILE  The name Apple's sign-in was saved under on the Mac, by default `orphic`.
#   ORPHIC_UPDATE_FEED     Another feed for the Mac's build, to try an update locally. `publish` refuses such a build.
#
# Neither key leaves the computer it's on. Installed copies accept an update only if it's signed the way they are,
# so both parts compare that with the live release first.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
source "$ROOT/scripts/lib.sh"
FEED="$(cat packaging/update-feed)"
SITE="${FEED%/orphic}"
REPO="chriscorbell/orphic"
# The name `xcrun notarytool store-credentials` keeps Apple's sign-in under.
NOTARY_PROFILE="${ORPHIC_NOTARY_PROFILE:-orphic}"

usage() { sed -n '4,7p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }
fail() { echo "release.sh: $1" >&2; exit 1; }
[ $# -eq 2 ] || { [ $# -eq 3 ] && [ "$1" = publish ]; } || usage
VERSION="$2"
[[ "$VERSION" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-[0-9A-Za-z.-]+)?$ ]] || fail "'$VERSION' is not a version like 0.2.0 or 0.2.0-beta.1"
OUT="$ROOT/.build/release/$VERSION"
MAC_ZIP="$OUT/Orphic-$VERSION-macos-arm64.zip"
OTHERS=()
for kind in windows-x64-setup.exe linux-x64.deb linux-x64.rpm linux-x64.pkg.tar.zst linux-x64.tar.gz; do
  OTHERS+=("$OUT/Orphic-$VERSION-$kind")
done
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# Fetches the live feed into $TMP/live.json. Fails if there is none yet.
live_feed() {
  local status
  status="$(curl -sSL --max-time 30 -o "$TMP/live.json" -w '%{http_code}' "$FEED/orphic/desktop/beta.json?$(date +%s)")"
  [ "$status" != 404 ] || return 1
  [ "$status" = 200 ] || fail "could not read the live feed (HTTP $status)"
}

# --- The Mac's part ---------------------------------------------------------

requirement() { codesign -d -r- "$1" 2>/dev/null | sed -n 's/^.*designated => //p'; }

pack_mac() {
  rm -f "$MAC_ZIP"
  ditto -c -k --sequesterRsrc --keepParent "$APP" "$MAC_ZIP"
}

build_mac() {
  [ "$(uname -s)" = Darwin ] || fail "this part needs a Mac (see scripts/mac-remote.sh)"
  [ "$(uname -m)" = arm64 ] || fail "releases are built on Apple silicon"
  APP="$ROOT/.build/Orphic.app"
  local req url signature
  if [ -z "${ORPHIC_CODESIGN_ID:-}" ]; then
    ORPHIC_CODESIGN_ID="$(security find-identity -v -p codesigning | awk '/"Developer ID Application:/ && !id { id = $2 } END { print id }')"
    [ -n "$ORPHIC_CODESIGN_ID" ] || fail "this Mac has no Developer ID certificate"
    export ORPHIC_CODESIGN_ID
  fi
  mkdir -p "$OUT"
  bash scripts/build.sh --release --version "$VERSION" --build-number "$(git rev-list --count HEAD)" --update-feed "${ORPHIC_UPDATE_FEED:-$FEED}"
  req="$(requirement "$APP")"
  [[ "$req" == *'identifier "com.chriscorbell.orphic"'* && "$req" == *"certificate "* ]] \
    || fail "this signature can't be matched by a later build, so updates would never install"
  [ -x "$APP/Contents/Helpers/polish/llama-server" ] || fail "the engine for writing models is missing (scripts/fetch-polish-engine.sh)"
  if live_feed; then
    url="$(plutil -extract release.targets.macos-arm64.url raw -o - "$TMP/live.json")"
    curl -fsSL --max-time 300 -o "$TMP/live.zip" "$SITE$url"
    ditto -x -k "$TMP/live.zip" "$TMP/live"
    codesign --verify -R "=$(requirement "$TMP/live/Orphic.app")" "$APP" \
      || fail "installed copies would refuse this build: it is not signed with the certificate of the live release"
    echo "release.sh: signed the same way as the live release"
  fi
  pack_mac
  # Read in full first: piped into `grep -q`, codesign dies when grep stops early, and pipefail calls that a no.
  signature="$(codesign -dvv "$APP" 2>&1)"
  if [[ "$signature" == *"Authority=Developer ID Application:"* ]]; then
    xcrun notarytool submit "$MAC_ZIP" --keychain-profile "$NOTARY_PROFILE" --wait | tee "$TMP/notary.txt"
    # Apple's answer goes into the app, so a Mac that is offline can open it too.
    xcrun stapler staple "$APP" \
      || fail "Apple didn't accept it. To see why: xcrun notarytool log $(awk '$1 == "id:" { print $2; exit }' "$TMP/notary.txt") --keychain-profile $NOTARY_PROFILE"
    spctl --assess --type execute "$APP" || fail "macOS would not open this app after a download"
    pack_mac
  else
    echo "release.sh: not signed with a Developer ID, so it is not notarized and can't be published"
  fi
}

# --- Windows and Linux ------------------------------------------------------

update_key() {
  local tool="$ROOT/.build/update-key"
  if [ ! -x "$TMP/built" ]; then
    "$BLOOD" --db "${BLOOD_DB:-$ROOT/.blood/store}" --store-branch "${BLOOD_BRANCH:-main}" build update_key.main -o "$tool" >/dev/null
    ln -s "$tool" "$TMP/built"
  fi
  "$tool" "$@"
}

# Installed copies carry the public half of the key, so it has to stay the one the live release has.
check_key() {
  local live
  git show "$1:packaging/update-key.pub" > "$TMP/key.pub" 2>/dev/null || fail "there is no packaging/update-key.pub; see docs/releasing.md"
  live_feed || return 0
  live="v$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["release"]["version"])' "$TMP/live.json")"
  git fetch -q origin "refs/tags/$live:refs/tags/$live"
  git show "$live:packaging/update-key.pub" | cmp -s - "$TMP/key.pub" || fail "installed copies would refuse this release: packaging/update-key.pub has changed since $live"
}

# The run of ci.yml that builds this commit as this version, unless it failed.
find_run() {
  gh run list -R "$REPO" --workflow ci.yml --event workflow_dispatch --commit "$COMMIT" --json databaseId,displayTitle,status,conclusion \
    --jq "[.[] | select(.displayTitle == \"Orphic $VERSION\" and (.status != \"completed\" or .conclusion == \"success\"))][0].databaseId // empty"
}

# Starts that run if there is none, and keeps its address.
start_others() {
  local run
  run="$(find_run)"
  if [ -z "$run" ]; then
    gh workflow run ci.yml -R "$REPO" --ref "$BRANCH" -f version="$VERSION" >/dev/null
    for _ in $(seq 1 30); do
      run="$(find_run)"
      [ -z "$run" ] || break
      sleep 2
    done
    [ -n "$run" ] || fail "GitHub didn't start the build"
  fi
  echo "https://github.com/$REPO/actions/runs/$run" > "$OUT/run"
}

# Every download is there, signed, and built to look for updates in the right place.
check_files() {
  local file inside="$TMP/inside" name="Orphic-$VERSION-linux-x64/share/orphic"
  for file in "$MAC_ZIP" "${OTHERS[@]}"; do [ -s "$file" ] || fail "$file is missing; run: scripts/release.sh build $VERSION"; done
  update_key check "$TMP/key.pub" "$VERSION" "${OTHERS[@]}" >/dev/null
  mkdir -p "$inside"
  tar -xzf "$OUT/Orphic-$VERSION-linux-x64.tar.gz" -C "$inside" "$name/VERSION" "$name/update-feed" "$name/update-key"
  [ "$(cat "$inside/$name/VERSION")" = "$VERSION" ] || fail "the Linux build is another version"
  cmp -s "$inside/$name/update-key" "$TMP/key.pub" || fail "the Linux build has another update key"
  [ "$(cat "$inside/$name/update-feed")" = "$FEED" ] || fail "the Linux build looks for updates somewhere else"
  unzip -p "$MAC_ZIP" Orphic.app/Contents/Info.plist | grep -A1 CFBundleShortVersionString | grep -qF "<string>$VERSION</string>" || fail "the Mac build is another version"
}

create_release() {
  python3 scripts/release-feed.py --version "$VERSION" --out "$TMP/feed" "$MAC_ZIP" "${OTHERS[@]}"
  cp "$TMP/feed/orphic/desktop/beta.json" "$OUT/update-feed.json"
  if [ -n "$NOTES" ]; then notes=(--notes-file "$NOTES"); else notes=(--generate-notes); fi
  gh release create "v$VERSION" "$MAC_ZIP" "${OTHERS[@]}" "$OUT/update-feed.json" -R "$REPO" --target "$COMMIT" --title "Orphic $VERSION" "${notes[@]}"
}

case "$1" in
  mac) build_mac ;;
  build)
    BRANCH="$(git rev-parse --abbrev-ref HEAD)"
    COMMIT="$(git rev-parse HEAD)"
    git fetch -q origin "$BRANCH" || fail "$BRANCH is not on GitHub"
    [ -z "$(git status --porcelain)" ] && [ "$COMMIT" = "$(git rev-parse FETCH_HEAD)" ] || fail "build from a clean checkout, as it is on GitHub"
    check_key "$COMMIT"
    [ -n "${ORPHIC_UPDATE_KEY:-}" ] || fail "set ORPHIC_UPDATE_KEY to the file with the private update key"
    [ "$(update_key public "$ORPHIC_UPDATE_KEY")" = "$(cat "$TMP/key.pub")" ] || fail "$ORPHIC_UPDATE_KEY is not the private half of packaging/update-key.pub"
    [ "$(uname -s)" = Darwin ] || [ -n "${ORPHIC_MAC_HOST:-}" ] || fail "set ORPHIC_MAC_HOST to the SSH name of the Mac"
    # What is there from another commit doesn't belong in this release.
    if [ "$(cat "$OUT/commit" 2>/dev/null)" != "$COMMIT" ]; then rm -f "$OUT"/Orphic-* "$OUT/update-feed.json"; fi
    mkdir -p "$OUT"
    echo "$COMMIT" > "$OUT/commit"

    start_others
    echo "release.sh: GitHub tests and builds Windows and Linux: $(cat "$OUT/run")"
    if [ ! -s "$MAC_ZIP" ]; then
      echo "release.sh: the Mac tests, builds and signs its own (log: $OUT/mac.log)"
      if [ "$(uname -s)" = Darwin ]; then
        bash scripts/release.sh mac "$VERSION" > "$OUT/mac.log" 2>&1 || { tail -20 "$OUT/mac.log" >&2; fail "the Mac's part failed"; }
      else
        bash scripts/mac-remote.sh bash scripts/release.sh mac "$VERSION" > "$OUT/mac.log" 2>&1 || { tail -20 "$OUT/mac.log" >&2; fail "the Mac's part failed"; }
        scp -q -o BatchMode=yes "$ORPHIC_MAC_HOST:${ORPHIC_MAC_DIR:-.orphic-build}/.build/release/$VERSION/$(basename "$MAC_ZIP")" "$TMP/mac.zip"
        mv "$TMP/mac.zip" "$MAC_ZIP"
      fi
    fi
    run="$(basename "$(cat "$OUT/run")")"
    gh run watch "$run" -R "$REPO" --exit-status --interval 20 >/dev/null 2>&1 || fail "the build on GitHub failed: $(cat "$OUT/run")"
    gh run download "$run" -R "$REPO" -n orphic-windows-x64 -n orphic-linux-x64 -D "$TMP/built-there"
    find "$TMP/built-there" -name "Orphic-$VERSION-*" -exec mv -f {} "$OUT/" \;
    update_key sign "$ORPHIC_UPDATE_KEY" "$VERSION" "${OTHERS[@]}" >/dev/null
    check_files
    (cd "$OUT" && du -h Orphic-* | grep -v '\.sig$')
    grep '^release.sh: ' "$OUT/mac.log" || true
    echo "release.sh: Orphic $VERSION is ready in $OUT, and nothing is public yet"
    ;;
  publish)
    NOTES="${3:-}"
    [ -z "$NOTES" ] || [ -s "$NOTES" ] || fail "there are no notes in $NOTES"
    COMMIT="$(cat "$OUT/commit" 2>/dev/null)" || fail "$VERSION is not built yet; run: scripts/release.sh build $VERSION"
    git fetch -q origin main
    git merge-base --is-ancestor "$COMMIT" FETCH_HEAD || fail "$VERSION was built from a commit that is not on main"
    check_key "$COMMIT"
    check_files
    [ "$(unzip -p "$MAC_ZIP" Orphic.app/Contents/Resources/update-feed)" = "$FEED" ] || fail "the Mac build looks for updates somewhere else"
    # This is where stapler puts Apple's answer.
    unzip -l "$MAC_ZIP" Orphic.app/Contents/CodeResources >/dev/null 2>&1 || fail "the Mac build is not notarized"
    if gh release view "v$VERSION" -R "$REPO" >/dev/null 2>&1; then
      # The feed can fail after the release is made. What is on GitHub stays as it is.
      gh release download "v$VERSION" -R "$REPO" -p update-feed.json -D "$TMP" || fail "the release on GitHub has no feed; see https://github.com/$REPO/releases/tag/v$VERSION"
      if live_feed && cmp -s "$TMP/live.json" "$TMP/update-feed.json"; then fail "$VERSION is already published"; fi
      cmp -s "$TMP/update-feed.json" "$OUT/update-feed.json" || fail "the release on GitHub was not made from the files in $OUT"
      echo "release.sh: $VERSION is on GitHub already, so only the feed is left"
    else
      create_release
    fi
    gh workflow run release-feed.yml -R "$REPO" --ref main >/dev/null
    echo "release.sh: published. Waiting for installed copies to be offered it"
    for _ in $(seq 1 60); do
      if (live_feed) 2>/dev/null && cmp -s "$TMP/live.json" "$OUT/update-feed.json"; then
        python3 -c 'import json, sys; [print(t["url"], t["size"]) for t in json.load(open(sys.argv[1]))["release"]["targets"].values()]' "$TMP/live.json" > "$TMP/targets"
        while read -r url size; do
          [ "$(curl -fsSI --max-time 30 "$SITE$url" | tr -d '\r' | awk 'tolower($1) == "content-length:" { print $2 }')" = "$size" ] || fail "the feed offers $url, but it can't be downloaded"
        done < "$TMP/targets"
        echo "release.sh: installed copies are offered $VERSION now"
        exit 0
      fi
      sleep 5
    done
    fail "$VERSION is on GitHub, but not in the feed yet. See https://github.com/$REPO/actions/workflows/release-feed.yml"
    ;;
  *) usage ;;
esac
