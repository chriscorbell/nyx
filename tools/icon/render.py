#!/usr/bin/env python3
"""Draw every Orphic icon: a crystal ball on a low stand, with a voice in it on the app icon.

    python3 tools/icon/render.py    # needs rsvg-convert (librsvg)
    blood run win_icons.main        # then rebuild the Windows .ico files

Writes `resources/AppIcon.icon` and `resources/Orphic.icns` (macOS, on a dark face), the app icon for
Windows and Linux (the ball alone, filling the image), two menu bar templates and two Linux tray icons
in `resources/icons/`, the README's `docs/preview/icon.png`, and `tools/icon/small.png`, a bolder
drawing that `win_icons` uses up to 32 px. The app draws the one-color mark itself in `src/onboarding/orb.blood` (setup) and `libs/hex_host/windows/status_win.c` (tray), so
change those when that mark changes.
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

# The one-color mark on the 18 pt menu bar grid, where the ball is an outline until Orphic listens. The
# ball is its center and radius. The stand is its center x, top, bottom, half-width at each, how far
# the sides bow in, how rounded the corners are, and the radius around the ball's center that is cut
# from its top.
BAR_BALL = (9, 7.4, 6.8)
BAR_STAND = (9, 13.2, 17.3, 4.3, 6.0, 0.9, 0.1, 7.55)
BAR_LINE = 1.05

# The width of the macOS face on a 1024 px canvas.
FACE = 824

# On the 1024 px face, the ball and the three bars of a voice in it: each bar's left edge and height.
BALL = (512, 430, 322)
VOICE = ((345, 172), (471, 305), (597, 172))
VOICE_WIDTH = 82
# The box around the ball and its stand: left, top and side. It fills an icon that has no face.
BOX = (512 - 797 / 2, 108, 797)
# The small drawing is laid out in pixels of a 16 px icon, so its bars are two pixels wide and one apart.
# With no face a pixel is this many units. The macOS face is smaller than its icon, so there it is more.
DOT = 1024 / 16
FACE_DOT = DOT * 1024 / FACE

# The face from top to bottom.
FACE_TOP, FACE_BOTTOM = "#312e3c", "#121017"
FACE_FROM, FACE_TO = 0.22, 0.78
# The ball from the light gathered low in it to its edge, the line around it, and the bars.
GLASS = (
    (0, "#d0ffff"), (0.11, "#51e0ff"), (0.31, "#5a68ff"), (0.5, "#5a3ae0"),
    (0.72, "#3f2db4"), (0.86, "#5a49d8"), (0.96, "#8b80ff"), (1, "#c3d4ff"),
)
EDGE = ((0, "#a9a4ff"), (0.33, "#7b74f0"), (0.55, "#6a60e0"), (1, "#9a90ff"))
INK = ((0, "#ffffff"), (0.5, "#f2ffff"), (1, "#c8ffff"))
# The stand's body, the collar under the ball and the band around its foot, from left to right.
BODY = (
    (0, "#4a3dba"), (0.11, "#7a6cf0"), (0.21, "#a59eff"), (0.32, "#7466ea"),
    (0.6, "#5043c0"), (0.78, "#4336aa"), (0.96, "#7467e8"), (1, "#5a4cd0"),
)
COLLAR = (
    (0, "#171343"), (0.12, "#554acd"), (0.23, "#b2bcff"), (0.3, "#7667ff"),
    (0.54, "#372793"), (0.77, "#251476"), (0.96, "#766afa"), (1, "#2c1f92"),
)
BAND = (
    (0, "#35228b"), (0.14, "#7c7dff"), (0.23, "#b2eeff"), (0.42, "#624af6"),
    (0.71, "#3428a5"), (0.97, "#958ffa"), (1, "#473aaa"),
)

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


def blur(name, amount):
    return f'<filter id="{name}" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="{amount:g}"/></filter>'


def across(name, items):
    return f'<linearGradient id="{name}" x1="0" y1="0" x2="1" y2="0">{stops(*items)}</linearGradient>'


def down(name, items):
    return f'<linearGradient id="{name}" x1="0" y1="0" x2="0" y2="1">{stops(*items)}</linearGradient>'


def ball_paint():
    """The colors both drawings of the ball use. The dome is the sky's light in the top of the glass."""
    return f"""
<radialGradient id="glass" cx=".62" cy=".91" r=".85">{stops(*GLASS)}</radialGradient>
{down("edge", EDGE)}{down("ink", INK)}
<linearGradient id="dome" x1=".3" y1="0" x2=".5" y2="1"><stop stop-color="#fcfdff" stop-opacity=".85"/><stop offset=".27" stop-color="#afbcff" stop-opacity=".7"/><stop offset=".71" stop-color="#786fff" stop-opacity="0"/></linearGradient>"""


