#!/usr/bin/env bash
# Installs, updates and removes Orphic with its Windows installer, and looks for anything left over.
#
#   scripts/windows-setup-test.sh SETUP.exe VERSION [NEXT]
#
# Runs in Git Bash, without a window. It needs a computer that has no Orphic installed. With NEXT, Orphic opens and
# has to update itself to that version. Then it needs a feed, which scripts/update-test.sh gives it.
set -euo pipefail
[ $# -ge 2 ] || { sed -n '4p' "$0" | sed 's/^# *//' >&2; exit 2; }
SETUP="$1"
VERSION="$2"
NEXT="${3:-}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$(cygpath -u "$LOCALAPPDATA")/Programs/Orphic"
LINK="$(cygpath -u "$APPDATA")/Microsoft/Windows/Start Menu/Programs/Orphic.lnk"
DATA="$(cygpath -u "$USERPROFILE")/.orphic"
RUN_KEY='HKCU\Software\Microsoft\Windows\CurrentVersion\Run'
export MSYS2_ARG_CONV_EXCL='*'

work="$(mktemp -d)"
daemon=""
fail() {
  for log in setup orphic; do if [ -s "$work/$log.log" ]; then tail -20 "$work/$log.log" >&2; fi; done
  tasklist /FO CSV /NH | grep -i 'orphic\|setup\|unins' >&2 || true
  echo "windows-setup-test.sh: $1" >&2
  exit 1
}
# Nothing here takes this long. What hangs has to end while it can still be asked what it was doing (124 is too long).
limit() { timeout --kill-after=5 90 "$@"; }
quiet_setup() { limit "$SETUP" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART "/LOG=$(cygpath -w "$work/setup.log")" || fail "the installer exited with $?"; }
wait_until() {
  for _ in $(seq 1 100); do if eval "$1"; then return 0; fi; sleep 0.2; done
  [ ! -s "$work/home/ctl.sock" ] || bash "$ROOT/scripts/ctl.sh" --socket "$work/home/ctl.sock" update status >&2 || true
  fail "$2"
}

[ ! -e "$APP" ] || fail "Orphic is already installed in $APP"
had_data=0; [ ! -e "$DATA" ] || had_data=1

trap '[ -z "$daemon" ] || kill "$daemon" 2>/dev/null || true; rm -rf "$work"' EXIT
export ORPHIC_HOME="$(cygpath -w "$work/home")" HEX_APPLICATION_SUPPORT_DIR="$(cygpath -w "$work/hex")" GGML_DISABLE_VULKAN=1
mkdir -p "$work/home" "$work/hex" "$work/slow"

echo "Installing"
quiet_setup
installed="$(limit "$APP/orphic.com" --version | tr -d '\r')"
[ "$installed" = "orphic $VERSION" ] || fail "installed $installed, not $VERSION"
[ -f "$LINK" ] || fail "no Start menu entry"
limit "$APP/orphic.com" --quit || fail "--quit with no Orphic running exited with $?"

echo "Updating a running copy"
sock="$(cygpath -w "$work/home/ctl.sock")"
db="$(cygpath -w "$work/home/history.sqlite")"
start_orphic() {
  "$APP/orphic.exe" "$@" >"$work/orphic.log" 2>&1 &
  daemon=$!
  wait_until '[ -s "$work/home/ctl.sock" ]' "Orphic did not start"
}
start_orphic --headless-daemon --no-model --socket "$sock" --db "$db"
touch "$APP/resources/from-the-last-version"
# A second one that --quit doesn't know stands for an Orphic that takes a while to end. The installer has to wait for it.
"$APP/orphic.exe" --headless-daemon --no-model --socket "$(cygpath -w "$work/slow/ctl.sock")" --db "$(cygpath -w "$work/slow/history.sqlite")" >"$work/slow.log" 2>&1 &
slow=$!
wait_until '[ -s "$work/slow/ctl.sock" ]' "the second Orphic did not start"
(sleep 3; bash "$ROOT/scripts/ctl.sh" --socket "$work/slow/ctl.sock" quit >/dev/null) &
quiet_setup
wait "$slow" || fail "the installer did not let a slow Orphic end by itself"
wait_until '! kill -0 "$daemon" 2>/dev/null' "Orphic was not closed for the update"
wait "$daemon" || fail "Orphic did not quit cleanly"
daemon=""
[ ! -e "$APP/resources/from-the-last-version" ] || fail "a file of the last version is still there"
[ -f "$APP/resources/LICENSE" ] || fail "the update left no license"

if [ -n "$NEXT" ]; then
  echo "Updating itself"
  # The real app, because the daemon doesn't look for updates. A finished setup keeps it from downloading a model.
  for step in onboarding_done first_launch_done; do limit "$APP/orphic.com" --db "$db" --setting "$step" 1 >/dev/null; done
  start_orphic --no-model
  updates() { bash "$ROOT/scripts/ctl.sh" --socket "$work/home/ctl.sock" update "$@"; }
  phase_is() { [[ "$(updates status 2>&1)" == "phase=$1 "* ]]; }
  wait_until 'phase_is idle' "Orphic doesn't look for updates"
  next_step() {
    updates >/dev/null || fail "Orphic won't update: $(updates 2>&1)"
    wait_until "$1" "$2"
  }
  next_step 'phase_is available' "no update was offered"
  next_step 'phase_is ready' "the update was not downloaded"
  touch "$APP/resources/from-the-last-version"
  next_step '! kill -0 "$daemon" 2>/dev/null' "Orphic did not close for its update"
  wait "$daemon" || fail "Orphic did not quit cleanly"
  daemon=""
  wait_until '[ "$(limit "$APP/orphic.com" --version 2>/dev/null | tr -d "\r")" = "orphic $NEXT" ]' "the update did not install"
  wait_until '[ -s "$work/home/ctl.sock" ] && updates status 2>/dev/null | grep -q "current=$NEXT "' "the new Orphic did not open"
  [ ! -e "$APP/resources/from-the-last-version" ] || fail "a file of the last version is still there"
  limit "$APP/orphic.com" --quit || fail "the new Orphic did not quit"
fi

echo "Removing"
reg add "$RUN_KEY" /v Orphic /t REG_SZ /d "\"$(cygpath -w "$APP/orphic.exe")\"" /f >/dev/null
limit "$APP/unins000.exe" /VERYSILENT /SUPPRESSMSGBOXES || fail "the uninstaller exited with $?"
wait_until '[ ! -e "$APP" ]' "files are still in $APP"
[ ! -e "$LINK" ] || fail "the Start menu entry is still there"
if reg query "$RUN_KEY" /v Orphic >/dev/null 2>&1; then fail "Orphic would still open at login"; fi
[ -f "$work/home/history.sqlite" ] || fail "a quiet removal must keep the transcripts"
[ "$had_data" = 1 ] || [ ! -e "$DATA" ] || fail "$DATA was created"
echo "windows-setup-test.sh: installed, updated and removed $VERSION${NEXT:+, and it updated itself to $NEXT}"
