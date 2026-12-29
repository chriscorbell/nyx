#!/usr/bin/env bash
# Installs, uses and removes Nyx the way the distribution it runs on does it, and tries the .tar.gz too.
# Meant for a throwaway container, as root:
#
#   docker run --rm -v OUT_DIR:/packages:ro -v "$PWD/scripts:/scripts:ro" fedora bash /scripts/linux-packages-test.sh
#
# OUT_DIR is what scripts/linux-packages.sh filled. It says nothing until something is wrong.
#
# With a folder and a version after it, the packages have to update themselves to that version. Then they
# need a feed, which scripts/update-test.sh gives them.
set -euo pipefail
PACKAGES="${1:-/packages}"
next="${2:-}"
[ -f /.dockerenv ] || [ -f /run/.containerenv ] || { echo "linux-packages-test.sh: run this in a container, it installs and removes packages" >&2; exit 2; }
# shellcheck disable=SC1091
. /etc/os-release
log="$(mktemp)"
daemon=""
reason="stopped early"
# shellcheck disable=SC2317
finish() {
  code=$?
  if [ -n "$daemon" ]; then kill "$daemon" 2>/dev/null || true; fi
  if [ "$code" != 0 ]; then tail -40 "$log"; echo "linux-packages-test.sh: $PRETTY_NAME: $reason" >&2; fi
  exit "$code"
}
trap finish EXIT
fail() { reason="$1"; exit 1; }

pick() { local found=("$PACKAGES"/Nyx-*-linux-*."$1"); echo "${found[0]}"; }
tarball="$(pick tar.gz)"
[ -f "$tarball" ] || fail "no .tar.gz in $PACKAGES"
name="$(basename "$tarball" .tar.gz)"
version="${name#Nyx-}"
version="${version%-linux-*}"

export DEBIAN_FRONTEND=noninteractive
case " $ID ${ID_LIKE:-} " in
  *" debian "*)
    apt-get update >>"$log" 2>&1
    # apt can't read a file that only root sees, and says so in a note.
    kind=deb
    put() { apt-get install -y "$(pick deb)"; }
    drop() { apt-get purge -y nyx-dictation; } ;;
  *" fedora "*)
    kind=rpm
    put() { dnf install -y "$(pick rpm)"; }
    drop() { dnf remove -y nyx-dictation; } ;;
  *suse*)
    zypper --non-interactive --gpg-auto-import-keys refresh >>"$log" 2>&1
    kind=rpm
    # The image leaves recommended packages out, a real desktop doesn't.
    put() { zypper --non-interactive install --recommends --allow-unsigned-rpm "$(pick rpm)"; }
    drop() { zypper --non-interactive remove nyx-dictation; } ;;
  *" arch "*)
    # Every desktop has a font and a graphics driver. Here pacman would pick the first of many.
    pacman -Syu --noconfirm ttf-dejavu vulkan-swrast >>"$log" 2>&1
    kind=arch
    put() { pacman -U --noconfirm "$(pick pkg.tar.zst)"; }
    drop() { pacman -R --noconfirm nyx-dictation; } ;;
  *) fail "no package for $PRETTY_NAME" ;;
esac

useradd -m someone
# Fedora's image has no `runuser` or `su`.
as_user() { chroot --userspec=someone / env -u XDG_DATA_HOME -u XDG_CONFIG_HOME HOME=/home/someone "$@"; }

# $1 is the installed program, $2 its folder.
check() {
  [ "$(as_user "$1" --version)" = "nyx $version" ] || fail "$1 is not version $version"
  # libssl finds its libcrypto only next to a program that loads both, as the writing engine does.
  local lost
  lost="$(find "$2" -type f \( -name '*.so*' -o -perm -100 \) ! -name libssl.so.3 -exec ldd {} + 2>/dev/null | grep 'not found' | sort -u || true)"
  [ -z "$lost" ] || fail "missing libraries: $lost"
  as_user "$2/lib/nyx/polish/llama-server" --version >>"$log" 2>&1 || fail "the writing engine doesn't start"
  # What one installs keeps its state in ~/.nyx, and `--quit` finds it there.
  as_user "$1" --headless-daemon --no-model --socket /home/someone/.nyx/ctl.sock >>"$log" 2>&1 &
  daemon=$!
  for _ in $(seq 1 100); do if [ -S /home/someone/.nyx/ctl.sock ]; then break; fi; sleep 0.1; done
  [ -S /home/someone/.nyx/ctl.sock ] || fail "Nyx doesn't start"
}
quit() {
  as_user "$1" --quit || fail "--quit exited with $?"
  wait "$daemon" || fail "Nyx did not quit cleanly"
  daemon=""
}

# What the feed says about the download for this computer's kind of package: $1 is the field.
offered() { sed -n "/\"linux-[a-z0-9]*-$kind\"/,/}/s/.*\"$1\": \"\\{0,1\\}\([^\",]*\).*/\\1/p" /tmp/feed.json; }

