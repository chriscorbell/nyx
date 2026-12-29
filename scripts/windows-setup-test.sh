#!/usr/bin/env bash
# Installs, updates and removes Nyx with its Windows installer, and looks for anything left over.
#
#   scripts/windows-setup-test.sh SETUP.exe VERSION [NEXT]
#
# Runs in Git Bash, without a window. It needs a computer that has no Nyx installed. With NEXT, Nyx has to
# update itself to that version. Then it needs a feed, which scripts/update-test.sh gives it.
set -euo pipefail
[ $# -ge 2 ] || { sed -n '4p' "$0" | sed 's/^# *//' >&2; exit 2; }
SETUP="$1"
VERSION="$2"
NEXT="${3:-}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$(cygpath -u "$LOCALAPPDATA")/Programs/Nyx"
LINK="$(cygpath -u "$APPDATA")/Microsoft/Windows/Start Menu/Programs/Nyx.lnk"
DATA="$(cygpath -u "$USERPROFILE")/.nyx"
RUN_KEY='HKCU\Software\Microsoft\Windows\CurrentVersion\Run'
export MSYS2_ARG_CONV_EXCL='*'

fail() { echo "windows-setup-test.sh: $1" >&2; exit 1; }
quiet_setup() { "$SETUP" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART || fail "the installer exited with $?"; }
wait_until() { for _ in $(seq 1 100); do if eval "$1"; then return 0; fi; sleep 0.2; done; fail "$2"; }

[ ! -e "$APP" ] || fail "Nyx is already installed in $APP"
had_data=0; [ ! -e "$DATA" ] || had_data=1

work="$(mktemp -d)"
daemon=""
trap '[ -z "$daemon" ] || kill "$daemon" 2>/dev/null || true; rm -rf "$work"' EXIT
export NYX_HOME="$(cygpath -w "$work/home")" HEX_APPLICATION_SUPPORT_DIR="$(cygpath -w "$work/hex")" GGML_DISABLE_VULKAN=1
mkdir -p "$work/home" "$work/hex"

echo "Installing"
quiet_setup
installed="$("$APP/nyx.com" --version | tr -d '\r')"
[ "$installed" = "nyx $VERSION" ] || fail "installed $installed, not $VERSION"
[ -f "$LINK" ] || fail "no Start menu entry"
"$APP/nyx.com" --quit || fail "--quit with no Nyx running exited with $?"

echo "Updating a running copy"
sock="$(cygpath -w "$work/home/ctl.sock")"
start_nyx() {
  "$APP/nyx.exe" --headless-daemon --no-model --socket "$sock" --db "$(cygpath -w "$work/home/history.sqlite")" >"$work/daemon.log" 2>&1 &
  daemon=$!
  wait_until '[ -s "$work/home/ctl.sock" ]' "Nyx did not start"
}
start_nyx
touch "$APP/resources/from-the-last-version"
quiet_setup
wait_until '! kill -0 "$daemon" 2>/dev/null' "Nyx was not closed for the update"
wait "$daemon" || fail "Nyx did not quit cleanly"
daemon=""
[ ! -e "$APP/resources/from-the-last-version" ] || fail "a file of the last version is still there"
[ -f "$APP/resources/LICENSE" ] || fail "the update left no license"

if [ -n "$NEXT" ]; then
  echo "Updating itself"
  start_nyx
  updates() { bash "$ROOT/scripts/ctl.sh" --socket "$work/home/ctl.sock" update "$@"; }
  phase_is() { [[ "$(updates status 2>&1)" == "phase=$1 "* ]]; }
  updates >/dev/null
  wait_until 'phase_is available' "no update was offered: $(updates status 2>&1)"
  updates >/dev/null
  wait_until 'phase_is ready' "the update was not downloaded: $(updates status 2>&1)"
  touch "$APP/resources/from-the-last-version"
  updates >/dev/null
  wait_until '! kill -0 "$daemon" 2>/dev/null' "Nyx did not close for its update: $(updates status 2>&1)"
  wait "$daemon" || fail "Nyx did not quit cleanly"
  daemon=""
  wait_until '[ "$("$APP/nyx.com" --version 2>/dev/null | tr -d "\r")" = "nyx $NEXT" ]' "the update did not install"
  wait_until '[ -s "$work/home/ctl.sock" ] && updates status 2>/dev/null | grep -q "current=$NEXT "' "the new Nyx did not open"
  [ ! -e "$APP/resources/from-the-last-version" ] || fail "a file of the last version is still there"
  "$APP/nyx.com" --quit || fail "the new Nyx did not quit"
fi

echo "Removing"
reg add "$RUN_KEY" /v Nyx /t REG_SZ /d "\"$(cygpath -w "$APP/nyx.exe")\"" /f >/dev/null
"$APP/unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES || fail "the uninstaller exited with $?"
wait_until '[ ! -e "$APP" ]' "files are still in $APP"
[ ! -e "$LINK" ] || fail "the Start menu entry is still there"
if reg query "$RUN_KEY" /v Nyx >/dev/null 2>&1; then fail "Nyx would still open at login"; fi
[ -f "$work/home/history.sqlite" ] || fail "a quiet removal must keep the transcripts"
[ "$had_data" = 1 ] || [ ! -e "$DATA" ] || fail "$DATA was created"
echo "windows-setup-test.sh: installed, updated and removed $VERSION${NEXT:+, and it updated itself to $NEXT}"
