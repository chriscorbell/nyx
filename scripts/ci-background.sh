#!/usr/bin/env bash
# Run a command in the background across the steps of one CI job, so that slow setup work which
# doesn't depend on anything else can overlap.
#
# Usage:
#   scripts/ci-background.sh start NAME COMMAND [ARGS...]   Start COMMAND and return at once.
#   scripts/ci-background.sh finish NAME                    Wait for it, print its log, and exit with its status.
set -euo pipefail
[ $# -ge 2 ] || { sed -n '5,7p' "$0" >&2; exit 2; }
ACTION="$1"
NAME="$2"
shift 2
BASE="${RUNNER_TEMP:?ci-background.sh: RUNNER_TEMP is not set}/background-$NAME"

case "$ACTION" in
  start)
    [ $# -gt 0 ] || { echo "ci-background.sh: start needs a command" >&2; exit 2; }
    rm -f "$BASE.status"
    (
      rc=0
      "$@" || rc=$?
      echo "$rc" > "$BASE.status.tmp"
      mv "$BASE.status.tmp" "$BASE.status"
    ) > "$BASE.log" 2>&1 < /dev/null &
    ;;
  finish)
    [ -f "$BASE.log" ] || { echo "ci-background.sh: $NAME was never started" >&2; exit 2; }
    WAIT_FROM="$SECONDS"
    until [ -f "$BASE.status" ]; do
      if [ $((SECONDS - WAIT_FROM)) -ge 900 ]; then
        cat "$BASE.log"
        echo "ci-background.sh: $NAME did not finish within 15 minutes" >&2
        exit 1
      fi
      sleep 0.2
    done
    cat "$BASE.log"
    exit "$(cat "$BASE.status")"
    ;;
  *) echo "ci-background.sh: unknown action '$ACTION'" >&2; exit 2 ;;
esac
