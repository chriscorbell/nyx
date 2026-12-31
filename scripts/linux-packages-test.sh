#!/usr/bin/env bash
# Installs, uses and removes Orphic the way the distribution it runs on does it, and tries the .tar.gz too.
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

pick() { local found=("$PACKAGES"/Orphic-*-linux-*."$1"); echo "${found[0]}"; }
tarball="$(pick tar.gz)"
[ -f "$tarball" ] || fail "no .tar.gz in $PACKAGES"
name="$(basename "$tarball" .tar.gz)"
version="${name#Orphic-}"
version="${version%-linux-*}"

export DEBIAN_FRONTEND=noninteractive
case " $ID ${ID_LIKE:-} " in
  *" debian "*)
    apt-get update >>"$log" 2>&1
    # apt can't read a file that only root sees, and says so in a note.
    kind=deb
    put() { apt-get install -y "$(pick deb)"; }
    drop() { apt-get purge -y orphic; } ;;
  *" fedora "*)
    kind=rpm
    put() { dnf install -y "$(pick rpm)"; }
    drop() { dnf remove -y orphic; } ;;
  *suse*)
    zypper --non-interactive --gpg-auto-import-keys refresh >>"$log" 2>&1
    kind=rpm
    # The image leaves recommended packages out, a real desktop doesn't.
    put() { zypper --non-interactive install --recommends --allow-unsigned-rpm "$(pick rpm)"; }
    drop() { zypper --non-interactive remove orphic; } ;;
  *" arch "*)
    # Every desktop has a font and a graphics driver. Here pacman would pick the first of many.
    pacman -Syu --noconfirm ttf-dejavu vulkan-swrast >>"$log" 2>&1
    kind=arch
    put() { pacman -U --noconfirm "$(pick pkg.tar.zst)"; }
    drop() { pacman -R --noconfirm orphic; } ;;
  *) fail "no package for $PRETTY_NAME" ;;
esac

useradd -m someone
# Fedora's image has no `runuser` or `su`.
as_user() { chroot --userspec=someone / env -u XDG_DATA_HOME -u XDG_CONFIG_HOME HOME=/home/someone "$@"; }

# $1 is the installed program, $2 its folder.
check() {
  [ "$(as_user "$1" --version)" = "orphic $version" ] || fail "$1 is not version $version"
  # libssl finds its libcrypto only next to a program that loads both, as the writing engine does.
  local lost
  lost="$(find "$2" -type f \( -name '*.so*' -o -perm -100 \) ! -name libssl.so.3 -exec ldd {} + 2>/dev/null | grep 'not found' | sort -u || true)"
  [ -z "$lost" ] || fail "missing libraries: $lost"
  as_user "$2/lib/orphic/polish/llama-server" --version >>"$log" 2>&1 || fail "the writing engine doesn't start"
  # What one installs keeps its state in ~/.orphic, and `--quit` finds it there.
  as_user "$1" --headless-daemon --no-model --socket /home/someone/.orphic/ctl.sock >>"$log" 2>&1 &
  daemon=$!
  for _ in $(seq 1 100); do if [ -S /home/someone/.orphic/ctl.sock ]; then break; fi; sleep 0.1; done
  [ -S /home/someone/.orphic/ctl.sock ] || fail "Orphic doesn't start"
}
quit() {
  as_user "$1" --quit || fail "--quit exited with $?"
  wait "$daemon" || fail "Orphic did not quit cleanly"
  daemon=""
}

# What the feed says about the download for this computer's kind of package: $1 is the field.
offered() { sed -n "/\"linux-[a-z0-9]*-$kind\"/,/}/s/.*\"$1\": \"\\{0,1\\}\([^\",]*\).*/\\1/p" /tmp/feed.json; }

