#!/usr/bin/env python3
"""Draw every Nyx icon from one shape: a crystal ball on a low stand.

    python3 tools/icon/render.py    # needs rsvg-convert (librsvg)
    blood run win_icons.main        # then rebuild the Windows .ico files

Writes `resources/AppIcon.icon` (macOS), `resources/Nyx.icns`, the app icon, two menu bar
templates and two Linux tray icons in `resources/icons/`, and the README's
`docs/preview/icon.png`. The app draws the same shape itself in `src/onboarding/orb.blood` (setup)
and `libs/hex_host/windows/status_win.c` (tray), so change those when the shape changes.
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

# The ball on a 256 grid: center and radius.
BALL = (128, 110, 99)
# Its stand: center x, top, bottom, half-width at each, how far the sides bow in, how rounded the
# corners are, and the radius around the ball's center that is cut from its top.
STAND = (128, 192, 240, 52, 76, 10, 4, 88)
# The same on the 18 pt menu bar grid, where the ball is an outline until Nyx listens.
BAR_BALL = (9, 7.4, 6.8)
BAR_STAND = (9, 13.2, 17.3, 4.3, 6.0, 0.9, 0.1, 7.55)
BAR_LINE = 1.05

# A 1024 px canvas holds the mark at this offset and scale, and an 824 px macOS face.
MARK_AT, MARK_SCALE = 145.92, 2.86
FACE = 824

# Dusk: the face from top to bottom, the ball from its middle to its edge, the light in it, and the
# stand from top left to bottom right.
FACE_TOP, FACE_BOTTOM = "#2b2933", "#0a090d"
GLASS = ((0, "#0e0a1c"), (0.55, "#1a1433"), (0.82, "#382c66"), (1, "#a08fdc"))
GLASS_BACK = "#171718"
LIGHT = "#8f63ee"
STAND_TOP, STAND_BOTTOM = "#3c3e42", "#18191b"

# What a tray that doesn't recolor icons shows. Most of those are dark.
TRAY_INK = "#dfdfdf"


def disc(x, y, radius):
    return f"M{x - radius:g} {y:g}a{radius:g} {radius:g} 0 1 1 {2 * radius:g} 0a{radius:g} {radius:g} 0 1 1 {-2 * radius:g} 0Z"


def glare(x, y, radius):
    """The highlight near the top left of a ball, a tilted ellipse."""
    k = radius / 94
    return x - 36 * k, y - 42 * k, 27 * k, 15 * k, -42


def oval(x, y, a, b, degrees):
    turn = math.radians(degrees)
    dx, dy = a * math.cos(turn), a * math.sin(turn)
    arc = f"A{a:.4g} {b:.4g} {degrees:g} 1 1"
    return f"M{x - dx:.4f} {y - dy:.4f}{arc} {x + dx:.4f} {y + dy:.4f}{arc} {x - dx:.4f} {y - dy:.4f}Z"


def crescent(x, y, radius):
    """The light gathered on the far side of a ball from its glare."""
    k = radius / 94
    outer, inner, apart, turn = radius + 5 * k, radius - 11 * k, 42 * k, math.radians(-36)
    ux, uy = math.sin(turn), -math.cos(turn)
    along = (outer**2 - inner**2 + apart**2) / (2 * apart)
    half = math.sqrt(outer**2 - along**2)
    (ax, ay), (bx, by) = (
        (x + along * ux + side * half * uy, y + along * uy - side * half * ux) for side in (1, -1)
    )
    return (
        f"M{ax:.3f} {ay:.3f}A{outer:.3f} {outer:.3f} 0 1 0 {bx:.3f} {by:.3f}"
        f"A{inner:.3f} {inner:.3f} 0 {int(along > apart)} 1 {ax:.3f} {ay:.3f}Z"
    )


def stand(ball_y, x, top, bottom, upper, lower, bow, corner, cut):
    """A low stand with bowed sides and rounded corners, its top cut to a ball `cut` in radius."""
    # Each side is a quadratic curve from the top corner to the foot.
    curve = ((upper, top), ((upper + lower) / 2 - 2 * bow, (top + bottom) / 2), (lower, bottom))

    def side(t, u):
        """The curve's control point between `t` and `u`. With `t` == `u` it is the point there."""
        weights = (1 - t) * (1 - u), t + u - 2 * t * u, t * u
        return tuple(sum(w * point[axis] for w, point in zip(weights, curve)) for axis in (0, 1))

    def trim(end, along):
        """How far a corner's rounding reaches along its two edges, one level and one toward the curve's middle."""
        dx, dy = curve[1][0] - end[0], curve[1][1] - end[1]
        return corner / math.tan(math.acos(dx * along / math.hypot(dx, dy)) / 2), 2 * math.hypot(dx, dy)

    def spot(sign, px, py):
        return f"{x + sign * px:.3f} {py:.3f}"

    foot, speed = trim(curve[2], -1)
    end = 1 - foot / speed
    rim = math.sqrt(cut**2 - (top - ball_y) ** 2)
    if rim < upper:
        shoulder, speed = trim(curve[0], -1)
        start = shoulder / speed
        turn = f"A{corner:g} {corner:g} 0 0 "
        left = f"M{spot(-1, rim, top)}H{x - upper + shoulder:.3f}{turn}0 {spot(-1, *side(start, start))}"
        right = f"{turn}0 {spot(1, upper - shoulder, top)}H{x + rim:.3f}A{cut:g} {cut:g} 0 0 1 {spot(-1, rim, top)}Z"
    else:
        # The ball reaches past the top corners, so each side starts where it meets the ball.
        low, start = 0, 1
        for _ in range(40):
            middle = (low + start) / 2
            px, py = side(middle, middle)
            low, start = (low, middle) if math.hypot(px, py - ball_y) > cut else (middle, start)
        left = f"M{spot(-1, *side(start, start))}"
        right = f"A{cut:g} {cut:g} 0 0 1 {spot(-1, *side(start, start))}Z"
    turn = f"A{corner:g} {corner:g} 0 0 0 "
    return (
        f"{left}Q{spot(-1, *side(start, end))} {spot(-1, *side(end, end))}{turn}{spot(-1, lower - foot, bottom)}"
        f"H{x + lower - foot:.3f}{turn}{spot(1, *side(end, end))}Q{spot(1, *side(start, end))} {spot(1, *side(start, start))}{right}"
    )


