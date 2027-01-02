#!/usr/bin/env python3
"""Makes src/parts/font.hpp: the letters of the pictures, as few as they need, so that the page and the stills have the same ones without any download.
Needs fontTools. You only run this to change the letters:
  tools/font.py SairaSemiCondensed-Light.ttf SairaSemiCondensed-Medium.ttf
The two files: https://github.com/google/fonts/tree/main/ofl/sairasemicondensed (SIL Open Font License 1.1, in src/parts/font-licence.txt). Its authors keep the name Saira for the unchanged font, so this one has another."""
import base64, io, pathlib, sys
from fontTools import subset
from fontTools.ttLib import TTFont

LETTERS = "".join(map(chr, [*range(0x20, 0x7F), *range(0xC0, 0x100)])) + "±µμΩ²³°·×–—…→←−≈‘’“”§"
NAME = "Board Letters"


def smaller(path, even):
    font = TTFont(path)
    options = subset.Options(layout_features=["kern"], hinting=False, name_IDs=[0, 1, 2, 3, 4, 6, 13, 14], notdef_outline=True, glyph_names=False, drop_tables=["GSUB", "GPOS", "GDEF", "DSIG"])
    s = subset.Subsetter(options)
    s.populate(text=LETTERS)
    s.subset(font)
    # Small text: all digits as wide as a 0, so that numbers stay still while they change and stand under each other. Large numbers look torn with that
    names, widths, outlines = font.getBestCmap(), font["hmtx"], font["glyf"]
    wide = widths[names[ord("0")]][0]
    for d in "0123456789" if even else "":
        g = names[ord(d)]
        by = (wide - widths[g][0]) // 2
        outlines[g].coordinates.translate((by, 0))
        outlines[g].recalcBounds(outlines)
        widths[g] = (wide, widths[g][1] + by)
    for n in font["name"].names:
        if n.nameID in (1, 3, 4): n.string = NAME
        if n.nameID == 6: n.string = NAME.replace(" ", "")
    out = io.BytesIO()
    font.save(out)
    return base64.b64encode(out.getvalue()).decode()


if len(sys.argv) != 3: sys.exit(__doc__)
text = '''// font.hpp: the letters of the pictures, as two TrueType files in base64: thin ones for large numbers, and stronger ones for small text. Made by tools/font.py, not by hand.
// Copyright 2016 The Saira Project Authors (omnibus.type@gmail.com), with reserved font name "Saira". Changed: fewer letters, small digits of one width, another name.
// SIL Open Font License 1.1: font-licence.txt beside this file.
#pragma once
'''
for name, path in zip(("kThin", "kStrong"), sys.argv[1:]):
    data = smaller(path, name == "kStrong")
    lines = [data[i:i + 8000] for i in range(0, len(data), 8000)]
    text += f"inline constexpr const char* {name} =\n" + "\n".join(f'    "{line}"' for line in lines) + ";\n"
(pathlib.Path(__file__).resolve().parent.parent / "src/parts/font.hpp").write_text(text)
