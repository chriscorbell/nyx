#!/usr/bin/env python3
"""Lays out the update feed that installed copies of Nyx read (Release v1, see vendor/release).

    OUT/nyx/desktop/beta.json               the current release
    OUT/nyx/files/SHA256/Nyx-VERSION-...    the downloads it points to

The app doesn't trust this folder. On macOS it only installs a download that is signed the way the installed
app is. On Windows and Linux it goes by the signature `tools/update_key` left next to the file, in FILE.sig,
which the feed passes on. release-feed.yml publishes the folder, and `python3 -m http.server --bind 127.0.0.1`
is enough to try an update locally.

Usage: release-feed.py --version 0.2.0 --out DIR [--base-path /nyx] [--published-at 2026-01-31T12:00:00Z] FILE...
"""

import argparse
import datetime
import hashlib
import json
import pathlib
import re
import shutil

VERSION = re.compile(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?")
# Each download by how its name ends, and what the app calls it (src/update_package.blood).
TARGETS = {
    "macos-arm64.zip": "macos-arm64",
    "windows-x64-setup.exe": "windows-x64",
    "linux-x64.deb": "linux-x64-deb",
    "linux-x64.rpm": "linux-x64-rpm",
    "linux-x64.pkg.tar.zst": "linux-x64-arch",
    "linux-x64.tar.gz": "linux-x64-tar",
}
# The app refuses a larger download.
MAX_BYTES = 200 * 1024 * 1024


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version", required=True)
    parser.add_argument("--out", required=True, type=pathlib.Path)
    parser.add_argument("--base-path", default="/nyx", help="path of the site the feed is served from")
    parser.add_argument("--published-at", help="UTC time, now by default")
    parser.add_argument("files", nargs="+", type=pathlib.Path, metavar="FILE")
    args = parser.parse_args()

    if not VERSION.fullmatch(args.version):
        parser.error(f"{args.version!r} is not a version like 0.2.0 or 0.2.0-beta.1")
    start = f"Nyx-{args.version}-"
    targets = {}
    for file in args.files:
        target = TARGETS.get(file.name.removeprefix(start)) if file.name.startswith(start) else None
        if target is None:
            parser.error(f"{file.name} is not a download of {args.version}")
        content = file.read_bytes()
        if len(content) > MAX_BYTES:
            parser.error(f"{file.name} is over {MAX_BYTES} bytes, so the app would refuse it")
        digest = hashlib.sha256(content).hexdigest()
        entry = {
            "url": f"{args.base_path.rstrip('/')}/nyx/files/{digest}/{file.name}",
            "size": len(content),
            "sha256": digest,
        }
        if target != "macos-arm64":
            signature = file.with_name(file.name + ".sig")
            if not signature.is_file() or not re.fullmatch(r"[0-9a-f]{128}", signature.read_text().strip()):
                parser.error(f"{file.name} has no signature next to it, so the app would refuse it")
            entry["signature"] = signature.read_text().strip()
        targets[target] = entry
        folder = args.out / "nyx" / "files" / digest
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(file, folder / file.name)

    now = datetime.datetime.now(datetime.timezone.utc)
    published = datetime.datetime.fromisoformat(args.published_at.replace("Z", "+00:00")) if args.published_at else now
    manifest = {
        "schema": 1,
        "app": "nyx",
        "artifact": "desktop",
        "channel": "beta",
        "sequence": int(published.timestamp()),
        "published_at": published.astimezone(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "release": {
            "version": args.version,
            "rollout_percent": 100,
            "targets": targets,
            "distributions": [],
        },
    }
    channel = args.out / "nyx" / "desktop" / "beta.json"
    channel.parent.mkdir(parents=True, exist_ok=True)
    channel.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"release-feed.py: {args.version} for {', '.join(sorted(targets))} in {args.out}")


if __name__ == "__main__":
    main()