def bar_mark(lit):
    """The one-color mark on the menu bar grid: a ring around the glare, or a full ball with the glare cut out."""
    x, y, radius = BAR_BALL
    ring = "" if lit else disc(x, y, radius - BAR_LINE)
    return disc(x, y, radius) + ring + oval(*glare(*BAR_BALL)) + stand(y, *BAR_STAND)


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
    return "".join(f'<stop offset="{at:g}" stop-color="{color}"/>' for at, color in items)


def rim(name, *alphas):
    """A white light along an edge, brightest at the top left."""
    last = len(alphas) - 1
    lights = "".join(f'<stop offset="{i / last:g}" stop-color="#fff" stop-opacity="{a:g}"/>' for i, a in enumerate(alphas))
    return f'<linearGradient id="{name}" x1="0" y1="0" x2="1" y2="1">{lights}</linearGradient>'


def blur(name, amount):
    return f'<filter id="{name}" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="{amount:g}"/></filter>'


def ball_layer():
    """The glass ball on the 1024 px canvas, with the shadow it casts."""
    x, y, radius = BALL
    path = disc(*BALL)
    return f"""
<defs>
<radialGradient id="glass" cx=".46" cy=".4" r=".62">{stops(*GLASS)}</radialGradient>
{rim("ball-rim", 1, 0.3, 0.75)}{blur("ball-shade", 7)}{blur("glow", 19.5)}{blur("shine", 5)}
<clipPath id="ball"><path d="{path}"/></clipPath>
</defs>
<g transform="translate({MARK_AT:g} {MARK_AT:g}) scale({MARK_SCALE:g})">
<path d="{path}" transform="translate(0 7)" opacity=".6" filter="url(#ball-shade)"/>
<g clip-path="url(#ball)">
<path d="{path}" fill="{GLASS_BACK}"/>
<path d="{path}" fill="url(#glass)" opacity=".9"/>
<path d="{path}" fill="none" stroke="url(#ball-rim)" stroke-width="4.6"/>
<path d="{crescent(*BALL)}" fill="{LIGHT}" opacity=".65" filter="url(#glow)"/>
<path d="{oval(*glare(*BALL))}" fill="#fff" opacity=".9" filter="url(#shine)"/>
</g>
</g>"""


