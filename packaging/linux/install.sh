#!/bin/sh
# Installs Orphic for you alone, without root. For distributions Orphic has no package for.
#
#   ./install.sh            Install or update Orphic in ~/.local/lib/orphic, with an app menu entry and the command
#                           ~/.local/bin/orphic.
#   ./install.sh --remove   Remove it again. Your transcripts, recordings and settings in ~/.orphic stay.
#
# Orphic runs it with --update after it has downloaded and checked a new version. It closes itself after that.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$HOME/.local/lib/orphic"
LINK="$HOME/.local/bin/orphic"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
ICON="$DATA/icons/hicolor/512x512/apps/orphic.png"
LOGIN="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/orphic.desktop"

fail() { echo "$1" >&2; exit 1; }

# A dictation gets to finish. A meeting that is being recorded is never cut off.
close_orphic() {
  [ -x "$APP/bin/orphic" ] || return 0
  if "$APP/bin/orphic" --quit; then return 0; fi
  fail "Orphic is still running, so nothing was changed. Close it, then try again."
}

case "${1:-}" in
  ""|--update) ;;
  --remove)
    close_orphic
    rm -rf "$APP"
    if [ "$(readlink "$LINK" 2>/dev/null)" = "$APP/bin/orphic" ]; then rm -f "$LINK"; fi
    for entry in "$DATA"/applications/com.chriscorbell.orphic.desktop "$DATA"/applications/com.chriscorbell.orphic.cancel.desktop \
      "$DATA"/applications/orphic.desktop "$LOGIN"; do
      if grep -qs '^X-Hex-Managed=true$' "$entry"; then rm -f "$entry"; fi
    done
    rm -f "$ICON"
    echo "Orphic is removed. Your transcripts, recordings and settings are still in ~/.orphic."
    exit 0 ;;
  *) sed -n '4,5p' "$0" | sed 's/^# *//' >&2; exit 2 ;;
esac

[ "$HERE" != "$APP" ] || fail "This Orphic is already installed. Run install.sh from a newer download to update it."
[ -x "$HERE/bin/orphic" ] || fail "There is no Orphic next to this script."

missing="$(ldd "$HERE/bin/orphic" "$HERE"/lib/orphic/polish/llama-server 2>&1 | sed -n 's/^[[:space:]]*\(.*\) => not found$/  \1/p; s/.*\(GLIBC[A-Z]*_[0-9.]*\).* not found.*/  \1 (a newer distribution)/p' | sort -u)"
if [ -n "$missing" ]; then fail "Orphic needs these libraries, and this computer doesn't have them:
$missing"; fi

[ "${1:-}" = --update ] || close_orphic
mkdir -p "$(dirname "$APP")" "$(dirname "$LINK")" "$DATA/applications" "$(dirname "$ICON")"
rm -rf "$APP.new" "$APP.old"
cp -R "$HERE" "$APP.new"
# Only a copy installed this way can be updated this way.
echo tar > "$APP.new/share/orphic/package"
if [ -d "$APP" ]; then mv "$APP" "$APP.old"; fi
if ! mv "$APP.new" "$APP"; then
  [ ! -d "$APP.old" ] || mv "$APP.old" "$APP"
  fail "The new version couldn't be put in $APP."
fi
rm -rf "$APP.old"

if [ ! -e "$LINK" ] || [ -L "$LINK" ]; then ln -sfn "$APP/bin/orphic" "$LINK"; fi
cp "$APP/share/orphic/icons/ruby.png" "$ICON"
for entry in com.chriscorbell.orphic.desktop com.chriscorbell.orphic.cancel.desktop orphic.desktop; do
  # The full path, because a desktop ignores an entry whose program isn't in its own PATH.
  { sed "s|^Exec=orphic$|Exec=\"$APP/bin/orphic\"|" "$APP/share/applications/$entry"; echo "X-Hex-Managed=true"; } > "$DATA/applications/$entry"
done

echo "Orphic is installed. Start it from the app menu, or with $LINK."
if [ -n "${WAYLAND_DISPLAY:-}" ]; then tools="wl-copy xclip pactl"; else tools="xclip pactl"; fi
for tool in $tools; do
  command -v "$tool" >/dev/null 2>&1 && continue
  case "$tool" in
    wl-copy) echo "It also needs wl-clipboard to paste. Install that with your package manager." ;;
    xclip) echo "It also needs xclip to paste. Install that with your package manager." ;;
    pactl) echo "It also needs pactl (often in pulseaudio-utils) to find your microphones. Install that with your package manager." ;;
  esac
done