def voice(ball, bars, width):
    return "".join(
        f'<rect x="{x:g}" y="{ball[1] - height / 2:g}" width="{width:g}" height="{height:g}" rx="{width / 2:g}" fill="url(#ink)"/>'
        for x, height in bars
    )


def ball_layer():
    """The glass ball on the 1024 px canvas, with the voice in it."""
    x, y, radius = BALL
    return f"""
<defs>{ball_paint()}</defs>
<path d="{disc(x, y, radius)}" fill="url(#edge)"/>
<path d="{disc(x, y, radius - 6)}" fill="url(#glass)"/>
<path d="M223 406C230 244 348 129 510 129C637 129 747 210 789 333C700 227 396 491 223 406Z" fill="url(#dome)"/>
<path d="M255 326C275 251 364 172 449 166C490 163 478 204 444 215C371 237 327 274 295 337C278 368 246 360 255 326Z" fill="#fff" opacity=".94"/>
<path d="{oval(235, 407, 13, 22, 9)}" fill="#fff" opacity=".88"/>
<path d="M380 689C540 754 739 628 791 482C762 675 559 806 380 689Z" fill="#cff" opacity=".63"/>
{voice(BALL, VOICE, VOICE_WIDTH)}"""


def stand_layer():
    """The polished stand, with the dark hollow the ball sits in."""
    body = "M323 699H701C687 786 776 796 776 850Q776 898 512 898Q248 898 248 850C248 796 337 786 323 699Z"
    return f"""
<defs>
{across("body", BODY)}{across("collar", COLLAR)}{across("band", BAND)}
<linearGradient id="shade" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#0f0744"/><stop offset=".52" stop-color="#0f0744" stop-opacity=".35"/><stop offset="1" stop-color="#261974" stop-opacity="0"/></linearGradient>
</defs>
<path d="{body}" fill="url(#body)"/>
<path d="{body}" fill="url(#shade)" opacity=".35"/>
<path d="M248 850C248 886 776 886 776 850V865Q776 905 512 905Q248 905 248 865Z" fill="#2c2280"/>
<path d="M252 831C294 874 730 874 772 831Q776 840 776 850C771 896 253 896 248 850Q248 840 252 831Z" fill="url(#band)"/>
<path d="M284 696H740V720C740 804 284 804 284 720Z" fill="url(#collar)"/>
<path d="{oval(512, 696, 228, 65, 0)}" fill="#1e145a"/>
<path d="{oval(512, 703, 213, 54, 0)}" fill="#0e083d"/>"""