def stand_layer():
    path = stand(BALL[1], *STAND)
    return f"""
<defs>
<linearGradient id="metal" x1=".12" y1="0" x2=".88" y2="1">{stops((0, STAND_TOP), (1, STAND_BOTTOM))}</linearGradient>
{rim("stand-rim", 0.6, 0.1, 0.34)}{blur("stand-shade", 7)}
<clipPath id="stand"><path d="{path}"/></clipPath>
</defs>
<g transform="translate({MARK_AT:g} {MARK_AT:g}) scale({MARK_SCALE:g})">
<path d="{path}" transform="translate(0 7)" opacity=".6" filter="url(#stand-shade)"/>
<g clip-path="url(#stand)"><path d="{path}" fill="url(#metal)"/><path d="{path}" fill="none" stroke="url(#stand-rim)" stroke-width="4.6"/></g>
</g>"""


def app_icon(size):
    """A finished icon with the transparent margin and soft shadow macOS expects of a loose image."""
    inset, k = (1024 - FACE) / 2, FACE / 1024
    face = tile(1024)
    return svg(size, f"""
<defs>
<linearGradient id="face" x1=".3" y1="0" x2=".7" y2="1">{stops((0, FACE_TOP), (1, FACE_BOTTOM))}</linearGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#fff" stop-opacity=".5"/><stop offset=".3" stop-color="#fff" stop-opacity=".1"/><stop offset=".7" stop-color="#fff" stop-opacity=".07"/><stop offset="1" stop-color="#fff" stop-opacity=".26"/></linearGradient>
<clipPath id="cut"><path d="{face}"/></clipPath>
{blur("soft", 17)}
</defs>
<g transform="translate({inset:g} {inset:g}) scale({k:g})">
<path d="{face}" transform="translate(0 15)" fill-opacity=".3" filter="url(#soft)"/>
<g clip-path="url(#cut)">
<path d="{face}" fill="url(#face)"/>
{ball_layer()}{stand_layer()}
<path d="{face}" fill="none" stroke="url(#rim)" stroke-width="9"/>
</g>
</g>""", 1024)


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
    def stop(color):
        return "srgb:" + ",".join([f"{int(color[i : i + 2], 16) / 255:.5f}" for i in (1, 3, 5)] + ["1.00000"])

    # The light and the shadows are drawn into the layers, front to back, so the system adds only its own rim to the face.
    return {
        "fill": {
            "linear-gradient": [stop(FACE_TOP), stop(FACE_BOTTOM)],
            "orientation": {"start": {"x": 0.3, "y": 0}, "stop": {"x": 0.7, "y": 1}},
        },
        "groups": [
            {
                "layers": [
                    {"glass": False, "image-name": "Stand.png", "name": "Stand"},
                    {"glass": False, "image-name": "Ball.png", "name": "Ball"},
                ],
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
    write(RES / "AppIcon.icon/Assets/Ball.png", png(svg(1024, ball_layer()), 1024))
    write(RES / "AppIcon.icon/Assets/Stand.png", png(svg(1024, stand_layer()), 1024))
    write(RES / "AppIcon.icon/icon.json", json.dumps(icon_document(), indent=2) + "\n")
    write(RES / "Nyx.icns", icns(app_icon(1024)))
    # The native hosts and the Linux package know the loose icon by this name.
    write(RES / "icons/ruby.png", png(app_icon(512), 512))
    for state, name, lit in (("idle", "nyx", False), ("recording", "nyx-active", True)):
        template = svg(36, f'<path fill-rule="evenodd" d="{bar_mark(lit)}"/>', 18)
        write(RES / f"icons/menubar-{state}@2x.png", png(template, 36))
        write(RES / f"icons/tray/{name}-symbolic.svg", tray_icon(lit))
    write(ROOT / "docs/preview/icon.png", png(app_icon(256), 256))
    return 0


if __name__ == "__main__":
    sys.exit(main())
