#!/usr/bin/env bash
# Fetches the engine that runs Polish models: llama.cpp's own release build, pinned by version and SHA-256.
# Only llama-server and the libraries it loads are kept, in .build/polish/engine, and every build of Orphic brings them.
#
#   scripts/fetch-polish-engine.sh [macos-arm64|linux-x86_64|linux-arm64|windows-x86_64]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="b13729"

target="${1:-}"
if [ -z "$target" ]; then
  case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) target=macos-arm64 ;;
    Linux-x86_64) target=linux-x86_64 ;;
    Linux-aarch64) target=linux-arm64 ;;
    MINGW*-x86_64|MSYS*-x86_64) target=windows-x86_64 ;;
    *) echo "fetch-polish-engine.sh: no Polish engine for $(uname -s) $(uname -m); Orphic uses basic cleanup there" >&2; exit 0 ;;
  esac
fi
case "$target" in
  macos-arm64) asset="macos-arm64"; sha=3b8458cfc42f940fd9d13c442674900f20f5c143701e153ab706698689225bbf ;;
  linux-x86_64) asset="ubuntu-vulkan-x64"; sha=5d42555c3cb8ca9094cde56b158dd30bad2e4f192a163d0b479c6bb621465817 ;;
  linux-arm64) asset="ubuntu-vulkan-arm64"; sha=796c65a757728d4cb2ba5192a54f9522e51262480ef24e01054374e3dbc4955b ;;
  windows-x86_64) asset="win-vulkan-x64"; sha=7d44fb73f38344cdcf69d92e1617586d34074e32ac7ec53c9c27d924f772edb2 ;;
  *) echo "fetch-polish-engine.sh: unknown target '$target'" >&2; exit 2 ;;
esac

dest="$ROOT/.build/polish/engine"
stamp="$VERSION $target $sha"
if [ -f "$dest/.stamp" ] && [ "$(cat "$dest/.stamp")" = "$stamp" ]; then
  echo "ok: Polish engine $VERSION ($target)"
  exit 0
fi

mkdir -p "$ROOT/.build/polish"
work="$(mktemp -d "$ROOT/.build/polish/fetch.XXXXXX")"
trap 'rm -rf "$work"' EXIT
file="llama-$VERSION-bin-$asset.tar.gz"
if [ "$target" = windows-x86_64 ]; then file="llama-$VERSION-bin-$asset.zip"; fi
curl -fsSL --retry 3 -o "$work/$file" "https://github.com/ggml-org/llama.cpp/releases/download/$VERSION/$file"
if command -v sha256sum >/dev/null 2>&1; then got="$(sha256sum "$work/$file" | awk '{print $1}')"; else got="$(shasum -a 256 "$work/$file" | awk '{print $1}')"; fi
if [ "$got" != "$sha" ]; then
  echo "fetch-polish-engine.sh: $file has SHA-256 $got, expected $sha" >&2
  exit 1
fi
mkdir "$work/all" "$work/engine"
if [ "$target" = windows-x86_64 ]; then
  # Git Bash can't open a zip, but Windows' own tar can.
  if command -v cygpath >/dev/null 2>&1; then
    "$(cygpath -u "${SYSTEMROOT:-C:/Windows}")/System32/tar.exe" -xf "$(cygpath -w "$work/$file")" -C "$(cygpath -w "$work/all")"
  else
    unzip -q "$work/$file" -d "$work/all"
  fi
  cp "$work/all/llama-server.exe" "$work/all/LICENSE-LLVM-OpenMP" "$work/engine/"
else
  tar -xzf "$work/$file" -C "$work/all" --strip-components 1
  cp "$work/all/llama-server" "$work/all/LICENSE" "$work/engine/"
fi
# Copy each library once, under the one name the others load it by, so signing never meets a symlink.
if [ "$target" = windows-x86_64 ]; then
  libs="$(cd "$work/all" && ls | grep -E '^(llama-server-impl|llama-common|mtmd|llama|ggml|ggml-base|ggml-vulkan|ggml-cpu-.*|libomp)\.dll$')"
elif [ "$target" = macos-arm64 ]; then
  libs="libllama-server-impl.dylib libllama-common.1.dylib libmtmd.1.dylib libllama.1.dylib libggml.1.dylib libggml-cpu.1.dylib libggml-blas.1.dylib libggml-metal.1.dylib libggml-rpc.1.dylib libggml-base.1.dylib"
else
  libs="$(cd "$work/all" && ls | grep -E '^lib(llama-server-impl\.so|(llama-common|mtmd|llama|ggml|ggml-base|ggml-rpc)\.so\.[0-9]+|ggml-(cpu|vulkan).*\.so)$')"
fi
for lib in $libs; do cp -L "$work/all/$lib" "$work/engine/$lib"; done
echo "$stamp" > "$work/engine/.stamp"
rm -rf "$dest"
mv "$work/engine" "$dest"
echo "ok: fetched Polish engine $VERSION ($target), $(du -sh "$dest" | awk '{print $1}')"
