#!/usr/bin/env python3
"""Draw every Nyx icon from one shape: a doorway that reads as a lowercase n.

    python3 tools/icon/render.py    # needs rsvg-convert (librsvg)
    blood run win_icons.main        # then rebuild the Windows .ico files

Writes `resources/AppIcon.icon` (macOS), `resources/Nyx.icns`, the five picker icons and two menu
bar templates in `resources/icons/`, and the README's `docs/preview/icon.png`. The app draws the
same shape itself in `src/onboarding/door.blood` (setup) and
`libs/hex_host/windows/status_win.c` (tray), so change those when the shape changes.
"""
import json
import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
RES = ROOT / "resources"

# The doorway on a 256 grid: center x, top, bottom, outer and inner half-widths. The dot stands in
# it while Nyx listens.
DOOR = (128, 20, 236, 92, 46)
DOT = (128, 112, 25)
# The same doorway on the 18 pt menu bar grid, where every straight edge lands on a whole pixel.
BAR_DOOR = (9, 1.5, 16.5, 7.5, 4)
BAR_DOT = (9, 9, 2.5)

# A 1024 px canvas holds the mark at this offset and scale, and an 824 px macOS face.
MARK_AT, MARK_SCALE = 153.6, 2.8
FACE = 824

# Files keep the names the settings store and the native hosts know; `src/app_icon.blood` has the
# names people see. Each finish is the face's top and bottom gray, the mark's top and bottom gray,
# the rim's strength, and whether the dot is lit.
FINISHES = {
    "ruby": (0x1C, 0x05, 0xFF, 0xFF, 1.0, False),
    "garnet": (0x5A, 0x2C, 0xFF, 0xFF, 1.0, False),
    "capillary": (0x1C, 0x05, 0xFF, 0xFF, 1.0, True),
    "eclipse": (0x12, 0x00, 0x5A, 0x2A, 0.7, False),
    "classic": (0xFA, 0xD2, 0x0A, 0x0A, 1.0, False),
}


def gray(value):
    return f"#{value:02x}{value:02x}{value:02x}"


def door(x, top, bottom, outer, inner):
    spring = top + outer
    return (
        f"M{x - outer:g} {bottom:g}V{spring:g}A{outer:g} {outer:g} 0 0 1 {x + outer:g} {spring:g}V{bottom:g}"
        f"H{x + inner:g}V{spring:g}A{inner:g} {inner:g} 0 0 0 {x - inner:g} {spring:g}V{bottom:g}Z"
    )


def disc(x, y, radius):
    return f"M{x - radius:g} {y:g}a{radius:g} {radius:g} 0 1 0 {2 * radius:g} 0a{radius:g} {radius:g} 0 1 0 {-2 * radius:g} 0Z"


def tile(side):
    """macOS's continuous-corner icon outline, matched to what Icon Composer draws (within 2 px at 1024)."""
    r = side * 266 / 1024
    steps = [
        (1.528665, 0), (1.08849296, 0), (0.86840694, 0), (0.63149379, 0.07491139), (0.37282383, 0.16905956),
        (0.16905956, 0.37282383), (0.07491139, 0.63149379), (0, 0.86840694), (0, 1.08849296), (0, 1.528665),
    ]
    turn = [
        lambda a, b: (a, b), lambda a, b: (b, side - a),
        lambda a, b: (side - a, side - b), lambda a, b: (side - b, a),
    ]
    out = []
    for i, place in enumerate(turn):
        points = [place(a * r, b * r) for a, b in steps]
        out.append(("M" if i == 0 else "L") + "{:.3f} {:.3f}".format(*points[0]))
        for j in (1, 4, 7):
            out.append("C" + " ".join("{:.3f} {:.3f}".format(*p) for p in points[j : j + 3]))
    return "".join(out) + "Z"


def svg(size, body, view=None):
    view = view or size
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {view} {view}">{body}</svg>\n'


def app_icon(finish, size):
    """A finished icon with the transparent margin and soft shadow macOS expects of a loose image."""
    top, bottom, ink_top, ink_bottom, rim, lit = FINISHES[finish]
    inset = (1024 - FACE) / 2
    face = tile(FACE)
    mark = door(*DOOR) + (disc(*DOT) if lit else "")
    k = FACE / 1024
    return svg(size, f"""
<defs>
<linearGradient id="face" x1="0" y1="0" x2="0" y2="1"><stop stop-color="{gray(top)}"/><stop offset="1" stop-color="{gray(bottom)}"/></linearGradient>
<linearGradient id="ink" gradientUnits="userSpaceOnUse" x1="0" y1="{DOOR[1]}" x2="0" y2="{DOOR[2]}"><stop stop-color="{gray(ink_top)}"/><stop offset="1" stop-color="{gray(ink_bottom)}"/></linearGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#ffffff" stop-opacity="{0.5 * rim:g}"/><stop offset=".3" stop-color="#ffffff" stop-opacity="{0.1 * rim:g}"/><stop offset=".7" stop-color="#ffffff" stop-opacity="{0.07 * rim:g}"/><stop offset="1" stop-color="#ffffff" stop-opacity="{0.26 * rim:g}"/></linearGradient>
<clipPath id="cut"><path d="{face}"/></clipPath>
<filter id="soft" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="14"/></filter>
</defs>
<g transform="translate({inset:g} {inset:g})">
<path d="{face}" transform="translate(0 12)" fill="#000000" fill-opacity=".3" filter="url(#soft)"/>
<path d="{face}" fill="url(#face)"/>
<g clip-path="url(#cut)"><path d="{face}" fill="none" stroke="url(#rim)" stroke-width="7"/></g>
<path transform="scale({k:g}) translate({MARK_AT:g} {MARK_AT:g}) scale({MARK_SCALE:g})" d="{mark}" fill="url(#ink)"/>
</g>""", 1024)


