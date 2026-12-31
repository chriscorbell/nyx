#!/usr/bin/env python3
"""Cuts the faces Orphic needs beyond Geist's own Regular, Medium and SemiBold, and measures all of them.

    uvx --with fonttools --with uharfbuzz python3 scripts/geist-fonts.py path/to/Geist[wght].ttf

The variable font is `fonts/Geist/variable` in https://github.com/vercel/geist-font. Each cut pins one
weight with its tracking and, where digits change in place, tabular figures baked in: a face slot can
ask for none of that on every system. The files go beside the originals in `resources/icons/geist`.
`src/onboarding/metrics.blood` carries the advances and kerning of the faces the first-run guide uses,
so its layout stays a pure function of the text.
"""
import io
import pathlib
import sys

import uharfbuzz
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

ROOT = pathlib.Path(__file__).resolve().parent.parent
FONT_DIR = ROOT / "resources" / "icons" / "geist"
METRICS = ROOT / "src" / "onboarding" / "metrics.blood"
EXTRA = "’“”…·—–•→←▲▼⌘⌥⌃⇧×é"
FIRST, LAST = 0x20, 0x7E
# Latin letters with their accents, for names.
LATIN = "".join(map(chr, range(0xA0, 0x180)))
# Marks that never stand in a sentence keep no kerning.
UNKERNED = "#$%*+<=>@[]^_`{|}~•→←▲▼⌘⌥⌃⇧×é"
# Weights differ in kerning by less than a hundredth of an em, so one face speaks for all.
KERNED_LIKE = "Geist-Regular"
# How wide the system draws a key's symbol that Geist lacks, in ems.
STAND_IN = 1.0

# file, weight, tracking in ems, tabular figures; no weight for the files Vercel cut
FACES = [
    ("Geist-Regular", None, 0, False),
    ("Geist-Medium", None, 0, False),
    ("Geist-SemiBold", None, 0, False),
    ("Geist-Tabular", 400, 0, True),
    ("Geist-Title", 600, -0.04, False),
    ("Geist-Bold", 700, -0.02, True),
]

# name, face, size, line height, system fallback
STYLES = [
    ("title", "Geist-Title", 24, 32, "SEMIBOLD"),
    ("lead", "Geist-Regular", 16, 22, "REGULAR"),
    ("body", "Geist-Regular", 14, 21, "REGULAR"),
    ("ui", "Geist-Regular", 14, 20, "REGULAR"),
    ("ui_medium", "Geist-Medium", 14, 20, "MEDIUM"),
    ("name", "Geist-SemiBold", 14, 20, "SEMIBOLD"),
    ("field", "Geist-Regular", 13, 18, "REGULAR"),
    ("meta", "Geist-Tabular", 13, 18, "REGULAR"),
    ("percent", "Geist-Medium", 13, 18, "MEDIUM"),
    ("small", "Geist-Regular", 12, 12, "REGULAR"),
    ("small_tnum", "Geist-Tabular", 12, 12, "REGULAR"),
    ("small_medium", "Geist-Medium", 12, 12, "MEDIUM"),
    ("sender", "Geist-SemiBold", 12, 13, "SEMIBOLD"),
    ("clock", "Geist-Tabular", 12, 16, "REGULAR"),
    ("stamp", "Geist-Medium", 12, 16, "MEDIUM"),
    ("tally", "Geist-SemiBold", 14, 18, "SEMIBOLD"),
    ("sign", "Geist-Medium", 22, 30, "MEDIUM"),
    ("mark", "Geist-Bold", 19, 22, "BOLD"),
    ("tile", "Geist-SemiBold", 17, 22, "SEMIBOLD"),
    ("call_small", "Geist-Bold", 30, 34, "BOLD"),
    ("score", "Geist-Bold", 76, 78, "BOLD"),
    ("fly", "Geist-SemiBold", 32, 36, "SEMIBOLD"),
    ("fly_heavy", "Geist-Bold", 32, 36, "BOLD"),
    ("key_word", "Geist-Regular", 8.2, 10, "REGULAR"),
    ("key_letter", "Geist-Medium", 12, 14, "MEDIUM"),
    ("key_letter_lit", "Geist-SemiBold", 12, 14, "SEMIBOLD"),
    ("cap_small", "Geist-Regular", 12, 14, "REGULAR"),
    ("note", "Geist-Regular", 12, 16, "REGULAR"),
]


def tabular_digits(font):
    """Points the cmap's digits at the glyphs the `tnum` feature swaps in."""
    gsub = font["GSUB"].table
    swaps = {}
    for record in gsub.FeatureList.FeatureRecord:
        if record.FeatureTag != "tnum":
            continue
        for index in record.Feature.LookupListIndex:
            for table in gsub.LookupList.Lookup[index].SubTable:
                table = getattr(table, "ExtSubTable", table)
                swaps.update(getattr(table, "mapping", {}))
    for cmap in font["cmap"].tables:
        if cmap.isUnicode():
            for code in range(0x30, 0x3A):
                name = cmap.cmap.get(code)
                cmap.cmap[code] = swaps.get(name, name)


