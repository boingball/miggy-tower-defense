"""Regenerate the two planar texture layers from the preserved tabletop PNG."""
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parent.parent
img = Image.open(root / "tower_bg.png").convert("L").resize((320, 160), Image.Resampling.LANCZOS)
planes = [bytearray(6400), bytearray(6400)]
for y in range(160):
    for x in range(320):
        shade = min(3, max(0, (img.getpixel((x, y)) - 45) // 43))
        for bit, plane in enumerate(planes):
            if shade & (1 << bit):
                plane[y * 40 + x // 8] |= 128 >> (x % 8)
(root / "src" / "board.planar").write_bytes(b"".join(planes))
