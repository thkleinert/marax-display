#!/usr/bin/env python3
"""Puts the simulator's screens into a drawing of the 4.3" display, for the README.

    make -C sim
    python3 tools/bezel.py sim/out docs/display ready-photo brewing ...

Each name is read from <in>/<name>.png (800x480) and written to <out>/<name>.png:
the screen behind black glass with rounded corners, a thin rim and a soft shadow, on
a transparent background. Needs Pillow (pip install pillow).
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

SCALE = 2  # drawn at twice the size and scaled down, for smooth corners
BEZEL_X, BEZEL_Y = 44, 36  # black glass around the screen, as on the board
RADIUS = 30  # the glass's corners
SCREEN_RADIUS = 6
MARGIN = 48  # room for the shadow


def framed(screen: Image.Image) -> Image.Image:
    sw, sh = screen.size
    gw, gh = sw + 2 * BEZEL_X, sh + 2 * BEZEL_Y
    w, h = gw + 2 * MARGIN, gh + 2 * MARGIN
    s = SCALE

    canvas = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))

    # shadow: the glass's outline, blurred and moved down a little
    shadow = Image.new("L", canvas.size, 0)
    ImageDraw.Draw(shadow).rounded_rectangle(
        [MARGIN * s, (MARGIN + 14) * s, (MARGIN + gw) * s, (MARGIN + gh + 14) * s],
        radius=RADIUS * s, fill=120)
    shadow = shadow.filter(ImageFilter.GaussianBlur(22 * s))
    canvas.paste(Image.new("RGBA", canvas.size, (0, 0, 0, 255)), (0, 0), shadow)

    draw = ImageDraw.Draw(canvas)
    box = [MARGIN * s, MARGIN * s, (MARGIN + gw) * s - 1, (MARGIN + gh) * s - 1]
    # the case's edge, then the glass inside it, lighter at the top like a reflection
    draw.rounded_rectangle(box, radius=RADIUS * s, fill=(58, 58, 60, 255))
    inner = [box[0] + 3 * s, box[1] + 3 * s, box[2] - 3 * s, box[3] - 3 * s]
    glass = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(glass)
    top, bottom = inner[1], inner[3]
    for y in range(top, bottom + 1):
        t = (y - top) / (bottom - top)
        v = int(22 - 12 * t)
        gdraw.line([(inner[0], y), (inner[2], y)], fill=(v, v, v + 1, 255))
    mask = Image.new("L", canvas.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle(inner, radius=(RADIUS - 3) * s, fill=255)
    canvas.paste(glass, (0, 0), mask)

    # the screen itself, with slightly rounded corners
    big = screen.convert("RGBA").resize((sw * s, sh * s), Image.LANCZOS)
    smask = Image.new("L", big.size, 0)
    ImageDraw.Draw(smask).rounded_rectangle([0, 0, sw * s - 1, sh * s - 1], radius=SCREEN_RADIUS * s, fill=255)
    canvas.paste(big, ((MARGIN + BEZEL_X) * s, (MARGIN + BEZEL_Y) * s), smask)

    # a faint diagonal sheen over the glass
    sheen = Image.new("L", canvas.size, 0)
    ImageDraw.Draw(sheen).polygon(
        [(inner[0], inner[1]), (inner[0] + gw * s * 0.45, inner[1]), (inner[0] + gw * s * 0.25, inner[3]), (inner[0], inner[3])],
        fill=10)
    sheen = Image.composite(sheen, Image.new("L", canvas.size, 0), mask)
    canvas.paste(Image.new("RGBA", canvas.size, (255, 255, 255, 255)), (0, 0), sheen)

    return canvas.resize((w, h), Image.LANCZOS)


def main() -> int:
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[3:]:
        out = dst / f"{name}.png"
        framed(Image.open(src / f"{name}.png")).save(out, optimize=True)
        print(f"  {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
