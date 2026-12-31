#!/usr/bin/env python3
"""Draw every Orphic icon: a voice in three leaning bars that ends in a dot, white on black.

    python3 tools/icon/render.py    # needs rsvg-convert (librsvg)
    blood run win_icons.main        # then rebuild the Windows .ico files

Writes `resources/AppIcon.icon` and `resources/Orphic.icns` (macOS), the app icon for Windows and Linux
(the same black tile, filling the image), two menu bar templates and two Linux tray icons in
`resources/icons/`, the README's `docs/preview/icon.png`, and `tools/icon/small.png`, a bolder drawing that
`win_icons` uses up to 32 px. The app draws the mark itself in `src/onboarding/mark.blood` (setup) and
`libs/hex_host/windows/status_win.c` (tray), so change those when the mark changes.
"""
import json
import math
import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
RES = ROOT / "resources"

# The mark, measured in widths of its bars, which all lean by the same angle. Every bar is its middle's
# distance from the middle of the mark and its length. The last one is the dot. The mark sits a touch
# right of its own middle, because its weight is on the left.
LEAN = 15
MARK = ((-2.298, 2), (-0.61, 5), (1.078, 3), (2.635, 1))
# How wide the whole mark is.
SPAN = 6.063
# What is drawn at 32 px and less is wider by this and has a bigger dot.
SMALL, SMALL_DOT = 1.12, 1.12

# The width of the macOS face on a 1024 px canvas, and of the mark on a 1024 px face.
FACE = 824
MARK_WIDTH = 693

BLACK, WHITE, EDGE = "#0a0a0a", "#fafafa", "#2e2e2e"

# The menu bar's 18 pt grid. The mark stands alone until Orphic listens, then it is cut out of a solid
# tile: the mark's width in both, and the tile's side and corner.
BAR_IDLE, BAR_LIT = 16, 12
BAR_TILE, BAR_CORNER = 16.6, 4.4

# What a tray that doesn't recolor icons shows. Most of those are dark.
TRAY_INK = "#dfdfdf"


def mark(x, y, width, dot=1):
    """The mark's outline, `width` wide with its middle at (`x`, `y`)."""
    unit = width / SPAN
    lean_x, lean_y = math.sin(math.radians(LEAN)), math.cos(math.radians(LEAN))
    out = []
    for middle, length in MARK:
        r = unit / 2 * (dot if length == 1 else 1)
        reach = (length - 1) * unit / 2
        at = x + middle * unit
        foot = at - reach * lean_x, y + reach * lean_y
        tip = at + reach * lean_x, y - reach * lean_y
        side = r * lean_y, r * lean_x
        arc = f"A{r:.4g} {r:.4g} 0 0 1"
        out.append(
            f"M{foot[0] - side[0]:.3f} {foot[1] - side[1]:.3f}L{tip[0] - side[0]:.3f} {tip[1] - side[1]:.3f}"
            f"{arc} {tip[0] + side[0]:.3f} {tip[1] + side[1]:.3f}L{foot[0] + side[0]:.3f} {foot[1] + side[1]:.3f}"
            f"{arc} {foot[0] - side[0]:.3f} {foot[1] - side[1]:.3f}Z"
        )
    return "".join(out)


def bar_mark(lit):
    """The one-color mark on the menu bar grid."""
    if not lit:
        return mark(9, 9, BAR_IDLE)
    r, side = BAR_CORNER, BAR_TILE - 2 * BAR_CORNER
    edge = 9 - BAR_TILE / 2
    arc = f"a{r:g} {r:g} 0 0 1 "
    tile = (
        f"M{edge + r:g} {edge:g}h{side:g}{arc}{r:g} {r:g}v{side:g}{arc}{-r:g} {r:g}"
        f"h{-side:g}{arc}{-r:g} {-r:g}v{-side:g}{arc}{r:g} {-r:g}Z"
    )
    return tile + mark(9, 9, BAR_LIT)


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


def stops(*items):
    return "".join(f'<stop offset="{at:g}" stop-color="#fff" stop-opacity="{glow:g}"/>' for at, glow in items)


def mark_layer(small=False):
    """The white mark on a 1024 px face."""
    if small:
        return f'<path d="{mark(512, 512, MARK_WIDTH * SMALL, SMALL_DOT)}" fill="{WHITE}"/>'
    return f'<path d="{mark(512, 512, MARK_WIDTH)}" fill="{WHITE}"/>'