def png(source, size):
    return subprocess.run(
        ["rsvg-convert", "-w", str(size), "-h", str(size)], input=source.encode(), stdout=subprocess.PIPE, check=True
    ).stdout


def pixels(data):
    """The RGBA bytes of an 8-bit RGBA PNG."""
    at, packed, side = 8, b"", 0
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at : at + 8])
        body = data[at + 8 : at + 8 + length]
        at += 12 + length
        if kind == b"IHDR":
            side, _, depth, color = struct.unpack(">IIBB", body[:10])
            assert (depth, color) == (8, 6), "expected an 8-bit RGBA PNG"
        elif kind == b"IDAT":
            packed += body
    raw, stride, out = zlib.decompress(packed), side * 4, bytearray()
    prior = bytearray(stride)
    for y in range(side):
        kind = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        for i in range(stride):
            left = row[i - 4] if i >= 4 else 0
            up, corner = prior[i], prior[i - 4] if i >= 4 else 0
            if kind == 1:
                row[i] = (row[i] + left) & 255
            elif kind == 2:
                row[i] = (row[i] + up) & 255
            elif kind == 3:
                row[i] = (row[i] + (left + up) // 2) & 255
            elif kind == 4:
                guess = left + up - corner
                near = min((abs(guess - left), 0, left), (abs(guess - up), 1, up), (abs(guess - corner), 2, corner))
                row[i] = (row[i] + near[2]) & 255
        out += row
        prior = row
    return bytes(out)


def packed_plane(plane):
    """The icns run-length code: 3 to 130 equal bytes, or up to 128 literal ones."""
    out, literal, i = bytearray(), bytearray(), 0

    def flush():
        if literal:
            out.append(len(literal) - 1)
            out.extend(literal)
            literal.clear()

    while i < len(plane):
        run = 1
        while i + run < len(plane) and run < 130 and plane[i + run] == plane[i]:
            run += 1
        if run >= 3:
            flush()
            out += bytes((run + 125, plane[i]))
            i += run
            continue
        literal.append(plane[i])
        i += 1
        if len(literal) == 128:
            flush()
    flush()
    return bytes(out)


def argb(source, size):
    rgba = pixels(png(source, size))
    return b"ARGB" + b"".join(packed_plane(rgba[channel::4]) for channel in (3, 0, 1, 2))


def icns(source):
    """What `iconutil` writes: ARGB for the two smallest sizes and PNG for the rest."""
    chunks = [(b"ic04", argb(source, 16)), (b"ic05", argb(source, 32))]
    for kind, size in (
        (b"ic11", 32), (b"ic12", 64), (b"ic07", 128), (b"ic13", 256),
        (b"ic08", 256), (b"ic14", 512), (b"ic09", 512), (b"ic10", 1024),
    ):
        chunks.append((kind, png(source, size)))
    body = b"".join(kind + struct.pack(">I", len(data) + 8) + data for kind, data in chunks)
    return b"icns" + struct.pack(">I", len(body) + 8) + body


def icon_document():
    top, bottom = FINISHES["ruby"][:2]

    def stop(value):
        return "srgb:" + ",".join([f"{value / 255:.5f}"] * 3 + ["1.00000"])

    return {
        "fill": {
            "linear-gradient": [stop(top), stop(bottom)],
            "orientation": {"start": {"x": 0.5, "y": 0}, "stop": {"x": 0.5, "y": 1}},
        },
        "groups": [
            {
                "layers": [{"glass": False, "image-name": "Mark.svg", "name": "Nyx"}],
                "shadow": {"kind": "neutral", "opacity": 0},
                "translucency": {"enabled": False, "value": 0.5},
            }
        ],
        "supported-platforms": {"circles": ["watchOS"], "squares": "shared"},
    }


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode())
    print(f"{path.relative_to(ROOT)}  {path.stat().st_size} bytes")


def main():
    mark = f'<path fill="#ffffff" transform="translate({MARK_AT:g} {MARK_AT:g}) scale({MARK_SCALE:g})" d="{door(*DOOR)}"/>'
    write(RES / "AppIcon.icon/Assets/Mark.svg", svg(1024, mark))
    write(RES / "AppIcon.icon/icon.json", json.dumps(icon_document(), indent=2) + "\n")
    write(RES / "Nyx.icns", icns(app_icon("ruby", 1024)))
    for name in FINISHES:
        write(RES / f"icons/{name}.png", png(app_icon(name, 512), 512))
    for state, dot in (("idle", ""), ("recording", disc(*BAR_DOT))):
        write(RES / f"icons/menubar-{state}@2x.png", png(svg(36, f'<path d="{door(*BAR_DOOR)}{dot}"/>', 18), 36))
    write(ROOT / "docs/preview/icon.png", png(app_icon("ruby", 256), 256))
    return 0


if __name__ == "__main__":
    sys.exit(main())
