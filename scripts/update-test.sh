#!/usr/bin/env bash
# Tries a whole update before anyone gets one: installs Orphic, offers it a newer version from a feed on this
# computer, and checks that it takes that version and nothing else.
#
#   scripts/update-test.sh IMAGE...     On Linux, in a container of each IMAGE, such as debian:13. It packs what is in .build.
#   scripts/update-test.sh              On Windows, in Git Bash. It builds, and needs a computer that has no Orphic installed.
#
# The key that signs the update is made for the occasion and thrown away.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
source "$ROOT/scripts/lib.sh"
OLD=0.0.1
NEW=0.0.2
PORT=8790
FEED="http://127.0.0.1:$PORT/orphic"
export ORPHIC_QUICK_PACK=1

work="$(mktemp -d)"
server=""
finish() {
  code=$?
  if [ -n "$server" ]; then kill "$server" 2>/dev/null || true; fi
  if [ -d "$work/resources" ]; then rm -rf .build/resources; mv "$work/resources" .build/resources; fi
  rm -rf "$work"
  exit "$code"
}
trap finish EXIT
mkdir -p "$work/old" "$work/new"

tool="$work/update-key"
if hex_is_windows; then tool="$tool.exe"; fi
"$BLOOD" --db "${BLOOD_DB:-$ROOT/.blood/store}" --store-branch "${BLOOD_BRANCH:-main}" build update_key.main -o "$tool" >/dev/null
"$tool" create "$work/key" >/dev/null
"$tool" public "$work/key" | tr -d '\r' > "$work/key.pub"

# Windows has a `python3` that only opens the Store.
PYTHON=python3
"$PYTHON" -c '' 2>/dev/null || PYTHON=python
# Signs the new version in $work/new, puts it in a feed and serves that.
offer() {
  local files=("$work/new"/Orphic-*)
  "$tool" sign "$work/key" "$NEW" "${files[@]}" >/dev/null
  "$PYTHON" scripts/release-feed.py --version "$NEW" --out "$work/feed/orphic" "${files[@]}"
  "$PYTHON" -m http.server "$PORT" --bind 127.0.0.1 --directory "$work/feed" >/dev/null 2>&1 &
  server=$!
  for _ in $(seq 1 50); do
    if curl -fs --max-time 2 -o /dev/null "$FEED/orphic/desktop/beta.json"; then return 0; fi
    sleep 0.1
  done
  echo "update-test.sh: the feed is not being served on port $PORT" >&2
  exit 1
}

if hex_is_windows; then
  for version in "$OLD" "$NEW"; do
    folder="$work/old"; [ "$version" = "$OLD" ] || folder="$work/new"
    bash scripts/build.sh --release --unsigned --fast --version "$version" --update-feed "$FEED" --update-key "$work/key.pub"
    bash scripts/windows-setup.sh .build/unsigned/orphic-windows-x86_64 "$version" "$folder/Orphic-$version-windows-x64-setup.exe"
  done
  offer
  bash scripts/windows-setup-test.sh "$work/old/Orphic-$OLD-windows-x64-setup.exe" "$OLD" "$NEW"
  exit 0
fi

[ $# -gt 0 ] || { sed -n '5p' "$0" | sed 's/^# *//' >&2; exit 2; }
[ -x .build/orphic ] || { echo "update-test.sh: there is no build in .build; run scripts/build.sh --release first" >&2; exit 1; }
cp -R .build/resources "$work/resources"
echo "$FEED" > .build/resources/update-feed
cp "$work/key.pub" .build/resources/update-key
for version in "$OLD" "$NEW"; do
  folder="$work/old"; [ "$version" = "$OLD" ] || folder="$work/new"
  echo "$version" > .build/resources/VERSION
  bash scripts/linux-packages.sh "$version" "$folder" >/dev/null
done
offer
jobs=()
for image in "$@"; do
  docker run --rm --network host -v "$work/old:/packages:ro" -v "$ROOT/scripts:/scripts:ro" "$image" bash /scripts/linux-packages-test.sh /packages "$NEW" &
  jobs+=("$!")
done
failed=0
for job in "${jobs[@]}"; do wait "$job" || failed=1; done
exit "$failed"