# Updates the installed package to $next. A desktop asks for a password and then runs this same command.
update_package() {
  local base file said target=() folder=/home/someone/.orphic/updates
  base="$(cat /opt/orphic/share/orphic/update-feed)"
  curl -fsS -o /tmp/feed.json "$base/orphic/desktop/beta.json" || fail "no feed at $base"
  file=/home/someone/download
  as_user curl -fsS -o "$file" "${base%/orphic}$(offered url)" || fail "no download at $(offered url)"
  target=("$(sed -n "s/.*\"\(linux-[a-z0-9]*-$kind\)\".*/\1/p" /tmp/feed.json)" "$next" "$(offered size)" "$(offered sha256)" "$(offered signature)")

  as_user mkdir -p "$folder"
  said="$(as_user /opt/orphic/bin/orphic --internal-update-check "$version" 0 /opt/orphic/share/orphic "$folder" 2>>"$log")"
  [ "$said" = "AVAILABLE	$next" ] || fail "the update isn't offered: $said"
  if as_user /opt/orphic/bin/orphic --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1; then fail "anyone can install an update"; fi
  as_user cp "$file" "$file.bad"
  printf 'x' | dd of="$file.bad" bs=1 seek=1000 conv=notrunc 2>>"$log"
  if /opt/orphic/bin/orphic --internal-update-install "$file.bad" "${target[@]}" >>"$log" 2>&1; then fail "a changed download was installed"; fi
  if /opt/orphic/bin/orphic --internal-update-install "$file" "${target[0]}" 9.9.9 "${target[@]:2}" >>"$log" 2>&1; then fail "a wrong version was installed"; fi
  [ "$(as_user /opt/orphic/bin/orphic --version)" = "orphic $version" ] || fail "a refused update changed something"

  /opt/orphic/bin/orphic --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1 || fail "the update doesn't install"
  [ "$(as_user /opt/orphic/bin/orphic --version)" = "orphic $next" ] || fail "the update left the old version"
  if /opt/orphic/bin/orphic --internal-update-install "$file" "${target[@]}" >>"$log" 2>&1; then fail "the same version was installed again"; fi
  [ -z "$(ls -d /run/orphic-update-* 2>/dev/null)" ] || fail "the update left a copy behind"
}

put >>"$log" 2>&1 || fail "the package doesn't install"
for tool in curl wl-copy xclip; do command -v "$tool" >/dev/null || fail "$tool did not come with the package"; done
for file in applications/com.chriscorbell.orphic.desktop applications/com.chriscorbell.orphic.cancel.desktop applications/orphic.desktop icons/hicolor/512x512/apps/orphic.png; do
  [ -f "/usr/share/$file" ] || fail "no /usr/share/$file"
done
# The distributions have another program called `orphic`.
[ ! -e /usr/bin/orphic ] || fail "/usr/bin/orphic belongs to another package"
check /usr/bin/orphic /opt/orphic
if [ -n "$next" ]; then update_package; fi
quit /usr/bin/orphic

# The .tar.gz, while the libraries that came with the package are still here.
tar -xzf "$tarball" -C /home/someone
as_user "/home/someone/$name/install.sh" >>"$log" 2>&1 || fail "install.sh failed"
app=/home/someone/.local/lib/orphic
check /home/someone/.local/bin/orphic "$app"
grep -qx "Exec=\"$app/bin/orphic\"" /home/someone/.local/share/applications/com.chriscorbell.orphic.desktop || fail "the menu entry starts something else"
[ -f /home/someone/.local/share/applications/com.chriscorbell.orphic.cancel.desktop ] || fail "no entry for the key that cancels"
touch "$app/from-the-last-version"
as_user "/home/someone/$name/install.sh" >>"$log" 2>&1 || fail "install.sh can't update a running Orphic"
wait "$daemon" || fail "Orphic did not quit cleanly for the update"
daemon=""
[ ! -e "$app/from-the-last-version" ] || fail "a file of the last version is still there"
if [ -n "$next" ]; then
  check "$app/bin/orphic" "$app"
  touch "$app/from-the-last-version"
  said="$(echo APPLY | as_user "$app/bin/orphic" --internal-update-stage "$version" 0 "$app/share/orphic" /home/someone/.orphic/updates 2>>"$log")"
  [ "$said" = "STAGED	$next
APPLIED	$next" ] || fail "the .tar.gz doesn't update: $said"
  [ "$(as_user "$app/bin/orphic" --version)" = "orphic $next" ] && [ ! -e "$app/from-the-last-version" ] || fail "the update left the old version"
  kill -0 "$daemon" 2>/dev/null || fail "the update stopped the running Orphic"
  quit "$app/bin/orphic"
fi
as_user "$app/install.sh" --remove >>"$log" 2>&1 || fail "install.sh --remove failed"
left="$(find /home/someone -name '*orphic*' ! -path "/home/someone/$name*" ! -path '/home/someone/.orphic*')"
[ -z "$left" ] || fail "still there: $left"

drop >>"$log" 2>&1 || fail "the package doesn't uninstall"
for path in /opt/orphic /usr/bin/orphic /usr/share/applications/orphic.desktop /usr/share/icons/hicolor/512x512/apps/orphic.png; do
  [ ! -e "$path" ] || fail "$path is still there"
done
[ -f /home/someone/.orphic/history.sqlite ] || fail "the transcripts are gone"
echo "ok: $PRETTY_NAME, $version${next:+, updated to $next}"