def tile_icon(size, small=False):
    """The black tile as big as the image allows, with an edge that shows on a dark taskbar."""
    face = tile(1024)
    edge = "" if small else f'<path d="{face}" fill="none" stroke="{EDGE}" stroke-width="16"/>'
    return svg(size, f'''
<defs><clipPath id="cut"><path d="{face}"/></clipPath></defs>
<g clip-path="url(#cut)"><path d="{face}" fill="{BLACK}"/>{edge}{mark_layer(small)}</g>''', 1024)


def app_icon(size, small=False):
    """A finished icon with the transparent margin and soft shadow macOS expects of a loose image."""
    inset, k = (1024 - FACE) / 2, FACE / 1024
    face = tile(1024)
    return svg(size, f'''
<defs>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1">{stops((0, 0.3), (0.3, 0.12), (0.7, 0.08), (1, 0.18))}</linearGradient>
<clipPath id="cut"><path d="{face}"/></clipPath>
<filter id="soft" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="17"/></filter>
</defs>
<g transform="translate({inset:g} {inset:g}) scale({k:g})">
<path d="{face}" transform="translate(0 15)" fill-opacity=".3" filter="url(#soft)"/>
<g clip-path="url(#cut)">
<path d="{face}" fill="{BLACK}"/>
{mark_layer(small)}
<path d="{face}" fill="none" stroke="url(#rim)" stroke-width="9"/>
</g>
</g>''', 1024)


def tray_icon(lit):
    """A symbolic icon. KDE fills it from the style and GNOME from its name; other trays show the ink."""
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 18 18">'
        f'<style type="text/css" id="current-color-scheme">.ColorScheme-Text{{color:{TRAY_INK}}}</style>'
        f'<path class="ColorScheme-Text" fill="currentColor" fill-rule="evenodd" d="{bar_mark(lit)}"/></svg>\n'
    )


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


def icns(source, small):
    """What `iconutil` writes: ARGB for the two smallest sizes and PNG for the rest, `small` up to 32 px."""
    chunks = [(b"ic04", argb(small, 16)), (b"ic05", argb(small, 32)), (b"ic11", png(small, 32))]
    for kind, size in (
        (b"ic12", 64), (b"ic07", 128), (b"ic13", 256),
        (b"ic08", 256), (b"ic14", 512), (b"ic09", 512), (b"ic10", 1024),
    ):
        chunks.append((kind, png(source, size)))
    body = b"".join(kind + struct.pack(">I", len(data) + 8) + data for kind, data in chunks)
    return b"icns" + struct.pack(">I", len(body) + 8) + body


def icon_document():
    black = ",".join([f"{int(BLACK[i : i + 2], 16) / 255:.5f}" for i in (1, 3, 5)] + ["1.00000"])
    # The mark is flat, so the system adds only its own rim to the face.
    return {
        "fill": {"solid": f"srgb:{black}"},
        "groups": [
            {
                "layers": [{"glass": False, "image-name": "Mark.png", "name": "Mark"}],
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
    write(RES / "AppIcon.icon/Assets/Mark.png", png(svg(1024, mark_layer()), 1024))
    write(RES / "AppIcon.icon/icon.json", json.dumps(icon_document(), indent=2) + "\n")
    write(RES / "Orphic.icns", icns(app_icon(1024), app_icon(1024, small=True)))
    # The native hosts, the Windows installer and the Linux package know this icon by that name.
    write(RES / "icons/ruby.png", png(tile_icon(512), 512))
    for state, name, lit in (("idle", "orphic", False), ("recording", "orphic-active", True)):
        template = svg(36, f'<path fill-rule="evenodd" d="{bar_mark(lit)}"/>', 18)
        write(RES / f"icons/menubar-{state}@2x.png", png(template, 36))
        write(RES / f"icons/tray/{name}-symbolic.svg", tray_icon(lit))
    write(ROOT / "tools/icon/small.png", png(tile_icon(512, small=True), 512))
    write(ROOT / "docs/preview/icon.png", png(app_icon(256), 256))
    return 0


if __name__ == "__main__":
    sys.exit(main())