def cut(source, name, weight, tracking, tnum):
    font = TTFont(io.BytesIO(source), recalcTimestamp=False)
    font = instancer.instantiateVariableFont(font, {"wght": weight})
    if tnum:
        tabular_digits(font)
    options = subset.Options()
    options.layout_features = ["kern", "ccmp", "liga", "locl"]
    options.hinting = False
    options.name_IDs = [0, 1, 2, 4, 6, 13, 14]
    options.notdef_outline = True
    options.drop_tables += ["STAT", "MVAR", "HVAR", "avar", "DSIG", "meta"]
    cutter = subset.Subsetter(options)
    cutter.populate(text="".join(map(chr, range(FIRST, LAST + 1))) + EXTRA + LATIN)
    cutter.subset(font)
    extra = round(tracking * font["head"].unitsPerEm)
    if extra:
        for glyph, (advance, bearing) in font["hmtx"].metrics.items():
            if advance > 0:
                font["hmtx"].metrics[glyph] = (advance + extra, bearing)
    spaced = name.replace("-", " ")
    for record in font["name"].names:
        text = {1: spaced, 2: "Regular", 4: spaced, 6: name}
        if record.nameID in text:
            record.string = text[record.nameID]
    return font


def kerning(path, codes):
    """The pairs that stand closer or further apart than their advances say."""
    font = uharfbuzz.Font(uharfbuzz.Face(uharfbuzz.Blob.from_file_path(str(path))))

    def width(text):
        buffer = uharfbuzz.Buffer()
        buffer.add_str(text)
        buffer.guess_segment_properties()
        uharfbuzz.shape(font, buffer, {"kern": True})
        return sum(position.x_advance for position in buffer.glyph_positions)

    alone = {code: width(chr(code)) for code in codes}
    pairs = []
    for i, first in enumerate(codes):
        for j, second in enumerate(codes):
            if chr(first) in UNKERNED or chr(second) in UNKERNED:
                continue
            by = width(chr(first) + chr(second)) - alone[first] - alone[second]
            if abs(by) >= 10:
                pairs.append((i * len(codes) + j, by))
    return pairs


def rows(values, per_line):
    lines = [values[i : i + per_line] for i in range(0, len(values), per_line)]
    return "".join("    " + ", ".join(map(str, line)) + ",\n" for line in lines)


def main():
    source = pathlib.Path(sys.argv[1]).read_bytes()
    codes = list(range(FIRST, LAST + 1)) + [ord(c) for c in EXTRA]
    advances, em = [], 0
    for name, weight, tracking, tnum in FACES:
        path = FONT_DIR / f"{name}.ttf"
        if weight:
            cut(source, name, weight, tracking, tnum).save(path)
        font = TTFont(path)
        em = font["head"].unitsPerEm
        cmap, metrics = font.getBestCmap(), font["hmtx"].metrics
        advances += [metrics[cmap[code]][0] if code in cmap else round(STAND_IN * em) for code in codes]
    slots = {face[0]: index for index, face in enumerate(FACES)}
    styles = [
        f"priv const ONB_{name.upper()}: OnbFont = OnbFont {{ ix: {slots[face]}, size: {float(size)}, "
        f"line: {float(line)}, fallback: ui.FACE_{fallback} }}\n"
        for name, face, size, line, fallback in STYLES
    ]
    pairs = kerning(FONT_DIR / f"{KERNED_LIKE}.ttf", codes)
    METRICS.write_text(
        "/// The first-run guide's text styles and the glyph advances of Geist.\n"
        "/// Generated by `scripts/geist-fonts.py`; edit the table there, not this file.\n"
        "namespace hex\n\n"
        "/// One text style of the guide: its place in `ONB_FONT_FILES`, point size and line height.\n"
        "@derive(Copy)\npriv struct OnbFont {\n    ix: u64\n    size: f32\n    line: f32\n"
        "    /// The system face drawn when the fonts are missing.\n    fallback: u8\n}\n\n"
        + "".join(styles)
        + f"\npriv const ONB_FONT_COUNT: u64 = {len(FACES)}\n"
        f"priv const ONB_FONT_FILES: [str; {len(FACES)}] = [\n"
        + "".join(f'    "{face[0]}",\n' for face in FACES)
        + "]\n\n"
        f"priv const ONB_EM: f32 = {float(em)}\n"
        f"priv const ONB_GLYPHS: u64 = {len(codes)}\n"
        f"/// The code points past ASCII that every face holds, in table order.\n"
        f"priv const ONB_EXTRA_GLYPHS: [u32; {len(EXTRA)}] = [\n"
        + rows([ord(c) for c in EXTRA], 12)
        + "]\n"
        f"/// `ONB_GLYPHS` advances for each face in turn, in font units, tracking included.\n"
        f"priv const ONB_ADVANCES: [u16; {len(advances)}] = [\n" + rows(advances, 19) + "]\n"
        f"/// Pairs of glyphs that kern, as first * `ONB_GLYPHS` + second, in order.\n"
        f"priv const ONB_KERNED: [u16; {len(pairs)}] = [\n" + rows([pair for pair, _ in pairs], 16) + "]\n"
        f"/// What each of those pairs' second glyph moves by, in font units.\n"
        f"priv const ONB_KERNS: [i16; {len(pairs)}] = [\n" + rows([by for _, by in pairs], 19) + "]\n"
    )
    total = sum((FONT_DIR / f"{face[0]}.ttf").stat().st_size for face in FACES)
    print(f"{len(FACES)} faces, {total // 1024} KB")


main()
