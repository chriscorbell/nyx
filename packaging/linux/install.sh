#!/bin/sh
# Installs Nyx for you alone, without root. For distributions Nyx has no package for.
#
#   ./install.sh            Install or update Nyx in ~/.local/lib/nyx, with an app menu entry and ~/.local/bin/nyx-dictation.
#   ./install.sh --remove   Remove it again. Your transcripts, recordings and settings in ~/.nyx stay.
#
# Nyx runs it with --update after it has downloaded and checked a new version. It closes itself after that.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$HOME/.local/lib/nyx"
LINK="$HOME/.local/bin/nyx-dictation"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
ICON="$DATA/icons/hicolor/512x512/apps/nyx.png"
LOGIN="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/nyx.desktop"

fail() { echo "$1" >&2; exit 1; }

# A dictation gets to finish. A meeting that is being recorded is never cut off.
close_nyx() {
  [ -x "$APP/bin/nyx" ] || return 0
  if "$APP/bin/nyx" --quit; then return 0; fi
  fail "Nyx is still running, so nothing was changed. Close it, then try again."
}

case "${1:-}" in
  ""|--update) ;;
  --remove)
    close_nyx
    rm -rf "$APP"
    if [ "$(readlink "$LINK" 2>/dev/null)" = "$APP/bin/nyx" ]; then rm -f "$LINK"; fi
    for entry in "$DATA"/applications/com.chriscorbell.nyx.desktop "$DATA"/applications/com.chriscorbell.nyx.cancel.desktop \
      "$DATA"/applications/nyx.desktop "$LOGIN"; do
      if grep -qs '^X-Hex-Managed=true$' "$entry"; then rm -f "$entry"; fi
    done
    rm -f "$ICON"
    echo "Nyx is removed. Your transcripts, recordings and settings are still in ~/.nyx."
    exit 0 ;;
  *) sed -n '4,5p' "$0" | sed 's/^# *//' >&2; exit 2 ;;
esac

[ "$HERE" != "$APP" ] || fail "This Nyx is already installed. Run install.sh from a newer download to update it."
[ -x "$HERE/bin/nyx" ] || fail "There is no Nyx next to this script."

missing="$(ldd "$HERE/bin/nyx" "$HERE"/lib/nyx/polish/llama-server 2>&1 | sed -n 's/^[[:space:]]*\(.*\) => not found$/  \1/p; s/.*\(GLIBC[A-Z]*_[0-9.]*\).* not found.*/  \1 (a newer distribution)/p' | sort -u)"
if [ -n "$missing" ]; then fail "Nyx needs these libraries, and this computer doesn't have them:
$missing"; fi

[ "${1:-}" = --update ] || close_nyx
mkdir -p "$(dirname "$APP")" "$(dirname "$LINK")" "$DATA/applications" "$(dirname "$ICON")"
rm -rf "$APP.new" "$APP.old"
cp -R "$HERE" "$APP.new"
# Only a copy installed this way can be updated this way.
echo tar > "$APP.new/share/nyx/package"
if [ -d "$APP" ]; then mv "$APP" "$APP.old"; fi
if ! mv "$APP.new" "$APP"; then
  [ ! -d "$APP.old" ] || mv "$APP.old" "$APP"
  fail "The new version couldn't be put in $APP."
fi
rm -rf "$APP.old"

if [ ! -e "$LINK" ] || [ -L "$LINK" ]; then ln -sfn "$APP/bin/nyx" "$LINK"; fi
cp "$APP/share/nyx/icons/ruby.png" "$ICON"
for entry in com.chriscorbell.nyx.desktop com.chriscorbell.nyx.cancel.desktop nyx.desktop; do
  # The full path, because a desktop ignores an entry whose program isn't in its own PATH.
  { sed "s|^Exec=nyx$|Exec=\"$APP/bin/nyx\"|" "$APP/share/applications/$entry"; echo "X-Hex-Managed=true"; } > "$DATA/applications/$entry"
done

echo "Nyx is installed. Start it from the app menu, or with $LINK."
if [ -n "${WAYLAND_DISPLAY:-}" ]; then tools="wl-copy xclip pactl"; else tools="xclip pactl"; fi
for tool in $tools; do
  command -v "$tool" >/dev/null 2>&1 && continue
  case "$tool" in
    wl-copy) echo "It also needs wl-clipboard to paste. Install that with your package manager." ;;
    xclip) echo "It also needs xclip to paste. Install that with your package manager." ;;
    pactl) echo "It also needs pactl (often in pulseaudio-utils) to find your microphones. Install that with your package manager." ;;
  esac
done
