# Intel Mac, Linux, and Windows

Nyx is macOS-first, with a pure cross-platform Blood core (`src/`, `libs/hex_dsp/`, `libs/hex_asr/`, `libs/hex_tagger/`, `libs/hex_net/`, binary root `cmd/hex/`),
upstream `pkg/ui` windowing, and thin per-OS host bridges under `libs/hex_host/` (pure-Blood `@target`-gated `@export` modules alongside small C/ObjC shims).
All platforms share the same C ABI declared in `libs/hex_host/mac/hex_host.h` and bound in
`libs/hex_host/host.blood` (the `hex_mac_*` and `hex_asr_*` symbol names are kept to avoid
churning `src/host/*.blood` while the ports stabilize).

## Platform status

| Platform | Status | Notes |
|---|---|---|
| macOS `arm64` | Production / daily driver | Full feature set, Metal ASR, Liquid Glass HUD. |
| macOS `x86_64` (Intel) | Host & build script ready | All 17 `libs/hex_host/mac/*.{c,m}` pass `clang -arch x86_64 -Wall -Wextra -Werror`. Build `x86_64` `transcribe.cpp` libs, then run `./scripts/build.sh --arch x86_64`. |
| Linux `x86_64` | Dictation, rewriting, meetings, tray and settings work on real desktops | Tested end to end on GNOME 50, KDE Plasma 6.6 and Xfce (X11), see [Linux desktops](#linux-desktops). CI runs the Blood tests, the host tests under ASan and UBSan, and installs the [packages](#the-linux-packages) on Debian and Fedora. 16 stubs remain in `libs/hex_host/linux_stubs.blood`. AMD and NVIDIA cards are untested. |
| Linux `arm64` | Scripts wired, unverified | `scripts/install-toolchain.sh` installs `blood-0.0.25-linux-arm64.tar.gz` and `wgpu-linux-aarch64-release.zip` (`v29.0.1.1`), and `scripts/build-transcribe.sh linux-arm64` exists (without x86 AVX2/FMA/F16C flags); not yet verified on `aarch64`. |
| Windows `x86_64` | Dictation, rewriting, meetings, tray and settings work on a Windows 11 laptop | Built on Blood 0.0.25 + `transcribe.cpp` (Vulkan + CPU, delay-loaded `vulkan-1.dll`) + `pkg/ui` Win32/D3D12 (`f3fc22cb0b`): `nyx.exe` (`/SUBSYSTEM:WINDOWS`, stamped `IDI_APP`, `VERSIONINFO`, `RT_MANIFEST`), `nyx.com` (CUI shim, `KERNEL32.dll` only), and `hex_dsp.dll` build and stage via `scripts/build.sh`; `blood check --all-errors`, `scripts/test.sh` (workspace tests, 0 lint findings, 6/6 C11 host test suites), `scripts/verify-dsp.sh`, `--transcribe-wav` (Vulkan, `--stream`, and `GGML_DISABLE_VULKAN=1` CPU fallback with `vulkan-1.dll` unloaded), `--headless-daemon` + `ctl.sh`/`ctl.ps1`, and `--headless-render` all pass. 9 stubs remain in `libs/hex_host/win_stubs.blood` (4 calendar, and 5 for things only Linux needs). |

## Model folders

Nyx keeps its speech models in `models` inside its state folder (`~/.nyx`, or `~/.nyx-dev` for a development build) and
downloads new ones there. When it starts, it links in the models that Hex already downloaded, so they take no extra disk
space and stay when Hex is removed (`src/model/folder.blood`). It never changes anything in Hex's folder. If the two
folders are on different disks, it uses the models from Hex's folder.

`shared_hex_data_dir_env()` in `src/model/download.blood` finds Hex's folder, for its models and for **Import from Hex 3**
(`HEX_APPLICATION_SUPPORT_DIR` overrides all):

- **macOS:** `~/Library/Application Support/hex`
- **Linux:** `$XDG_DATA_HOME/hex` (when absolute), else `~/.local/share/hex`
- **Windows:** `%APPDATA%/hex` (else `%USERPROFILE%/AppData/Roaming/hex`) for roaming data; `shared_hex_local_dir_env()` uses `%LOCALAPPDATA%/hex` (else `%USERPROFILE%/AppData/Local/hex`) for machine-local models

## Writing model engine

`scripts/install-toolchain.sh` also runs `scripts/fetch-polish-engine.sh`, which downloads a pinned llama.cpp release
build, checks its SHA-256 and keeps `llama-server` with its libraries in `.build/polish/engine`.

| Platform | Engine | Notes |
|---|---|---|
| macOS `arm64` | Metal | Bundled in `Contents/Helpers/polish`. |
| Linux `x86_64` | Vulkan or CPU | Installed in `lib/nyx/polish`. Needs OpenSSL 3 (`libssl3`). |
| Linux `arm64` | Vulkan or CPU | Not yet run. |
| Windows `x86_64` | Vulkan or CPU | In `polish\engine` beside `nyx.exe`, with its own copy of the Visual C++ runtime. |
| macOS `x86_64` | None | Setup and Settings offer basic cleanup only. |

On Windows and Linux the first start of a model times it on the processor and on the graphics card, which takes half a
minute to a minute and a half. The card is used when it is at least 1.5 times as quick; the graphics built into most laptops
aren't, and take longer to start. A fast card of its own is used without the comparison.
The answer is kept in `speed.json` next to the models, until the engine or the cards change. To time a model again, delete that file.

The `start` folder there holds what the engine made of Nyx's own instructions, so it doesn't read them again at every
start. Nothing that was dictated is in it.

## Microphone on Windows

Windows can take a second to set up a laptop's own microphone, and the first words would be lost. So Nyx sets the microphone
up while nothing is being recorded, without listening (`src/audio_ready.blood`). Pressing the key then only has to start it, which
took 8 to 17 ms on a laptop that needed 550 to 1,800 ms before. Windows shows its microphone icon only while Nyx listens,
and a microphone that is just set up uses no processor time. Bluetooth headsets are left alone, because setting up their
microphone can switch the headphones to call quality.

## Linux desktops

What an app may do differs a lot between Linux desktops, so Nyx goes about it differently on each.

| | GNOME (Wayland) | KDE Plasma (Wayland) | X11 |
|---|---|---|---|
| Hears the key | GNOME watches it, after one question | KDE watches it, after one question | Directly |
| First suggestion | Super+X | Super+X | Right Alt, or left Alt where the right one is AltGr |
| Cancels with Esc | After a question of its own | After a question of its own, and once the shortcut is let go | Yes |
| Pastes with | Shift+Insert | Ctrl+V, or Ctrl+Shift+V in terminals | Ctrl+V, Ctrl+Shift+V in terminals, Shift+Insert in xterm and rxvt |
| Asks to press keys | Once | Once, and says so at every start | Never |
| Shows the pill through | X11 (Xwayland), and not at all without it | Layer shell | X11 |
| Tray icon | Needs the AppIndicator extension, which Ubuntu has | Yes | Yes |
| Title bar | Nyx's own | KDE's | Nyx's own |

- **Shortcuts.** A Wayland app can't see keys pressed in other apps. The desktop's `GlobalShortcuts` portal watches Nyx's
  for it (`libs/hex_host/linux/shortcuts_linux.c`, `src/hotkey/desktop.blood`). The user can change the keys later in the
  desktop's own settings, and Nyx follows. Without the portal, Nyx reads `/dev/input`, which needs the `input` group.
- **Esc.** Watching a shortcut takes the key away from every other app, so Nyx holds Esc only while there is a dictation to
  cancel (`libs/hex_host/linux/cancel_linux.c`). That needs a desktop entry of its own, `com.chriscorbell.nyx.cancel`:
  GNOME keeps only the last list of shortcuts an app asked for, and would ask again for each new one.
- **Esc while the shortcut is held.** The desktop sees Super+Esc then, which GNOME keeps for itself. KDE says the shortcut
  went up as soon as any other key goes down, so there Esc only works after letting go and hands-free. GNOME stops repeating
  "pressed" when another key goes down, and still says when the shortcut's own key goes up. It says nothing when a
  modifier goes up first. So a release that comes more than 100 ms after the last repeat, by GNOME's own time stamps,
  cancels the dictation if it hasn't been pasted yet. For one key that presses several, like the Copilot key, the repeats
  stopping is enough, once Nyx has seen that key report a release and never miss one.
- **A frozen desktop** stops repeating too. Before Nyx believes the silence, it asks GNOME Shell for a property, which
  only comes back once the shell is running again.
- **At login** Nyx can start before the portal does. It keeps looking for two minutes, and **Re-check** in the setup looks
  again at any time.
- **A key by itself.** The portals only take a key with a modifier, so a lone Alt works on X11 only: GNOME never reports that
  the key went up, and KDE reports nothing until it does. On X11, letting go of Alt would open an app's menu and the text
  would be lost, so Nyx taps a key without a meaning while Alt is held (`libs/hex_host/linux/keymap_linux.c`).
- **Pasting.** `libs/hex_host/linux_paste.blood` puts the text on the clipboard, presses the keys through the
  `RemoteDesktop` portal or `XTest`, and puts the old clipboard back. GNOME doesn't say which app has the keyboard, and
  Shift+Insert is the one shortcut that also works in terminals. They paste the *selected* text with it, so the text goes
  in both places. Setup asks for the permission, never the first dictation.
- **Clipboard managers.** `wl-copy` 2.3 can ask them not to keep a text, and Nyx does. With an older one, KDE's clipboard
  history keeps every dictation.
- **Windows and the pill.** GNOME has no layer shell, so a Wayland window can't stay on top or keep out of the way of the
  keyboard there. Nyx's windows use X11 on GNOME (`libs/hex_host/linux/windows_linux.c`). `NYX_WAYLAND_DISPLAY` keeps the
  name of the Wayland display for everything else. When X11 doesn't answer there, Nyx leaves the pill out: it would take
  the keyboard, and the text would be pasted into it.
- **The title bar.** The page header is the title bar: it holds the window's buttons and moves the window
  (`src/companion/chrome.blood`). On X11, which includes GNOME, Nyx tells the desktop to leave its own title bar off and
  draws the round corners and the shadow in a see-through margin around the window. Only the client that got a press may
  ask the desktop to move or resize the window, and `pkg/ui` has the window's presses. So
  `libs/hex_host/linux/frame_linux.c` lays invisible windows over the header and along the edges, with holes for the
  header's controls. The buttons' order comes from the desktop. A native Wayland window can't hand its frame over without a
  change in `pkg/ui`, so KDE's title bar stays, and so does that of an X11 desktop without `_NET_WM_MOVERESIZE`.
- **Desktop entries.** The portals only listen to an app with a desktop entry. `scripts/install.sh` and the packages
  install the ones in `packaging/linux`, and Nyx adds its own when it finds none.
- **Media, tray and menu.** `playerctl` pauses players. The tray icon is a `StatusNotifierItem`, and its menu goes over
  `com.canonical.dbusmenu` (`menu_linux.c`). Trays draw no hints beside an item, so "hold Right Alt" goes in its label.

## The title bar on Windows

`pkg/ui` can already leave the title bar's buttons to the app. It moves the window, opens the snap layouts over the
maximize button and acts on clicks, but only on buttons 32 points high. `libs/hex_host/windows/frame_win.c` makes them as
high as the page header, tells Nyx which one the mouse is on, so it can draw them, and opens the window menu on a right
click.

## Call sound on Windows

`libs/hex_host/windows/loopback_win.c` records the output a call plays on: everything that comes out of those speakers or
that headset. Windows can also record a single app, but that leaves out sound marked as communications, which is what the
Teams app plays: in a real call such a recording had the right length and nothing in it. Recording the output works for
every app, also while the speakers are muted, as long as the app keeps playing. The Teams app doesn't. It switches its own
speaker off when the computer is muted, and then there is nothing to record.

- **Which output:** the one used by an app that is on the microphone, a known call app first. Without one, whichever is
  playing. Nyx looks once a second, so a recording follows a call that moves from the speakers to a headset.
- **Silence:** an output that plays nothing sends nothing. Nyx fills those gaps, so both tracks stay the same length.
- **Other sound:** music or a video on the same output ends up in the recording too, as it does on Linux.

## Names in calls

`libs/hex_host/call_watch.blood` watches a Teams or Slack call on both systems and turns what's in its window into the same
snapshots the Mac makes, so the rules in `src/meeting/` stay the same everywhere. Reading a window takes about 20 ms, four
times a second, on a thread of its own.

- **Windows:** `libs/hex_host/windows/call_win.c` asks UI Automation for the tiles of the call, with everything in them, in one request.
  In a browser it asks the page itself, because Edge leaves the page out of the window while it shows a dialog, such as the one
  for choosing what to share. Chrome on Linux does the same, so lines there stay **Them** until the dialog is closed.
- **Linux:** `libs/hex_host/linux/call_linux.c` asks for them over AT-SPI. A browser or Electron app decides at its start whether to
  take part, so the service has to be on before that. `libs/hex_host/linux_call.blood` also reads the address of the page, for the
  name of the call. It drops everything after the path, which can hold a meeting's password.
- **A call out of sight:** a page that isn't shown stops, and its outline stays on whoever spoke last. Windows says when a window
  is minimized or on another desktop. Covered windows and Linux don't tell, so names only count while the clock in the Teams
  window runs (`src/meeting/teams_speakers.blood`). The clock is the first length of time in a toolbar.
- **Two Teams pages:** guests who join in a browser get a different page from the one in the Teams app. It has none of the
  marks the app puts on the name and on your own tile, so the reader goes by the picture or video in the tile there.

## Building `transcribe.cpp` static libs

Static archives are never committed (`.build/` and `libs/hex_host/vendor/` are gitignored).
When `NYX_TOOLCHAIN_URL` (or `NYX_TOOLCHAIN_REPO` + `NYX_TOOLCHAIN_TAG`) is set,
`scripts/install-toolchain.sh` downloads and SHA-256-verifies the pinned prebuilt bundles on
macOS `arm64` (`7547c1c`, `--print-transcribe-pin`, carrying the Parakeet Mel/decoder hooks and pruned `.metallib`s)
and Windows `x86_64` (`7e3eca5` Vulkan + CPU, `--print-transcribe-win-pin`). Without a prebuilt mirror,
Windows falls back to building from source when `VULKAN_SDK` and `cmake` are present. For Linux, Intel Mac,
or rebuilding from source, use `scripts/build-transcribe.sh`
(pinned to reachable `anomalyco/transcribe.cpp` commit `7e3eca5`, matching `scripts/install-toolchain.sh --print-transcribe-source-ref`):

```sh
./scripts/build-transcribe.sh macos-arm64 --install
./scripts/build-transcribe.sh macos-x86_64 --install
./scripts/build-transcribe.sh linux-x86_64 --install          # CPU (AVX2/FMA/F16C)
./scripts/build-transcribe.sh linux-x86_64 --vulkan --install # optional Vulkan backend
./scripts/build-transcribe.sh linux-arm64 --install             # CPU (not yet verified on aarch64)
./scripts/build-transcribe.sh windows-x86_64 --vulkan --install # Vulkan + CPU (optional rebuild from source; needs VULKAN_SDK)
./scripts/build-transcribe.sh windows-x86_64 --install          # standalone CPU-only archive (not accepted by build.sh)
```

On Windows, run from Git Bash with CMake and Visual Studio 2022 Build Tools (`VC.Tools.x86.x64`);
when `ninja` is on `PATH`, the script loads `vcvars64.bat` automatically via `vswhere.exe` and
builds with `cl.exe` (otherwise it falls back to CMake's default Visual Studio generator with
`-A x64`). Archives are built with `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL` (`/MD`) to match
Blood 0.0.23 (`-fms-runtime-lib=dll`, `/NODEFAULTLIB:libcmt`), producing `transcribe.lib`,
`ggml.lib`, `ggml-cpu.lib`, `ggml-base.lib`, and (with `--vulkan`) `ggml-vulkan.lib` plus a copied
`vulkan-1.lib` import library so Blood's package-confined `-Lvendor/transcribe/lib` resolves it
without an absolute SDK path. Static C consumers on Windows must pass `-DTRANSCRIBE_STATIC` (and
`-D_CRT_SECURE_NO_WARNINGS` for `asr_shim.c`) and link `advapi32` (plus `vulkan-1` and `delayimp`
for Vulkan).

For Intel Mac, then build with:

```sh
./scripts/build.sh --arch x86_64 --unsigned
```

## Building and testing on Linux

Most of the Linux host lives in pure Blood under `libs/hex_host/linux_{util,runtime,paste,net,ui,icon,stubs}.blood`
(every `@export` and `extern service` guarded with `@target(os: "linux")`, keeping `hex_host` strictly `.Net`-free):
clipboard/paste, `curl` + `flock` + `std.crypto.Sha256` model downloads, XDG autostart/trash/desktop actions,
descriptor-relative atomic writes (`std.os.DirFd`), file dialogs,
a pure-Blood PNG icon loader and premultiplied resizer (`linux_icon.blood`, serving `hex_mac_icon_rgba` for 8-bit
non-interlaced color types 0/2/4/6 with CRC-32 + `std.compress.deflate.inflate_zlib` and no-symlink bounded reads),
and [16 stubs](#linux) (`linux_stubs.blood`).

The C11 files under `libs/hex_host/linux/` do what needs a system library: PipeWire, PulseAudio and ALSA audio, X11 and
evdev keys, the portals, the tray and its menu, the pill's window on X11, and the Blood state anchor. They load `libX11`,
`libXtst` and `libdbus-1` with `dlopen` and compile with `clang` or `gcc`
(`-D_GNU_SOURCE -Wall -Wextra -Werror -pthread`). Only `libxcb` is linked.

### Build dependencies (Linux UI + `wgpu-native` v29)

To compile the native `pkg/ui` Wayland/X11 + Vulkan renderer (rather than a headless-test-only
build), install **Clang 19+** (required for C23 `#embed` in `pkg/ui/linux/shaders_wgsl.h`), a
**Vulkan driver**, and the development packages for **Wayland**, **XCB**, **xkbcommon**,
**FreeType**, **HarfBuzz**, and **Fontconfig** (plus `git`, `cmake`, `curl`, and `unzip` for
toolchain and `transcribe.cpp` setup):

- **Arch Linux:** `pacman -S clang git cmake curl unzip wayland libxcb libxkbcommon freetype2 harfbuzz fontconfig vulkan-icd-loader` plus a Vulkan driver (`vulkan-radeon`, `vulkan-intel`, `nvidia-utils`, or `vulkan-swrast` for software rendering).
- **Debian / Ubuntu:** `apt install clang-19 git cmake curl unzip libwayland-dev libxcb1-dev libxkbcommon-dev libfreetype-dev libharfbuzz-dev libfontconfig-dev mesa-vulkan-drivers` (any `clang-19` through `clang-24` is auto-detected when unversioned `clang` is older than 19).

`scripts/install-toolchain.sh` automatically downloads, SHA-256-verifies, and unpacks the pinned
`gfx-rs/wgpu-native` `v29.0.1.1` release (`linux-x86_64` and `linux-arm64`) into
`.toolchain/wgpu-native-v29.0.1.1/` (idempotent via `.sha256`; set `NYX_SKIP_WGPU=1` to skip).
Because Blood clears `CPATH` and `C_INCLUDE_PATH` when compiling native packages, `scripts/build.sh`
generates `.build/wgpu-cc` and exports `BLOOD_CC` (when `BLOOD_CC` is unset and
`NYX_NO_WGPU` is not `1`), passing `-DUI_LINUX_HAS_WGPU=1 -I<prefix>/include` and (only when
linking) `-L<prefix>/lib -Wl,-rpath,$ORIGIN -Wl,-rpath,$ORIGIN/../lib` (omitting the build-tree `.toolchain` path from `RUNPATH`; upstream `pkg/ui/package.blood` also appends `/usr/local/lib`), copies
`libwgpu_native.so` next to `.build/nyx`, and stages `.build/resources/{icons,sounds,shaders,LICENSE,THIRD_PARTY_NOTICES.md}`
(including `pkg/ui/linux/shaders.wgsl.inc` and `shaders/{hex_hud,keycap,app_icon}.wgsl`, plus
`resources/icons/onboarding/guide.wgsl` under `icons/onboarding/`). When
`libs/hex_host/vendor/transcribe/lib/libggml-vulkan.a` is present (from
`./scripts/build-transcribe.sh linux-x86_64 --vulkan --install`), `.build/wgpu-cc` also injects
`-lggml-vulkan -lvulkan` immediately after `-lggml` (before `-lggml-base` and `-lstdc++`) on link
invocations only, leaving CPU-only builds and `-c` compiles untouched. Set `NYX_NO_WGPU=1` to
omit `wgpu-native` flags for a headless-test-only build (the wrapper still handles `libggml-vulkan.a`
if installed), or set `BLOOD_CC` to supply your own compiler wrapper.

On non-Apple/CPU builds, Parakeet buffered streaming defaults `chunk_ms` to `640` ms (macOS stays at
`1600/80/80`); override with `NYX_BUF_LEFT_MS`, `NYX_BUF_CHUNK_MS`, and
`NYX_BUF_RIGHT_MS` (multiples of `80`).

### Runtime dependencies (optional, probed at runtime)

- **Audio:** `libpulse-simple.so.0` (PipeWire-Pulse or PulseAudio), `libasound.so.2` (ALSA), or `pw-record` / `parec`; `pactl` / `wpctl` for device listing, `.monitor` lookup, and volume; `pw-play` / `paplay` / `aplay` for fallback playback; `playerctl` for media play/pause; `ffmpeg` for audio-file decode to 16 kHz WAV.
- **Shortcuts:** the `GlobalShortcuts` portal through `libdbus-1.so.3`; `libX11.so.6` with `libXtst.so.6` on X11 (`XRecord`, or `XQueryKeymap` without it); or `/dev/input/event*`, which needs the `input` group, follows each keyboard's modifiers separately and notices keyboards plugged in later.
- **Clipboard and paste:** `xclip`, `xsel` or `wl-copy` for the text. For the keys, `XTest` on X11, or else `wtype`, the `RemoteDesktop` portal or `ydotool`, in that order. Nyx keeps the portal's token in `$NYX_HOME/remote-desktop-token`, `$XDG_STATE_HOME/nyx/remote-desktop-token` or `~/.local/state/nyx/remote-desktop-token` (mode `0600`). When a key press may or may not have arrived, the text stays on the clipboard so it is never pasted twice. `NYX_PASTE_SHIFT=0|1` picks between Ctrl+V and Ctrl+Shift+V.
- **Desktop / tray:** `libdbus-1.so.3` (StatusNotifierItem with the Nyx marks from `resources/icons/tray`, live mode-mapped `IconName`/`Title`, and a `com.canonical.dbusmenu` menu), `hyprctl` / `swaymsg` (Wayland active-window JSON via `std.json.Cursor`; `activate_bundle` uses `hyprctl dispatch focuswindow` on Hyprland and never falls through to `wmctrl`/`xdotool` on Wayland), `xdg-open`, `gio` / `trash-put`, `curl` (HTTPS model downloads with `--speed-limit 1024 --speed-time 60` stall detection, exit-code error hints, and `std.crypto.Sha256` verification), `zenity` / `kdialog` (file dialogs with sanitized extension filters).

### Compile-check and run the Linux host unit tests (ASan + UBSan)

`scripts/test.sh` runs this suite automatically on Linux. To run it directly from the repo root (with `libs/hex_host/vendor/transcribe/include` present, using `clang` or `gcc`):

```sh
clang -std=c11 -D_GNU_SOURCE -DHX_EVDEV_DIR='""' -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Wall -Wextra -Werror -pthread \
  -Ilibs/hex_host/linux -Ilibs/hex_host/mac -Ilibs/hex_host/vendor/transcribe/include \
  libs/hex_host/linux/*.c libs/hex_host/asr_shim.c \
  libs/hex_host/linux/tests/test_linux_host.c -lm -ldl -lxcb -o /tmp/test_linux_host
/tmp/test_linux_host
```

With `dbus-run-session` installed, `scripts/test.sh` also runs the tray, the shortcuts and the paste permission against a
mock desktop on a private bus (`NYX_TEST_SNI_DBUS=1` and `NYX_TEST_PORTAL_DBUS=1`).

Run the pure-Blood Linux host unit and export tests (also auto-scanned by `scripts/test.sh`):

```sh
blood --db .blood/store test libs/hex_host/linux_tests.blood
```

### Full Linux binary

```sh
bash scripts/install-toolchain.sh && bash scripts/bootstrap.sh && ./scripts/build-transcribe.sh linux-x86_64 --install && ./scripts/build.sh --release --fast
```

### The Linux packages

`scripts/linux-packages.sh VERSION OUT_DIR` packs a build made with `scripts/build.sh --release --version VERSION`:

| File | For |
|---|---|
| `.deb` | Ubuntu 24.04 and Debian 13, or newer |
| `.rpm` | Fedora and openSUSE |
| `.pkg.tar.zst` | Arch Linux |
| `.tar.gz` | Everything else. Its `install.sh` needs no root: it puts Nyx in `~/.local/lib/nyx` and says which libraries are missing. `install.sh --remove` takes it away again. |

- **The package and its command are called `nyx-dictation`.** Debian, Ubuntu, Fedora and Arch ship another program as
  `nyx`, a Tor monitor at version 2.1, and their next update would replace a package with the same name.
- **One definition for all three,** `packaging/linux/nfpm.yaml`. Nyx lives in `/opt/nyx`. It brings only the libraries
  that distributions don't have, and OpenSSL 3 for `llama-server`, because Arch has moved on to OpenSSL 4.
- **Build on Ubuntu 24.04.** A build needs at least the C library it was made with.
- **An installed Nyx keeps its data in `~/.nyx`,** and a build started from this folder in `~/.nyx-dev`. Removing Nyx
  leaves the data alone.
- **`scripts/update-test.sh IMAGE...`** installs, starts, updates and removes Nyx in a container of each distribution. CI
  runs it on Debian 13 and Fedora 43. Before a release, also run it on Ubuntu 24.04, openSUSE Leap 16 and Tumbleweed, and
  Arch. [How updates work](releasing.md#on-windows-and-linux) is described with the releases.

## Building and testing on Windows

The Windows host pairs pure-Blood `@target(os: "windows")` modules (`libs/hex_host/win_{util,runtime,paste,net,stubs}.blood`,
including WinHTTP model downloads and `HKCU\...\Run` autostart) with 12 C11 shims under `libs/hex_host/windows/`
plus `libs/hex_host/asr_shim.c` (13 `c_sources` total, compiled with `-std=c11 -O3 -Wall -Wextra -Werror`).
The Paste Picker is native, and the Meeting Capsule is drawn in Blood as on Linux. 9 stubs remain in `libs/hex_host/win_stubs.blood`
(4 calendar, and 5 for what only Linux needs).
`libs/hex_host` stays strictly `.Net`-free. The loopback HTTP client and the control channel live in
pure-Blood `libs/hex_net/` (on Windows, `libs/hex_net/ctl_win.blood` uses `127.0.0.1:0` loopback TCP with
a 256-bit token endpoint file instead of `AF_UNIX`, which Blood 0.0.23 does not yet support on Windows).

Prerequisites: Git for Windows (Git Bash), LLVM Clang 16+ with `lld-link` (and `llvm-rc`, or Windows SDK
`rc.exe`; put on `PATH` or set `BLOOD_CC`), Visual Studio 2022 Build Tools (`VC.Tools.x86.x64`) + Windows
10/11 SDK, and either CMake (plus optional Ninja) and the Vulkan SDK (`VULKAN_SDK`) to build `transcribe.cpp`
from source, or `NYX_TOOLCHAIN_URL` (or `NYX_TOOLCHAIN_REPO` + `NYX_TOOLCHAIN_TAG`) to
fetch the pinned, SHA-256-verified Vulkan + CPU `transcribe.cpp` bundle.

Run from Git Bash (or use the thin pin-free PowerShell wrappers `scripts/install-toolchain.ps1`,
`scripts/build.ps1`, and `scripts/ctl.ps1`):

```sh
# One-command setup and release build
bash scripts/install-toolchain.sh && bash scripts/bootstrap.sh && bash scripts/build.sh --release --fast

# Dev build or release zip (stages .build/nyx[-dev]-windows-x86_64/)
bash scripts/build.sh --dev --fast
bash scripts/build.sh --release --fast --zip .build/nyx-windows-x86_64.zip

# The installer, from a staged release (downloads a pinned Inno Setup into .toolchain/ the first time)
bash scripts/windows-setup.sh .build/unsigned/nyx-windows-x86_64 0.2.0 .build/setup/nyx-setup.exe
# Install, update and remove Nyx with it, on a PC that has no Nyx installed
bash scripts/windows-setup-test.sh .build/setup/nyx-setup.exe 0.2.0
# The same with two versions made for the test, where Nyx also updates itself
bash scripts/update-test.sh

# Optional: rebuild transcribe.cpp from source (kept by install-toolchain.sh unless --force is passed)
./scripts/build-transcribe.sh windows-x86_64 --vulkan --install

# Full workspace Blood tests + lint + all 12 silent C11 host test suites (no make needed)
bash scripts/test.sh

# Standalone hex_dsp.dll + ASan/UBSan C11 ABI torture + 128-seed sims + benchmark
bash scripts/verify-dsp.sh

# Launch isolated dev build (~/.nyx-dev, default hotkey custom:ctrl+shift)
bash scripts/run.sh
bash scripts/ctl.sh state
```

Notes on the Windows build:
- **Single Vulkan + CPU binary:** `libs/hex_host/package.blood` links `ggml-vulkan`, `vulkan-1`, and `delayimp` (matching macOS always linking `ggml-metal`), so `build.sh` requires the Vulkan + CPU bundle (installed by `install-toolchain.sh`, or built locally with `--vulkan`). Because Blood 0.0.23 does not yet allowlist `-Wl,/DELAYLOAD:` in `package.blood` `ld_flags`, `build.sh` scopes `_LINK_=/DELAYLOAD:vulkan-1.dll` (`MSYS2_ENV_CONV_EXCL=_LINK_`) strictly to `nyx.exe` (and `test.sh` passes `_LINK_="/DELAYLOAD:vulkan-1.dll delayimp.lib"` so pure-Blood test binaries also satisfy `__delayLoadHelper2`). `asr_shim.c` probes for a Vulkan 1.2+ loader before calling `transcribe_init_backends_ex`, so machines without Vulkan (or with `GGML_DISABLE_VULKAN=1`) stay on CPU without loading `vulkan-1.dll`.
- **GUI binary + console shim:** `cmd/hex/package.blood` sets `ld_flags: ["-Wl,/SUBSYSTEM:WINDOWS"]` (kept out of `libs/hex_host` so `blood test` binaries stay console subsystem). `build.sh` compiles `tools/win/cli_shim.c` (`/MT`, `KERNEL32.dll` only) to `nyx.com` beside `nyx.exe` so terminal calls resolve `.COM` first via `PATHEXT`, and stamps `resources/windows/nyx.rc` (`IDI_APP`, `VERSIONINFO`, `RT_MANIFEST`) post-link with `tools/win/stamp_res.c --verify`.
- **Staged directory:** contains `nyx.exe`, `nyx.com`, `hex_dsp.dll`, `resources/{icons,sounds,windows/*.ico,shaders/*.hlsl,LICENSE,THIRD_PARTY_NOTICES.md}`, and on `--release` copies app-local `vcruntime140.dll`, `vcruntime140_1.dll`, and `msvcp140.dll` from `VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT/` when present (matching Blood 0.0.23's `/MD` runtime).
- **Reproducible C-probe cache:** `build.sh`, `test.sh`, and `verify-dsp.sh` default `SOURCE_DATE_EPOCH=1700000000` on Windows to avoid Blood 0.0.23's `corecrt.h`/`wincrypt.h` C-probe cache poisoning.

### The installer

`packaging/windows/nyx.iss` installs Nyx for one person in `%LOCALAPPDATA%\Programs\Nyx`, so it never asks for an
administrator. It has one page with one button, and Nyx opens when it's done. A newer installer updates Nyx in place.

- **A running Nyx is asked to quit** with `nyx.com --quit`, which lets a dictation finish first. It exits with 0 once Nyx
  is gone, 3 while a meeting is being recorded, and 1 if Nyx is still there after a minute. The installer never ends Nyx
  by force, so it can't cut off a recording.
- **Without a window:** `setup.exe /VERYSILENT /SUPPRESSMSGBOXES /RELAUNCH=1` updates Nyx and opens it again. It changes
  nothing and exits with 8 during a meeting.
- **Removing Nyx** also takes away its "Launch at Login" entry, then asks whether to keep the transcripts and recordings in
  `~\.nyx`. With `/VERYSILENT` it keeps them.

## The small cleanup model

"Clean up speech" uses a small model (Cleanup v3, a 29 MB download) that every system runs the same way: on the processor,
in pure Blood (`libs/hex_tagger/`). A sentence takes about 3 ms on an Apple silicon Mac and 8 ms on a Windows laptop. The
download is a CoreML package, and Nyx reads only the weights inside it. `tools/tagger_bench` times the model and compares
its answers with saved ones.

## Remaining parity work

### Linux
- **Custom WGSL shaders & upstream `pkg/ui/linux` reload (`anomalyco/blood#7029`):** All four custom shaders are ported to WGSL (`shaders/{hex_hud,keycap,app_icon}.wgsl` and `resources/icons/onboarding/guide.wgsl`, spliced in memory by `src/hud/shaders_wgsl.blood` and staged by `scripts/build.sh`), and `src/icon_fallback.blood` draws geometric vector fallbacks for SF Symbols. On the currently pinned `win2` `pkg/` snapshot (`f3fc22cb0b`), `CAP_SHADER_RELOAD` is unset, so `nyx` builds and renders cleanly in fallback mode (without custom HUD optics, 3D keycap bevels, or `guide.wgsl` burn/halo). With `anomalyco/blood#7029` (R3 `86383555`, async `BUSY` -> `OK`/`ERROR` reload on a worker thread) scratch-patched into `pkg/ui/linux/{wgpu_linux.c,shell_linux.c,ui_linux.h}`, all four WGSL shaders compile and render on Mesa Lavapipe (87–226 ms), and `--headless-daemon` `ctl.sh reload-shaders` + `shader-status` handles valid reloads, invalid-WGSL rollback, and subsequent recovery; bump the pinned `pkg/` snapshot once `#7029` merges. (Note: `src/live/app.blood` still logs `hex_hud.metal` on queue failure and `src/cli_cmd.blood` `--help` still prints `Metal`/`menu-bar` on Linux.)
- **Remaining 16 stubs (`libs/hex_host/linux_stubs.blood`):** 5 Liquid Glass HUD, 4 calendar, and 3 meeting capsule and 4 paste picker, which Blood draws instead.
- **Not tried yet:** Bluetooth headsets, Sway and Hyprland, and AMD or NVIDIA cards.
- **Rough edges:** the live words sometimes stop early while the pasted text is complete. Settings calls KDE's Meta key Super.
- **Live-window `ctl screenshot`:** upstream `pkg/ui/linux` (`f3fc22cb0b`) only allocates a readback `target_tex` for headless surfaces (`pkg/ui/linux/wgpu_linux.c:448-468`), and `ui_gpu_save_png` (`:1899-1900`) / `ui_gpu_read_pixels` (`:1879-1880`) return false/`0` when `!g->headless` (and `UI_PRESENT_OFFSCREEN` returns `ENOSYS` on windowed surfaces at `pkg/ui/linux/shell_linux.c:1636-1642`). `--headless-render` and `--headless-daemon` `ctl screenshot` work; live Wayland/X11 window screenshots need upstream `pkg/ui/linux` readback support.
- **AT-SPI context & wake hook:** names from the window being typed in, caret prefix and fixes after a paste through AT-SPI, which [call windows](#names-in-calls) already use (it could also tell which app has the keyboard on GNOME), adding `dbus-1` include paths (`-I/usr/include/dbus-1.0` and multiarch `dbus-1.0/include`) in upstream `pkg/ui/package.blood` so `<dbus/dbus.h>` is detected, and exporting `blood_linux_wake_ui` in upstream `pkg/ui` for instant cross-thread wakeups.
- **Calendar:** doesn't work on Linux yet.
- **Optional Vulkan link (custom `BLOOD_CC`):** `scripts/build.sh` now auto-links `-lggml-vulkan -lvulkan` via `.build/wgpu-cc` whenever `libs/hex_host/vendor/transcribe/lib/libggml-vulkan.a` exists (needs `libvulkan-dev` / `vulkan-icd-loader`); callers supplying a custom `BLOOD_CC` or invoking `blood build` directly still need upstream optional `linux: Link` support in `package.blood`.
- **Linux `arm64`:** `scripts/install-toolchain.sh` and `scripts/build-transcribe.sh linux-arm64` are wired; verify `libs/hex_host/linux/` + `pkg/ui/linux` on `aarch64`.

### Windows (`libs/hex_host/windows/`)
- **Upstream `pkg/ui/win` snapshot bump:** pinned `f3fc22cb0b` renders unmapped icons as `•` placeholders and leaves `CAP_SHADER_RELOAD` off (so staged `resources/shaders/*.hlsl` and `guide.hlsl` are not yet compiled at runtime). Bumping `pkg/` brings Fluent icons, HLSL shader reload, and DirectComposition fixes.
- **Upstream Blood & `pkg/bsqlite` items:** allowlist `-Wl,/DELAYLOAD:<name>.dll` (and custom `.rc`/`.res` resources) in `windows: Link` so `_LINK_` and post-link `stamp_res.exe` can retire; raise or bypass the 16 MiB test verdict cache limit triggered by `ggml-vulkan.lib` (56 MB) and `transcribe.lib` (47 MB); support concurrent non-exclusive WAL readers on Windows (`pkg/bsqlite/storage/snapshot_guard.blood:544` currently returns `Error.Busy` while a writer holds `-shm`, so `nyx.com router` falls back to the default router dir while the live app holds `history.sqlite` open).
- **Windows UI & feature parity:** the native Paste Picker is wired into `nyx.exe`, leaving the 9 stubs above. The Blood Paste Picker (`NYX_BLOOD_PASTE_PICKER=1`) opens on Windows but gets no keyboard focus yet. Remaining work: calendar integration, and Windows-native keycap labels/copy (`Alt`/`Ctrl`/`Win` instead of `⌥`/`⌘`, and `backend=` reporting in `src/cli_cmd.blood` which currently prints `metal` whenever GPU is requested).
- **Signing:** the [installer](#the-installer) has no Authenticode signature, so Windows warns about it.
