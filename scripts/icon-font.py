#!/usr/bin/env python3
"""Cuts the icons Orphic uses out of Lucide's font, so every window draws the same ones on every system.

    uvx --with fonttools python3 scripts/icon-font.py path/to/lucide-static/package

The package is `lucide-static` 1.97.0 from npm. The font and Lucide's license go to
`resources/icons/lucide`, and the names with their characters to `src/icon_table.blood`. The names on
the left are the ones the views ask for; they came with Hex, so changes picked from it still fit.
After adding an icon, run this again. The icons after it move to other characters, so the few that
`libs/hex_host/mac/geist_host.h` repeats need the new ones; `src/geist_tests.blood` says when.
"""
import json
import pathlib
import sys
from array import array

from fontTools import subset
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables import ttProgram
from fontTools.ttLib.tables._g_l_y_f import Glyph, GlyphCoordinates

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "resources" / "icons" / "lucide"
TABLE = ROOT / "src" / "icon_table.blood"
FIRST = 0xE000

ICONS = {
    "antenna.radiowaves.left.and.right": "bluetooth",
    "arrow.clockwise": "rotate-cw",
    "arrow.counterclockwise": "rotate-ccw",
    "arrow.down.circle": "circle-arrow-down",
    "arrow.left.and.right": "move-horizontal",
    "arrow.right": "arrow-right",
    "arrow.triangle.2.circlepath": "refresh-cw",
    "arrow.up.and.down": "move-vertical",
    "arrow.up.right": "arrow-up-right",
    "arrow.up.right.square": "square-arrow-out-up-right",
    "arrow.uturn.backward": "undo-2",
    "book.closed": "book-a",
    "capslock": "arrow-big-up-dash",
    "captions.bubble": "captions",
    "checkmark": "check",
    "checkmark.circle.fill": "circle-check",
    "chevron.down": "chevron-down",
    "chevron.left": "chevron-left",
    "chevron.right": "chevron-right",
    "circle.lefthalf.filled": "contrast",
    "clock.arrow.circlepath": "history",
    "command": "command",
    "computermouse": "mouse",
    "doc.on.clipboard": "clipboard-paste",
    "doc.on.doc": "copy",
    "dock.rectangle": "dock",
    "exclamationmark.triangle.fill": "triangle-alert",
    "eye": "eye",
    "eye.slash": "eye-off",
    "folder": "folder",
    "gearshape": "settings",
    "globe": "globe",
    "hand.tap": "pointer",
    "keyboard": "keyboard",
    "lock": "lock",
    "lock.fill": "lock",
    "magnifyingglass": "search",
    "menubar.rectangle": "app-window",
    "mic": "mic",
    "mic.slash": "mic-off",
    "pause.circle": "circle-pause",
    "pause.fill": "pause",
    "pencil": "pencil",
    "person.2.wave.2": "users",
    "play.fill": "play",
    "plus": "plus",
    "record.circle": "circle-dot",
    "recordingtape": "voicemail",
    "rectangle.bottomthird.inset.filled": "panel-bottom",
    "return": "corner-down-left",
    "signature": "signature",
    "slider.horizontal.3": "sliders-horizontal",
    "speaker.slash": "volume-x",
    "speaker.wave.2": "volume-2",
    "square.and.arrow.down": "download",
    "square.and.arrow.up": "share",
    "stop.fill": "square",
    "sun.max": "sun",
    "terminal": "square-terminal",
    "text.append": "pen-line",
    "text.badge.checkmark": "list-check",
    "text.cursor": "text-cursor",
    "text.quote": "text-quote",
    "textformat": "case-sensitive",
    "trash": "trash-2",
    "video.fill": "video",
    "waveform": "audio-lines",
    "waveform.path.ecg": "activity",
    "xmark": "x",
    "xmark.circle": "circle-x",
    "xmark.circle.fill": "circle-x",
}


def rings(font, name):
    """The closed outlines of a glyph, each as its points with their on-curve flags."""
    coords, ends, flags = font["glyf"][name].getCoordinates(font["glyf"])
    start, out = 0, []
    for end in ends:
        out.append(([tuple(p) for p in coords[start : end + 1]], [f & 1 for f in flags[start : end + 1]]))
        start = end + 1
    return out


def area(ring):
    points = ring[0]
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])) / 2


def glyph(kept):
    made = Glyph()
    points = [p for coords, _ in kept for p in coords]
    made.numberOfContours = len(kept)
    made.coordinates = GlyphCoordinates(points)
    made.flags = array("B", [f for _, on in kept for f in on])
    made.endPtsOfContours = [sum(len(c) for c, _ in kept[: i + 1]) - 1 for i in range(len(kept))]
    made.program = ttProgram.Program()
    made.program.fromBytecode(b"")
    return made


