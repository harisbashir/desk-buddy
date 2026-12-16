"""Drop Lucide's ligature tables (malformed for lv_font_conv/opentype.js) without parsing them."""
import sys
from fontTools.ttLib import TTFont

font = TTFont(sys.argv[1], lazy=True)
for tag in ("GSUB", "GPOS", "GDEF"):
    if tag in font:
        del font[tag]
font.save(sys.argv[2])
