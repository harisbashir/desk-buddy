"""Remap digits to Inter's tabular-figure glyphs (".tf" suffix) so the font has fixed-width numerals."""
import sys
from fontTools.ttLib import TTFont

src, dst = sys.argv[1], sys.argv[2]
font = TTFont(src)
glyphs = set(font.getGlyphOrder())
names = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"]
remapped = 0
for table in font["cmap"].tables:
    if not table.isUnicode():
        continue
    for cp in list(table.cmap):
        base = table.cmap[cp]
        if base in names and f"{base}.tf" in glyphs:
            table.cmap[cp] = f"{base}.tf"
            remapped += 1
if remapped == 0:
    sys.exit("no tabular figures found")
font.save(dst)