def small_layers(dot, radius, foot):
    """The icon for 32 px and less: a bigger ball with thicker bars, a plain stand and no fine highlights.

    `dot` is one pixel of a 16 px icon, and the ball's `radius` and the `foot` below the middle are in those.
    """
    ball = x, y, r = 512, 512 - dot, radius * dot
    foot = 512 + foot * dot
    bars = ((x - 4 * dot, 4 * dot), (x - dot, 8 * dot), (x + 2 * dot, 4 * dot))
    return f"""
<defs>{ball_paint()}{down("plain", ((0, "#6a5df0"), (1, "#a59eff")))}</defs>
<path d="M{x - 3.2 * dot:g} {y + 4 * dot:g}H{x + 3.2 * dot:g}L{x + 4.4 * dot:g} {foot - 40:g}Q{x + 4.5 * dot:g} {foot:g} {x + 4 * dot:g} {foot:g}H{x - 4 * dot:g}Q{x - 4.5 * dot:g} {foot:g} {x - 4.4 * dot:g} {foot - 40:g}Z" fill="url(#plain)"/>
<path d="{disc(*ball)}" fill="url(#edge)"/>
<path d="{disc(x, y, r - 12)}" fill="url(#glass)"/>
{voice(ball, bars, 2 * dot)}"""


def bare_icon(size, small=False):
    """The ball and its stand alone, as big as the image allows."""
    if small:
        return svg(size, small_layers(DOT, 6.5, 8), 1024)
    left, top, side = BOX
    return svg(size, f'<g transform="scale({1024 / side:g}) translate({-left:g} {-top:g})">{stand_layer()}{ball_layer()}</g>', 1024)


def app_icon(size, small=False):
    """A finished icon with the transparent margin and soft shadow macOS expects of a loose image."""
    inset, k = (1024 - FACE) / 2, FACE / 1024
    face = tile(1024)
    return svg(size, f"""
<defs>
<linearGradient id="face" x1="{FACE_FROM:g}" y1="0" x2="{FACE_TO:g}" y2="1">{stops((0, FACE_TOP), (1, FACE_BOTTOM))}</linearGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#fff" stop-opacity=".5"/><stop offset=".3" stop-color="#fff" stop-opacity=".1"/><stop offset=".7" stop-color="#fff" stop-opacity=".07"/><stop offset="1" stop-color="#fff" stop-opacity=".26"/></linearGradient>
<clipPath id="cut"><path d="{face}"/></clipPath>
{blur("soft", 17)}
</defs>
<g transform="translate({inset:g} {inset:g}) scale({k:g})">
<path d="{face}" transform="translate(0 15)" fill-opacity=".3" filter="url(#soft)"/>
<g clip-path="url(#cut)">
<path d="{face}" fill="url(#face)"/>
{small_layers(FACE_DOT, 5.2, 6.1) if small else stand_layer() + ball_layer()}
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
    def stop(color):
        return "srgb:" + ",".join([f"{int(color[i : i + 2], 16) / 255:.5f}" for i in (1, 3, 5)] + ["1.00000"])

    # The light is drawn into the layers, front to back, so the system adds only its own rim to the face.
    return {
        "fill": {
            "linear-gradient": [stop(FACE_TOP), stop(FACE_BOTTOM)],
            "orientation": {"start": {"x": FACE_FROM, "y": 0}, "stop": {"x": FACE_TO, "y": 1}},
        },
        "groups": [
            {
                "layers": [
                    {"glass": False, "image-name": "Ball.png", "name": "Ball"},
                    {"glass": False, "image-name": "Stand.png", "name": "Stand"},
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
    write(RES / "Orphic.icns", icns(app_icon(1024), app_icon(1024, small=True)))
    # The native hosts, the Windows installer and the Linux package know this icon by that name.
    write(RES / "icons/ruby.png", png(bare_icon(512), 512))
    for state, name, lit in (("idle", "orphic", False), ("recording", "orphic-active", True)):
        template = svg(36, f'<path fill-rule="evenodd" d="{bar_mark(lit)}"/>', 18)
        write(RES / f"icons/menubar-{state}@2x.png", png(template, 36))
        write(RES / f"icons/tray/{name}-symbolic.svg", tray_icon(lit))
    write(ROOT / "tools/icon/small.png", png(bare_icon(512, small=True), 512))
    write(ROOT / "docs/preview/icon.png", png(app_icon(256), 256))
    return 0


if __name__ == "__main__":
    sys.exit(main())