# Updates the installed package to $next. A desktop asks for a password and then runs this same command.
update_package() {
  local base file said target=() folder=/home/someone/.nyx/updates
  base="$(cat /opt/nyx/share/nyx/update-feed)"
  curl -fsS -o /tmp/feed.json "$base/nyx/desktop/beta.json" || fail "no feed at $base"
  file=/home/someone/download
  as_user curl -fsS -o "$file" "${base%/nyx}$(offered url)" || fail "no download at $(offered url)"
  target=("$(sed -n "s/.*\"\(linux-[a-z0-9]*-$kind\)\".*/\1/p" /tmp/feed.json)" "$next" "$(offered size)" "$(offered sha256)" "$(offered signature)")

  as_user mkdir -p "$folder"
  said="$(as_user /opt/nyx/bin/nyx --internal-update-check "$version" 0 /opt/nyx/share/nyx "$folder" 2>>"$log")"
  [ "$said" = "AVAILABLE	$next" ] || fail "the update isn't offered: $said"
  if as_user /opt/nyx/bin/nyx --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1; then fail "anyone can install an update"; fi
  as_user cp "$file" "$file.bad"
  printf 'x' | dd of="$file.bad" bs=1 seek=1000 conv=notrunc 2>>"$log"
  if /opt/nyx/bin/nyx --internal-update-install "$file.bad" "${target[@]}" >>"$log" 2>&1; then fail "a changed download was installed"; fi
  if /opt/nyx/bin/nyx --internal-update-install "$file" "${target[0]}" 9.9.9 "${target[@]:2}" >>"$log" 2>&1; then fail "a wrong version was installed"; fi
  [ "$(as_user /opt/nyx/bin/nyx --version)" = "nyx $version" ] || fail "a refused update changed something"

  /opt/nyx/bin/nyx --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1 || fail "the update doesn't install"
  [ "$(as_user /opt/nyx/bin/nyx --version)" = "nyx $next" ] || fail "the update left the old version"
  if /opt/nyx/bin/nyx --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1; then fail "the same version was installed again"; fi
  [ -z "$(ls -d /run/nyx-update-* 2>/dev/null)" ] || fail "the update left a copy behind"
}

put >>"$log" 2>&1 || fail "the package doesn't install"
for tool in curl wl-copy xclip; do command -v "$tool" >/dev/null || fail "$tool did not come with the package"; done
for file in applications/com.chriscorbell.nyx.desktop applications/com.chriscorbell.nyx.cancel.desktop applications/nyx.desktop icons/hicolor/512x512/apps/nyx.png; do
  [ -f "/usr/share/$file" ] || fail "no /usr/share/$file"
done
# The distributions have another program called `nyx`.
[ ! -e /usr/bin/nyx ] || fail "/usr/bin/nyx belongs to another package"
check /usr/bin/nyx-dictation /opt/nyx
if [ -n "$next" ]; then update_package; fi
quit /usr/bin/nyx-dictation

# The .tar.gz, while the libraries that came with the package are still here.
tar -xzf "$tarball" -C /home/someone
as_user "/home/someone/$name/install.sh" >>"$log" 2>&1 || fail "install.sh failed"
app=/home/someone/.local/lib/nyx
check /home/someone/.local/bin/nyx-dictation "$app"
grep -qx "Exec=\"$app/bin/nyx\"" /home/someone/.local/share/applications/com.chriscorbell.nyx.desktop || fail "the menu entry starts something else"
[ -f /home/someone/.local/share/applications/com.chriscorbell.nyx.cancel.desktop ] || fail "no entry for the key that cancels"
touch "$app/from-the-last-version"
as_user "/home/someone/$name/install.sh" >>"$log" 2>&1 || fail "install.sh can't update a running Nyx"
wait "$daemon" || fail "Nyx did not quit cleanly for the update"
daemon=""
[ ! -e "$app/from-the-last-version" ] || fail "a file of the last version is still there"
if [ -n "$next" ]; then
  check "$app/bin/nyx" "$app"
  touch "$app/from-the-last-version"
  said="$(echo APPLY | as_user "$app/bin/nyx" --internal-update-stage "$version" 0 "$app/share/nyx" /home/someone/.nyx/updates 2>>"$log")"
  [ "$said" = "STAGED	$next
APPLIED	$next" ] || fail "the .tar.gz doesn't update: $said"
  [ "$(as_user "$app/bin/nyx" --version)" = "nyx $next" ] && [ ! -e "$app/from-the-last-version" ] || fail "the update left the old version"
  kill -0 "$daemon" 2>/dev/null || fail "the update stopped the running Nyx"
  quit "$app/bin/nyx"
fi
as_user "$app/install.sh" --remove >>"$log" 2>&1 || fail "install.sh --remove failed"
left="$(find /home/someone -name '*nyx*' ! -path "/home/someone/$name*" ! -path '/home/someone/.nyx*')"
[ -z "$left" ] || fail "still there: $left"

drop >>"$log" 2>&1 || fail "the package doesn't uninstall"
for path in /opt/nyx /usr/bin/nyx-dictation /usr/share/applications/nyx.desktop /usr/share/icons/hicolor/512x512/apps/nyx.png; do
  [ ! -e "$path" ] || fail "$path is still there"
done
[ -f /home/someone/.nyx/history.sqlite ] || fail "the transcripts are gone"
echo "ok: $PRETTY_NAME, $version${next:+, updated to $next}"
