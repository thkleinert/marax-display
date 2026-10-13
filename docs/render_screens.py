"""Renders the OLED screens of timer.ino as SVG sketches for the README.

Usage: python3 docs/render_screens.py <path to Adafruit_GFX_Library/glcdfont.c>

Mirrors the drawing calls of the display functions in timer/timer.ino with
example values, using the same 5x7 font as the display. Update it together
with the layout.
"""
import re
import sys
from pathlib import Path

WIDTH, HEIGHT = 128, 64
SCALE, GAP, BEZEL = 4, 0.7, 14
DEGREE = chr(247)


class Display:
    def __init__(self, font):
        self.font = font
        self.pixels = set()
        self.cursor = (0, 0)
        self.size = 1

    def pixel(self, x, y, invert=False):
        if 0 <= x < WIDTH and 0 <= y < HEIGHT:
            if invert:
                self.pixels ^= {(x, y)}
            else:
                self.pixels.add((x, y))

    def fill_rect(self, x, y, w, h, invert=False):
        for i in range(x, x + w):
            for j in range(y, y + h):
                self.pixel(i, j, invert)

    def draw_rect(self, x, y, w, h):
        self.fill_rect(x, y, w, 1)
        self.fill_rect(x, y + h - 1, w, 1)
        self.fill_rect(x, y, 1, h)
        self.fill_rect(x + w - 1, y, 1, h)

    def vline(self, x, y, h, invert=False):
        self.fill_rect(x, y, 1, h, invert)

    # circles as drawn by Adafruit GFX
    def draw_circle(self, x0, y0, r):
        f, ddx, ddy, x, y = 1 - r, 1, -2 * r, 0, r
        for px, py in ((x0, y0 + r), (x0, y0 - r), (x0 + r, y0), (x0 - r, y0)):
            self.pixel(px, py)
        while x < y:
            if f >= 0:
                y -= 1
                ddy += 2
                f += ddy
            x += 1
            ddx += 2
            f += ddx
            for px, py in ((x, y), (-x, y), (x, -y), (-x, -y), (y, x), (-y, x), (y, -x), (-y, -x)):
                self.pixel(x0 + px, y0 + py)

    def fill_circle(self, x0, y0, r):
        self.vline(x0, y0 - r, 2 * r + 1)
        f, ddx, ddy, x, y, px, py = 1 - r, 1, -2 * r, 0, r, 0, r
        while x < y:
            if f >= 0:
                y -= 1
                ddy += 2
                f += ddy
            x += 1
            ddx += 2
            f += ddx
            if x < y + 1:
                self.vline(x0 + x, y0 - y, 2 * y + 1)
                self.vline(x0 - x, y0 - y, 2 * y + 1)
            if y != py:
                self.vline(x0 + py, y0 - px, 2 * px + 1)
                self.vline(x0 - py, y0 - px, 2 * px + 1)
                py = y
            px = x

    def text(self, x, y, size, string):
        for char in string:
            code = ord(char)
            if code >= 176:  # Adafruit GFX skips one glyph above 175 unless cp437(true) is set
                code += 1
            for i in range(5):
                line = self.font[code * 5 + i]
                for j in range(8):
                    if line >> j & 1:
                        self.fill_rect(x + i * size, y + j * size, size, size)
            x += 6 * size

    def svg(self, color):
        width, height = WIDTH * SCALE + 2 * BEZEL, HEIGHT * SCALE + 2 * BEZEL
        background = "#0b0b0d"
        rects = []
        for y in range(HEIGHT):
            x = 0
            while x < WIDTH:
                if (x, y) in self.pixels:
                    start = x
                    while (x, y) in self.pixels:
                        x += 1
                    rects.append(f'<rect x="{start}" y="{y}" width="{x - start}" height="1"/>')
                x += 1
        # a grid in the background color separates the pixels like on the OLED
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" width="{width}" height="{height}">'
                f'<defs><pattern id="grid" width="{SCALE}" height="{SCALE}" patternUnits="userSpaceOnUse">'
                f'<path d="M0 0H{SCALE}M0 0V{SCALE}" stroke="{background}" stroke-width="{GAP * 2}"/></pattern></defs>'
                f'<rect width="{width}" height="{height}" rx="14" fill="{background}"/>'
                f'<g transform="translate({BEZEL} {BEZEL}) scale({SCALE})" fill="{color}">{"".join(rects)}</g>'
                f'<rect x="{BEZEL}" y="{BEZEL}" width="{WIDTH * SCALE}" height="{HEIGHT * SCALE}" fill="url(#grid)"/></svg>\n')


def status_line(d, status, heating, count):
    if heating is not None:
        (d.fill_circle if heating else d.draw_circle)(3, 5, 3)
    d.text(10, 2, 1, status)
    label = f"#{count}"
    d.text(WIDTH - len(label) * 6, 2, 1, label)


def idle(d, status, heating, hx, steam, last, count):
    status_line(d, status, heating, count)
    d.text(92, 31, 3, f"{last:02d}" if last else "--")
    d.text(98, 55, 1, "LAST")
    d.text(0, 22, 3, f"{hx}{DEGREE}")
    d.text(0, 48, 2, f"{steam}{DEGREE}")


def centered(d, y, size, text):
    d.text((WIDTH - (len(text) * 6 - 1) * size) // 2, y, size, text)


def warmup(d, hx, elapsed, expected):
    centered(d, 3, 2, "HEATING")
    centered(d, 23, 3, f"{hx}{DEGREE}")
    d.draw_rect(0, 52, 128, 12)
    d.fill_rect(2, 54, min(elapsed, expected) * 124 // expected, 8)


def out_of_range(d, hx):
    centered(d, 7, 2, "SETTLING" if hx > 96 else "HEATING")
    centered(d, 29, 4, f"{hx}{DEGREE}")


def brew(d, elapsed_ms, target=(25, 35), bar_seconds=40):
    d.text(31, 0, 6, f"{min(elapsed_ms // 1000, 99):02d}")
    bar_x, bar_width = 2, 124
    d.draw_rect(0, 52, 128, 12)
    d.fill_rect(bar_x, 54, min(elapsed_ms, bar_seconds * 1000) * bar_width // (bar_seconds * 1000), 8)
    for seconds in target:
        x = bar_x + seconds * bar_width // bar_seconds
        d.vline(x, 46, 5)
        d.vline(x, 53, 10, invert=True)


def screensaver(d, x, y, status, hx):
    d.text(x, y, 2, status)
    d.text(x, y + 20, 2, f"{hx}{DEGREE}")


def main():
    source = Path(sys.argv[1]).read_text()
    font = [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", source[source.index("{"):])]
    out = Path(__file__).parent / "screens"
    out.mkdir(exist_ok=True)
    bright, dimmed = "#d8ecff", "#7d8a96"
    screens = {
        "ready": (lambda d: idle(d, "READY", False, 93, 124, 28, 5437), bright),
        "warmup": (lambda d: warmup(d, 71, 520, 1260), bright),
        "settling": (lambda d: out_of_range(d, 98), bright),
        "brew": (lambda d: brew(d, 21400), bright),
        "screensaver": (lambda d: screensaver(d, 23, 14, "READY", 93), dimmed),
    }
    for name, (draw, color) in screens.items():
        d = Display(font)
        draw(d)
        (out / f"{name}.svg").write_text(d.svg(color))
        print(f"wrote {out / name}.svg")


if __name__ == "__main__":
    main()
