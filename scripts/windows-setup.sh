#!/usr/bin/env bash
# Makes the Windows installer from a folder that scripts/build.sh staged. Runs in Git Bash on Windows.
#
#   scripts/windows-setup.sh STAGE_DIR VERSION OUT.exe
#
# It uses Inno Setup, pinned by version and SHA-256, and keeps it in .toolchain without installing it.
# ORPHIC_QUICK_PACK=1 makes a larger file in much less time, for tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
INNO_VERSION="7.1.1"
INNO_SHA="8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0"

[ $# -eq 3 ] || { sed -n '4p' "$0" | sed 's/^# *//' >&2; exit 2; }
STAGE="$1"
VERSION="$2"
OUT="$3"
[ -f "$STAGE/orphic.exe" ] && [ -f "$STAGE/orphic.com" ] || { echo "windows-setup.sh: no Orphic in $STAGE; run scripts/build.sh --release first" >&2; exit 1; }
[[ "$VERSION" =~ ^([0-9]+\.[0-9]+\.[0-9]+)(-[0-9A-Za-z.-]+)?$ ]] || { echo "windows-setup.sh: '$VERSION' is not a version like 0.2.0" >&2; exit 2; }
FILE_VERSION="${BASH_REMATCH[1]}"

INNO="$ROOT/.toolchain/inno-$INNO_VERSION"
if [ ! -x "$INNO/ISCC.exe" ]; then
  work="$(mktemp -d)"
  trap 'rm -rf "$work"' EXIT
  file="innosetup-$INNO_VERSION-x64.exe"
  curl -fsSL --retry 3 -o "$work/$file" "https://github.com/jrsoftware/issrc/releases/download/is-${INNO_VERSION//./_}/$file"
  echo "$INNO_SHA  $work/$file" | sha256sum -c - >/dev/null || { echo "windows-setup.sh: $file is not the pinned download" >&2; exit 1; }
  mkdir -p "$ROOT/.toolchain"
  MSYS2_ARG_CONV_EXCL='*' "$work/$file" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CURRENTUSER /PORTABLE=1 "/DIR=$(cygpath -w "$INNO")"
  [ -x "$INNO/ISCC.exe" ] || { echo "windows-setup.sh: Inno Setup did not unpack" >&2; exit 1; }
fi

mkdir -p "$(dirname "$OUT")"
name="$(basename "$OUT" .exe)"
MSYS2_ARG_CONV_EXCL='*' "$INNO/ISCC.exe" /Qp ${ORPHIC_QUICK_PACK:+/DQuick=1} "/DVersion=$VERSION" "/DFileVersion=$FILE_VERSION" "/DStage=$(cygpath -w "$(cd "$STAGE" && pwd)")" \
  "/O$(cygpath -w "$(cd "$(dirname "$OUT")" && pwd)")" "/F$name" "$(cygpath -w "$ROOT/packaging/windows/orphic.iss")"
echo "windows-setup.sh: $OUT ($(du -h "$OUT" | cut -f1))"
