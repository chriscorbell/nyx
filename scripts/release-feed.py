#!/usr/bin/env python3
"""Lays out the update feed that installed copies of Nyx read (Release v1, see vendor/release).

    OUT/nyx/desktop/beta.json               the current release
    OUT/nyx/files/SHA256/Nyx-VERSION-....zip  the download it points to

The app doesn't trust this folder: it only installs a download that is signed the way the installed
app is. release-feed.yml publishes it, and `python3 -m http.server --bind 127.0.0.1` is enough to try
an update locally.

Usage: release-feed.py --version 0.2.0 --zip Nyx-0.2.0-macos-arm64.zip --out DIR
                       [--base-path /nyx] [--published-at 2026-01-31T12:00:00Z]
"""

import argparse
import datetime
import hashlib
import json
import pathlib
import re
import shutil

VERSION = re.compile(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?")
# vendor/release refuses a larger archive.
MAX_ZIP_BYTES = 200 * 1024 * 1024


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--version", required=True)
    parser.add_argument("--zip", required=True, type=pathlib.Path)
    parser.add_argument("--out", required=True, type=pathlib.Path)
    parser.add_argument("--base-path", default="/nyx", help="path of the site the feed is served from")
    parser.add_argument("--published-at", help="UTC time, now by default")
    args = parser.parse_args()

    if not VERSION.fullmatch(args.version):
        parser.error(f"{args.version!r} is not a version like 0.2.0 or 0.2.0-beta.1")
    if args.zip.name != f"Nyx-{args.version}-macos-arm64.zip":
        parser.error(f"{args.zip.name} is not the archive for {args.version}")
    size = args.zip.stat().st_size
    if size > MAX_ZIP_BYTES:
        parser.error(f"{args.zip.name} is over {MAX_ZIP_BYTES} bytes, so the app would refuse it")
    now = datetime.datetime.now(datetime.timezone.utc)
    published = datetime.datetime.fromisoformat(args.published_at.replace("Z", "+00:00")) if args.published_at else now

    digest = hashlib.sha256(args.zip.read_bytes()).hexdigest()
    files = args.out / "nyx" / "files" / digest
    files.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.zip, files / args.zip.name)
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
            "targets": {
                "macos-arm64": {
                    "url": f"{args.base_path.rstrip('/')}/nyx/files/{digest}/{args.zip.name}",
                    "size": size,
                    "sha256": digest,
                }
            },
            "distributions": [],
        },
    }
    channel = args.out / "nyx" / "desktop" / "beta.json"
    channel.parent.mkdir(parents=True, exist_ok=True)
    channel.write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"release-feed.py: {args.version} in {args.out}")


if __name__ == "__main__":
    main()
