#!/usr/bin/env bash
# Build and test on a Mac over SSH from another machine.
#
# Copies this checkout to a dedicated build folder on the Mac, then runs a command inside it. The
# Mac keeps its own toolchain, compiler store and build output between runs. Commands run in the
# logged-in user's session, because codesign can't reach the login keychain from a plain SSH shell.
#
# Usage:
#   NYX_MAC_HOST=my-mac bash scripts/mac-remote.sh setup             # toolchain + bootstrap
#   NYX_MAC_HOST=my-mac bash scripts/mac-remote.sh bash scripts/test.sh
#   NYX_MAC_HOST=my-mac bash scripts/mac-remote.sh bash scripts/build.sh --dev --fast
#
# NYX_MAC_DIR overrides the build folder (default: .nyx-build, relative to the Mac's home).
# NYX_CODESIGN_ID is forwarded when set.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${NYX_MAC_HOST:?set NYX_MAC_HOST to the SSH name of the Mac}"
DIR="${NYX_MAC_DIR:-.nyx-build}"
[[ $# -gt 0 ]] || { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 2; }
[[ "$DIR" =~ ^[A-Za-z0-9._-]+$ && "$DIR" != "." && "$DIR" != ".." ]] || { echo "mac-remote.sh: NYX_MAC_DIR must be a plain folder name" >&2; exit 2; }

# 24: a temporary file was gone before it was copied, which other tools working in .git cause.
rsync -az --delete \
  --exclude=/.toolchain --exclude=/.build --exclude=/.blood --exclude=/pkg --exclude=/std \
  --exclude=/libs/hex_host/vendor --exclude=/artifacts --exclude=/.git/worktrees --exclude='/.git/objects/tmp_*' \
  "$ROOT/" "$HOST:$DIR/" || (( $? == 24 ))

if [[ "$1" == "setup" ]]; then
  set -- bash -c 'bash scripts/install-toolchain.sh && bash scripts/bootstrap.sh'
fi
INNER="cd \"\$HOME/$DIR\" && export NYX_CODESIGN_ID=$(printf '%q' "${NYX_CODESIGN_ID:-}") && exec $(printf '%q ' "$@")"
ssh -o BatchMode=yes "$HOST" "sudo -n /bin/launchctl asuser \"\$(id -u)\" /usr/bin/sudo -n -Hu \"\$(id -un)\" /bin/bash -lc $(printf '%q' "$INNER")"
