#!/usr/bin/env bash
# Packs the Linux build in .build into a .deb, an .rpm, an Arch package and a .tar.gz for everything else.
#
#   scripts/build.sh --release --version VERSION
#   scripts/linux-packages.sh VERSION OUT_DIR
#
# Build on Ubuntu 24.04, the oldest one that should run it: the program needs the C library it was built with.
# It uses nFPM, pinned by version and SHA-256, and keeps it in .toolchain. ORPHIC_QUICK_PACK=1 packs larger files in
# a fifth of the time, for tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
NFPM_VERSION="2.49.2"

[ $# -eq 2 ] || { sed -n '4,5p' "$0" | sed 's/^# *//' >&2; exit 2; }
VERSION="$1"
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]] || { echo "linux-packages.sh: '$VERSION' is not a version like 0.2.0" >&2; exit 2; }
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
case "$(uname -m)" in
  x86_64) arch=x64; ORPHIC_ARCH=amd64; nfpm_file=Linux_x86_64; nfpm_sha=494554fc9105c0bcea5c5e8e6cb9b4ac155ff5b22f27501c9e9e8d8803ca1c15 ;;
  aarch64) arch=arm64; ORPHIC_ARCH=arm64; nfpm_file=Linux_arm64; nfpm_sha=c8fbda66464c76d0dff238ac6edbca5d818c14b333a10611f7dd9a492b7cefde ;;
  *) echo "linux-packages.sh: no packages for $(uname -m)" >&2; exit 1 ;;
esac
cd "$ROOT"
built="$(cat .build/resources/VERSION 2>/dev/null || true)"
[ "$built" = "$VERSION" ] || { echo "linux-packages.sh: .build holds version '$built'; run scripts/build.sh --release --version $VERSION first" >&2; exit 1; }

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
NFPM="$ROOT/.toolchain/nfpm-$NFPM_VERSION/nfpm"
if [ ! -x "$NFPM" ]; then
  curl -fsSL --retry 3 -o "$work/nfpm.tar.gz" "https://github.com/goreleaser/nfpm/releases/download/v$NFPM_VERSION/nfpm_${NFPM_VERSION}_$nfpm_file.tar.gz"
  echo "$nfpm_sha  $work/nfpm.tar.gz" | sha256sum -c - >/dev/null || { echo "linux-packages.sh: nFPM is not the pinned download" >&2; exit 1; }
  mkdir -p "$(dirname "$NFPM")"
  tar -xzf "$work/nfpm.tar.gz" -C "$(dirname "$NFPM")" nfpm
fi

SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-$(git log -1 --format=%ct)}"
umask 022
export ORPHIC_ARCH ORPHIC_VERSION="$VERSION" ORPHIC_STAGE="$work/stage" ORPHIC_KINDS="$work/kinds" SOURCE_DATE_EPOCH
name="Orphic-$VERSION-linux-$arch"

# llama.cpp's build wants OpenSSL 3 to start, though Orphic never lets it use the network. Some distributions have
# moved on to OpenSSL 4, so the libraries come along.
add_openssl() {
  local lib path
  for lib in libssl.so.3 libcrypto.so.3; do
    path="$(ldd .build/polish/engine/libllama-common.so.1 | awk -v lib="$lib" '$1 == lib { print $3 }')"
    [ -f "$path" ] || { echo "linux-packages.sh: this computer has no $lib" >&2; exit 1; }
    install -m 0755 "$path" "$1/lib/orphic/polish/$lib"
  done
  install -m 0644 /usr/share/common-licenses/Apache-2.0 "$1/lib/orphic/polish/LICENSE-OpenSSL"
}

PREFIX="$ORPHIC_STAGE/opt/orphic" DATA_DIR="$ORPHIC_STAGE/usr/share" ENTRY_EXEC=/usr/bin/orphic bash scripts/install.sh >/dev/null
add_openssl "$ORPHIC_STAGE/opt/orphic"
cp packaging/linux/nfpm.yaml "$work/nfpm.yaml"
squeeze=-9
if [ -n "${ORPHIC_QUICK_PACK:-}" ]; then
  sed -i 's/^  compression: xz$/  compression: gzip:1/' "$work/nfpm.yaml"
  squeeze=-1
fi
install -d -m 0755 "$ORPHIC_KINDS"
for kind in deb rpm arch; do echo "$kind" > "$ORPHIC_KINDS/$kind"; done
for kind in deb rpm archlinux; do
  case "$kind" in archlinux) file="$name.pkg.tar.zst" ;; *) file="$name.$kind" ;; esac
  "$NFPM" package --config "$work/nfpm.yaml" --packager "$kind" --target "$OUT/$file" >/dev/null &
done
DATA_DIR="" PREFIX="$work/tar/$name" bash scripts/install.sh >/dev/null
add_openssl "$work/tar/$name"
install -d -m 0755 "$work/tar/$name/share/applications"
install -m 0644 packaging/linux/*.desktop "$work/tar/$name/share/applications/"
install -m 0755 packaging/linux/install.sh "$work/tar/$name/install.sh"
tar --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner -cf - -C "$work/tar" "$name" | gzip -n "$squeeze" > "$OUT/$name.tar.gz"
for job in $(jobs -p); do wait "$job"; done
(cd "$OUT" && du -h "$name".*)