def bars(*boxes, corner):
    """Rounded bars, as (x, y, width, height) in thousandths of the icon's square."""
    pen = TTGlyphPen(None)
    for x, y, w, h in boxes:
        l, r, b, t, c = x, x + w, y, y + h, corner
        pen.moveTo((l, b + c))
        pen.lineTo((l, t - c))
        pen.qCurveTo((l, t), (l + c, t))
        pen.lineTo((r - c, t))
        pen.qCurveTo((r, t), (r, t - c))
        pen.lineTo((r, b + c))
        pen.qCurveTo((r, b), (r - c, b))
        pen.lineTo((l + c, b))
        pen.qCurveTo((l, b), (l, b + c))
        pen.closePath()
    return pen.glyph()


def solid(font, name, asked):
    """The filled drawing of the few icons Lucide only outlines, or None."""
    if asked == "stop.fill":
        return bars((190, 190, 620, 620), corner=110)
    if asked == "pause.fill":
        return bars((235, 170, 170, 660), (595, 170, 170, 660), corner=60)
    drawn = rings(font, name)
    if asked == "circle.lefthalf.filled":
        return glyph([r for r in drawn if r is not min(drawn, key=lambda q: abs(area(q)))])
    if asked in ("play.fill", "video.fill"):
        # An outline runs one way around the shape and the other way around the hole in it.
        outer = area(max(drawn, key=lambda q: abs(area(q)))) > 0
        return glyph([r for r in drawn if (area(r) > 0) == outer])
    return None


def main(package):
    codes = json.loads((package / "font" / "codepoints.json").read_text())
    font = TTFont(package / "font" / "lucide.ttf", recalcTimestamp=False)
    # Its ligatures by name, which Orphic has no use for, don't load.
    del font["GSUB"]
    cmap = font.getBestCmap()
    glyphs = {name: cmap[codes[name]] for name in ICONS.values()}
    options = subset.Options()
    options.layout_features = []
    options.hinting = False
    options.notdef_outline = True
    options.glyph_names = True
    options.name_IDs = [0, 1, 2, 4, 6]
    cutter = subset.Subsetter(options)
    cutter.populate(unicodes=[codes[name] for name in ICONS.values()])
    cutter.subset(font)

    table, order = {}, list(font.getGlyphOrder())
    for i, (asked, name) in enumerate(sorted(ICONS.items())):
        made = solid(font, glyphs[name], asked)
        cut = glyphs[name]
        if made is not None:
            cut = f"{glyphs[name]}.solid"
            order.append(cut)
            font.setGlyphOrder(order)
            font["glyf"].glyphs[cut] = made
            font["hmtx"].metrics[cut] = (1000, 0)
        table[FIRST + i] = cut
    font["glyf"].setGlyphOrder(order)
    for sub in font["cmap"].tables:
        sub.cmap = dict(table)
    # The icon's square is the line, so centering a line centers the icon.
    font["hhea"].ascent, font["hhea"].descent, font["hhea"].lineGap = 1000, 0, 0
    os2 = font["OS/2"]
    os2.sTypoAscender, os2.sTypoDescender, os2.sTypoLineGap = 1000, 0, 0
    os2.usWinAscent, os2.usWinDescent = 1000, 0
    for name in order:
        g = font["glyf"][name]
        g.recalcBounds(font["glyf"])
        font["hmtx"].metrics[name] = (1000, getattr(g, "xMin", 0))
    for record in font["name"].names:
        text = {1: "Orphic Icons", 2: "Regular", 4: "Orphic Icons", 6: "OrphicIcons"}
        if record.nameID in text:
            record.string = text[record.nameID]
    OUT.mkdir(parents=True, exist_ok=True)
    font.save(OUT / "Orphic-Icons.ttf")
    (OUT / "LICENSE.txt").write_text((package / "LICENSE").read_text())

    rows = "".join(f'    ("{asked}", 0x{FIRST + i:X}), // {ICONS[asked]}\n' for i, asked in enumerate(sorted(ICONS)))
    TABLE.write_text(
        "/// The icons in `resources/icons/lucide/Orphic-Icons.ttf`, by the name the views use, with the Lucide icon\n"
        "/// each one is. Generated by `scripts/icon-font.py`.\n"
        "namespace hex\n\n"
        f"priv const ICON_TABLE: [(str, u32); {len(ICONS)}] = [\n{rows}]\n"
    )
    size = (OUT / "Orphic-Icons.ttf").stat().st_size
    print(f"{len(ICONS)} icons, {size} bytes")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(pathlib.Path(sys.argv[1]))
