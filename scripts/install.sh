#!/usr/bin/env bash
# Build, persistently sign, and install Orphic.app into /Applications.
# Release state lives in ~/.orphic; Orphic Dev.app keeps ~/.orphic-dev and daily-driver
# Hex keeps ~/Library/Application Support/hex, so the three never share history or a control socket.
#
# On Linux it installs the built files under PREFIX (~/.local by default). The app menu entry and the icon go
# under DATA_DIR ($PREFIX/share by default, empty for none) and start ENTRY_EXEC ($PREFIX/bin/orphic by default).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

source "$ROOT/scripts/lib.sh"

if [ "$(uname -s)" = "Linux" ]; then
  SRC_BIN="$ROOT/.build/orphic"
  if [ ! -f "$SRC_BIN" ]; then
    echo "install.sh: $SRC_BIN not found; run ./scripts/build.sh --release first" >&2
    exit 1
  fi
  PREFIX="${PREFIX:-$HOME/.local}"
  BIN_DIR="$PREFIX/bin"
  LIB_DIR="$PREFIX/lib"
  SHARE_DIR="$PREFIX/share/orphic"

  install -d -m 0755 "$BIN_DIR"
  install -m 0755 "$SRC_BIN" "$BIN_DIR/orphic"

  for so in libhex_dsp.so libwgpu_native.so; do
    if [ -f "$ROOT/.build/$so" ]; then
      install -d -m 0755 "$LIB_DIR"
      install -m 0755 "$ROOT/.build/$so" "$LIB_DIR/$so"
    fi
  done

  if [ -d "$ROOT/.build/resources" ]; then
    rm -rf "$SHARE_DIR"
    install -d -m 0755 "$SHARE_DIR"
    cp -R "$ROOT/.build/resources/." "$SHARE_DIR/"
    find "$SHARE_DIR" -type d -exec chmod 0755 {} +
    find "$SHARE_DIR" -type f -exec chmod 0644 {} +
  fi

  if [ -x "$ROOT/.build/polish/engine/llama-server" ]; then
    rm -rf "$LIB_DIR/orphic/polish"
    install -d -m 0755 "$LIB_DIR/orphic/polish"
    install -m 0755 "$ROOT/.build/polish/engine/"{llama-server,*.so*} "$LIB_DIR/orphic/polish/"
    install -m 0644 "$ROOT/.build/polish/engine/LICENSE" "$LIB_DIR/orphic/polish/"
  fi

  DATA_DIR="${DATA_DIR-$PREFIX/share}"
  if [ -n "$DATA_DIR" ]; then
    install -d -m 0755 "$DATA_DIR/applications" "$DATA_DIR/icons/hicolor/512x512/apps"
    install -m 0644 "$ROOT/resources/icons/ruby.png" "$DATA_DIR/icons/hicolor/512x512/apps/orphic.png"
    for entry in com.chriscorbell.orphic.desktop com.chriscorbell.orphic.cancel.desktop orphic.desktop; do
      # The full path, because a desktop ignores an entry whose program isn't in its own PATH.
      sed "s|^Exec=orphic$|Exec=\"${ENTRY_EXEC:-$BIN_DIR/orphic}\"|" "$ROOT/packaging/linux/$entry" > "$DATA_DIR/applications/$entry"
      chmod 0644 "$DATA_DIR/applications/$entry"
    done
  fi

  echo "install.sh: installed $BIN_DIR/orphic (resources: $SHARE_DIR)"
  exit 0
fi

./scripts/build.sh --release
SRC_APP="$ROOT/.build/Orphic.app"
DST_APP="/Applications/Orphic.app"
if [ ! -d "$SRC_APP" ]; then
  echo "install.sh: expected signed release bundle at $SRC_APP" >&2
  exit 1
fi
verify_entitlements "$SRC_APP"

rm -rf "$DST_APP"
ditto "$SRC_APP" "$DST_APP"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$DST_APP"
codesign --verify --deep --strict "$DST_APP"
verify_entitlements "$DST_APP"
echo "install.sh: installed & verified $DST_APP (state: ~/.orphic)"
