#!/usr/bin/env python3
"""Make kit/blood/fonts: the letters of the BloodLoss look, small enough to sit in a program.

    make_assets.py BLOOD     (BLOOD: a checkout of the BloodLoss sources, `blood/` in LevitateOS)

Reads BLOOD/login/assets/bloodloss/fonts. Needs fontTools. Run it when those
fonts change and commit what it writes. The families have names of their own, so
they never mix with a complete font of the system; a letter that is not in them
comes from the system's fonts.
"""
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

HERE = Path(__file__).resolve().parent
FONTS = Path(sys.argv[1]) / "login/assets/bloodloss/fonts"
LETTERS = [*range(0x20, 0x7F), *range(0xA0, 0x250), *range(0x1E00, 0x1F00), *range(0x2000, 0x2070),
           *range(0x20A0, 0x20C1), 0x2116, 0x2122, *range(0x2190, 0x2200), 0x2212]
BOXES = [*range(0x2500, 0x25A0)]
# The one big line of a page is always in capitals.
CAPITALS = sorted({ord(c) for n in [*range(0x20, 0x250), *range(0x370, 0x530), *range(0x2010, 0x2030)]
                   for c in chr(n).upper() if ord(c) < 0x2100})
TALL = 2

# source, file made here, family, weight, letters, stretch
FILES = [
    ("JetBrainsMono.ttf", "Mono.ttf", "BloodLoss Mono", 400, LETTERS + BOXES, None),
    ("JetBrainsMono.ttf", "MonoMedium.ttf", "BloodLoss Mono", 500, [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x2026, 0x2019, 0x201C, 0x201D], None),
    ("Inter-Regular.ttf", "Text.ttf", "BloodLoss Text", 400, LETTERS, None),
    ("BloodLossSerif.ttf", "Tall.ttf", "BloodLoss Tall", 400, CAPITALS, TALL),
]


def stretch(font, by):
    glyf = font["glyf"]
    for name in font.getGlyphOrder():
        glyph = glyf[name]
        if glyph.isComposite():
            for part in glyph.components:
                part.y = round(part.y * by)
        elif glyph.numberOfContours > 0:
            glyph.coordinates.scale((1, by))
            glyph.coordinates.toInt()
    for name in font.getGlyphOrder():
        glyf[name].recalcBounds(glyf)
    for table, fields in (("hhea", ("ascent", "descent", "lineGap")),
                          ("OS/2", ("sTypoAscender", "sTypoDescender", "sTypoLineGap", "usWinAscent", "usWinDescent", "sCapHeight"))):
        for field in fields:
            setattr(font[table], field, round(getattr(font[table], field) * by))


for source, made, family, weight, letters, tall in FILES:
    font = TTFont(FONTS / source, recalcTimestamp=False)
    options = subset.Options()
    options.layout_features = ["ccmp", "locl", "kern", "mark", "mkmk", "lnum", "case"]
    options.hinting = False
    options.recalc_timestamp = False
    chosen = subset.Subsetter(options)
    chosen.populate(unicodes=letters)
    chosen.subset(font)
    if "fvar" in font:
        font = instantiateVariableFont(font, {axis.axisTag: weight if axis.axisTag == "wght" else None for axis in font["fvar"].axes})
    if tall:
        stretch(font, tall)
    style = "Medium" if weight == 500 else "Regular"
    font["OS/2"].usWeightClass = weight
    names = font["name"]
    names.names = [r for r in names.names if r.nameID in (0, 13, 14)]
    for number, words in ((1, family), (2, style), (3, f"{family} {style}"), (4, f"{family} {style}"),
                          (6, f"{family.replace(' ', '')}-{style}")):
        names.setName(words, number, 3, 1, 0x409)
    font.save(HERE / "fonts" / made)
    print(made, (HERE / "fonts" / made).stat().st_size, "capital height", font["OS/2"].sCapHeight, "of", font["head"].unitsPerEm)
for name in ("OFL-Inter.txt", "OFL-JetBrainsMono.txt", "OFL-Playfair.txt"):
    (HERE / "fonts" / name).write_bytes((FONTS / name).read_bytes())
