#!/usr/bin/env bash
# Regenerates firmware/src/ui/fonts/*.c from Inter (OFL) and Lucide (ISC).
# Needs: node/npx, python3 (a local venv with fontTools is created in the cache dir).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="$ROOT/firmware/src/ui/fonts"
CACHE="$HERE/.cache"
INTER_VER=4.1
LUCIDE_VER=1.92.0
CONV="npx --yes lv_font_conv@1.5.3"

mkdir -p "$OUT" "$CACHE"
cd "$CACHE"

if [ ! -f Inter-Regular.ttf ]; then
  curl -fsSL -o inter.zip "https://github.com/rsms/inter/releases/download/v${INTER_VER}/Inter-${INTER_VER}.zip"
  unzip -joq inter.zip "extras/ttf/Inter-Regular.ttf" "extras/ttf/Inter-Medium.ttf" "extras/ttf/Inter-SemiBold.ttf"
  rm inter.zip
fi
if [ ! -f lucide.ttf ]; then
  npm pack "lucide-static@${LUCIDE_VER}" --silent >/dev/null
  tar xzf "lucide-static-${LUCIDE_VER}.tgz" package/font/lucide.ttf package/font/codepoints.json
  mv package/font/lucide.ttf package/font/codepoints.json . && rm -rf package lucide-static-*.tgz
fi
if [ ! -x venv/bin/python ]; then
  python3 -m venv venv && venv/bin/pip install -q fonttools
fi

# Tabular figures: lv_font_conv ignores OpenType features, so bake `tnum` into the cmap.
venv/bin/python "$HERE/freeze_tnum.py" Inter-SemiBold.ttf Inter-SemiBold-tnum.ttf

TEXT_RANGE="0x20-0x7E,0xA0-0xFF,0x2013-0x2014,0x2018-0x201D,0x2022,0x2026"
NUM_SYMBOLS="0123456789%.:/°- "

gen() { # name size font range-args...
  local name=$1 size=$2 font=$3; shift 3
  $CONV --bpp 4 --no-compress --size "$size" --format lvgl --lv-include lvgl.h --no-prefilter \
        --font "$font" "$@" -o "$OUT/$name.c" --lv-font-name "$name" >/dev/null
}

gen db_font_caption  12 Inter-Medium.ttf   -r "$TEXT_RANGE"
gen db_font_body     16 Inter-Regular.ttf  -r "$TEXT_RANGE"
gen db_font_headline 18 Inter-SemiBold.ttf -r "$TEXT_RANGE"
gen db_font_title    24 Inter-SemiBold.ttf -r "$TEXT_RANGE"
gen db_font_num32    32 Inter-SemiBold-tnum.ttf --symbols "$NUM_SYMBOLS"
gen db_font_num44    44 Inter-SemiBold-tnum.ttf --symbols "$NUM_SYMBOLS"

ICONS=$(venv/bin/python "$HERE/icon_range.py" codepoints.json "$ROOT/firmware/src/ui/icons.txt")
# lv_font_conv's parser chokes on Lucide's GSUB ligature tables: strip them, then subset.
venv/bin/python "$HERE/strip_layout.py" lucide.ttf lucide-nolayout.ttf
venv/bin/pyftsubset lucide-nolayout.ttf --unicodes="$ICONS" --output-file=lucide-subset.ttf
gen db_icons_20 20 lucide-subset.ttf -r "$ICONS"
gen db_icons_28 28 lucide-subset.ttf -r "$ICONS"

# Generate the glyph constants header from the same list.
venv/bin/python "$HERE/icon_range.py" codepoints.json "$ROOT/firmware/src/ui/icons.txt" --header > "$ROOT/firmware/src/ui/icons.h"

# LV_USE_FONT_COMPRESSED is off in lv_conf.h: compressed glyphs would all render as boxes.
if grep -L "bitmap_format = 0" "$OUT"/*.c | grep -q .; then echo "compressed font generated" >&2; exit 1; fi

echo "Approximate flash cost (bitmap + tables, from generated arrays):"
total=0
for f in "$OUT"/*.c; do
  n=$(grep -oE '0x[0-9a-fA-F]+' "$f" | wc -l)
  total=$((total + n))
  printf '  %-22s %7d B\n' "$(basename "$f" .c)" "$n"
done
printf '  %-22s %7d B (budget 358400)\n' total "$total"
[ "$total" -le 358400 ] || { echo "font budget exceeded" >&2; exit 1; }
