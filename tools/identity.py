"""Build the Calculator title and window icon pixels from the approved identity."""
from pathlib import Path
import sys

from PIL import Image

with Image.open(sys.argv[1]) as image, Path(sys.argv[2]).open("w", encoding="ascii") as output:
    for size in (16, 20, 24, 28, 32, 36, 40, 44, 48, 64):
        pixels = image.convert("RGBA").resize((size, size), Image.Resampling.BOX)
        print(f"static const uint32_t identity_{size}[] = {{", file=output)
        for y in range(size):
            for x in range(size):
                r, g, b, a = pixels.getpixel((x, y))
                print(f"0x{a:02x}{r:02x}{g:02x}{b:02x},", end="", file=output)
            print(file=output)
        print("};", file=output)
