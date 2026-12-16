# Fonts

`build_fonts.sh` regenerates `firmware/src/ui/fonts/*.c` and `firmware/src/ui/icons.h`.
Add an icon by putting `CONSTANT lucide-name` in `firmware/src/ui/icons.txt` and rerunning it.

- **Inter** 4.1 by Rasmus Andersson, SIL Open Font License 1.1. Digits are remapped to tabular figures (`freeze_tnum.py`) so numbers don't jitter.
- **Lucide** icons (lucide-static 1.92.0), ISC License. The ligature tables are stripped before conversion (`strip_layout.py`).

Fonts are generated uncompressed, because `LV_USE_FONT_COMPRESSED` is off.
