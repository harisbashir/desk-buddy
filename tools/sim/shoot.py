#!/usr/bin/env python3
"""Builds the host simulator, renders every scene and writes README screenshots.

Usage: python3 tools/sim/shoot.py [out_dir]   (default docs/images)
Needs g++, make, Pillow and the firmware's PlatformIO libdeps (run `pio run -e cyd` once).
Writes <name>.png at 2x, framed like the board's bezel.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
W, H, SCALE = 320, 240, 2


def rgb565(img):
    out = bytearray()
    raw = img.convert("RGB").tobytes()
    for r, g, b in zip(*[iter(raw)] * 3):
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += v.to_bytes(2, "little")
    return bytes(out)


def font(size):
    for f in ("DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(f, size)
        except OSError:
            pass
    return ImageFont.load_default()


def make_fs(fs):
    """Stand-in app icons and album art, like the PC app would send."""
    (fs / "icons").mkdir(parents=True)
    (fs / "art").mkdir()
    tiles = [("#3B82F6", "B"), ("#EF4444", "M"), ("#111827", ">_"), ("#8B5CF6", "{}"),
             ("#F59E0B", "F"), ("#10B981", "G")]
    for i, (color, glyph) in enumerate(tiles):
        im = Image.new("RGB", (48, 48), "#000000")
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((0, 0, 47, 47), 11, fill=color)
        f = font(22 if len(glyph) == 1 else 18)
        d.text((24, 24), glyph, fill="white", font=f, anchor="mm")
        (fs / "icons" / f"{101 + i}.bin").write_bytes(rgb565(im))
    art = Image.new("RGB", (96, 96))
    d = ImageDraw.Draw(art)
    for y in range(96):
        t = y / 95
        d.line((0, y, 95, y), fill=(int(255 - 120 * t), int(150 - 90 * t), int(60 + 80 * t)))
    d.ellipse((22, 30, 74, 82), fill=(255, 214, 120))
    d.rectangle((0, 70, 95, 95), fill=(40, 30, 70))
    (fs / "art" / "current.bin").write_bytes(rgb565(art))


def frame(src):
    """The panel inside a dark bezel with rounded corners."""
    shot = src.resize((W * SCALE, H * SCALE), Image.NEAREST)
    pad = 14 * SCALE
    fw, fh = shot.width + 2 * pad, shot.height + 2 * pad
    out = Image.new("RGBA", (fw, fh), (0, 0, 0, 0))
    d = ImageDraw.Draw(out)
    d.rounded_rectangle((0, 0, fw - 1, fh - 1), 18 * SCALE, fill=(24, 26, 31, 255))
    d.rounded_rectangle((pad - 3, pad - 3, pad + shot.width + 2, pad + shot.height + 2), 6, fill=(8, 8, 10, 255))
    out.paste(shot, (pad, pad))
    return out


def main():
    out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs" / "images"
    out_dir.mkdir(parents=True, exist_ok=True)
    subprocess.run(["make", "-s", f"-j{os.cpu_count()}"], cwd=HERE, check=True)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        make_fs(tmp / "fs")
        (tmp / "raw").mkdir()
        env = dict(os.environ, SIM_FS=str(tmp / "fs"), SIM_OUT=str(tmp / "raw"))
        subprocess.run([str(HERE / "build" / "sim")], env=env, check=True)
        for raw in sorted((tmp / "raw").glob("*.rgb")):
            data = raw.read_bytes()
            px = [int.from_bytes(data[i:i + 2], "little") for i in range(0, len(data), 2)]
            img = Image.new("RGB", (W, H))
            img.putdata([(((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
                         for v in px])
            frame(img).save(out_dir / f"{raw.stem}.png", optimize=True)
            print("wrote", out_dir / f"{raw.stem}.png")


if __name__ == "__main__":
    main()
