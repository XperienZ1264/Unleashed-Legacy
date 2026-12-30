#!/usr/bin/env python3
"""Cut the controllers out of a player's own picture, for the options' controller panel.

The pictures show, one after another, the Xbox, Nintendo, PlayStation 5, PlayStation 4
and Wii Classic controllers, side by side or each in a picture of its own, on a plain background and with a
closed outline darker than it. The last two may be left out. This takes the background away and writes each, at the size it has in the picture, to one
file the console reads (pad_pictures.c) in place of the ones it draws. The console fits
them to the panel, so the larger the picture, the sharper they are on a large screen:

    python3 recomp/tools/pad_pictures_cut.py picture.png [more.png ...] iconos-mandos.bin

Put it beside the video settings. It holds the player's picture:
keep it out of the repository. ffmpeg reads the picture.

Its layout: "PADPICS1", a little-endian count, then for each its number (pad_icons.h's
sets), width and height (32 bits each) and its pixels, red, green, blue and alpha, not
multiplied by alpha, top row first.
"""
import struct
import subprocess
import sys

FRAME = 5  # Pixels around the picture that aren't looked at: some have a line there.
NEAR = 34  # How far a colour may be from the background's and still be it.
RIM = 3  # How deep into a controller the background's colour is mixed in.


def read(path):
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height", "-of", "csv=p=0", path], capture_output=True, text=True, check=True)
    width, height = map(int, probe.stdout.strip().split(",")[:2])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
    inner = width - 2 * FRAME
    pixels = []
    for y in range(FRAME, height - FRAME):
        row = raw[(y * width + FRAME) * 3:(y * width + FRAME + inner) * 3]
        pixels += zip(row[0::3], row[1::3], row[2::3])
    return inner, height - 2 * FRAME, pixels


def apart(a, b):
    return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2) ** 0.5


def background(width, height, pixels):
    """How many steps each pixel is from the background: 0 is the background itself, reached
    from the picture's edges, and RIM + 1 is well inside a controller."""
    edge = [x + y * width for y in (0, height - 1) for x in range(width)] + [x + y * width for x in (0, width - 1) for y in range(height)]
    colour = tuple(sorted(pixels[i][c] for i in edge)[len(edge) // 2] for c in range(3))
    deep = [RIM + 1] * len(pixels)
    stack = [i for i in edge if apart(pixels[i], colour) < NEAR]
    for i in stack:
        deep[i] = 0

    def beside(i):
        x = i % width
        return [j for j, there in ((i - 1, x > 0), (i + 1, x < width - 1), (i - width, i >= width), (i + width, i < len(pixels) - width)) if there]

    while stack:
        for j in beside(stack.pop()):
            if deep[j] and apart(pixels[j], colour) < NEAR:
                deep[j] = 0
                stack.append(j)
    ring = [i for i, d in enumerate(deep) if d == 0]
    for step in range(1, RIM + 1):
        following = []
        for i in ring:
            for j in beside(i):
                if deep[j] > step:
                    deep[j] = step
                    following.append(j)
        ring = following
    return colour, deep


def cut(width, height, pixels):
    """The picture as (red, green, blue, alpha), colours multiplied by alpha, 0 to 1."""
    colour, deep = background(width, height, pixels)
    out = []
    for i, (pixel, d) in enumerate(zip(pixels, deep)):
        if d == 0:
            out.append((0.0, 0.0, 0.0, 0.0))
            continue
        if d > RIM:
            out.append((pixel[0] / 255, pixel[1] / 255, pixel[2] / 255, 1.0))
            continue
        # The outline's own colour is the nearby one furthest from the background's.
        x, y = i % width, i // width
        near = [pixels[v * width + u] for v in range(max(y - RIM, 0), min(y + RIM + 1, height)) for u in range(max(x - RIM, 0), min(x + RIM + 1, width))]
        line = max(near, key=lambda p: apart(p, colour))
        # How much of the way from the background's colour to the outline's this pixel is.
        way = [b - a for a, b in zip(colour, line)]
        alpha = sum((p - a) * w for p, a, w in zip(pixel, colour, way)) / max(sum(w * w for w in way), 1)
        alpha = min(max(alpha, 0.0), 1.0)
        ink = line if alpha < 0.98 else pixel
        out.append((ink[0] / 255 * alpha, ink[1] / 255 * alpha, ink[2] / 255 * alpha, alpha))
    return out


def pieces(width, height, picture):
    """Where each controller is: left, top, right and bottom, just past."""
    used = [any(picture[y * width + x][3] > 0.5 for y in range(height)) for x in range(width)]
    spans, start = [], None
    for x, u in enumerate(used + [False]):
        if u and start is None:
            start = x
        if not u and start is not None:
            if x - start > width // 20:
                spans.append((start, x))
            start = None
    found = []
    for left, right in spans:
        rows = [y for y in range(height) if any(picture[y * width + x][3] > 0.5 for x in range(left, right))]
        found.append((max(left - 1, 0), max(rows[0] - 1, 0), min(right + 1, width), min(rows[-1] + 2, height)))
    return found


def plain(width, picture, box):
    """One controller by itself, its colours no longer multiplied by alpha."""
    left, top, right, bottom = box
    out = bytearray()
    for y in range(top, bottom):
        for red, green, blue, alpha in picture[y * width + left:y * width + right]:
            out += bytes(round(min(c / alpha, 1.0) * 255) if alpha > 0 else 0 for c in (red, green, blue))
            out.append(round(alpha * 255))
    return right - left, bottom - top, bytes(out)


# What each controller found is, by the sets of pad_icons.h: Xbox, Switch, PlayStation 5,
# PlayStation 4 and Wii Classic.
SETS = (0, 1, 2, 4, 5)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    cuts = []
    for path in sys.argv[1:-1]:
        width, height, pixels = read(path)
        picture = cut(width, height, pixels)
        for box in pieces(width, height, picture):
            print(path, "controller at", box)
            cuts.append(plain(width, picture, box))
    if len(cuts) not in (3, 4, 5):
        sys.exit(f"found {len(cuts)} controllers on a plain background, not three to five")
    with open(sys.argv[-1], "wb") as file:
        file.write(b"PADPICS1" + struct.pack("<I", len(cuts)))
        for number, (wide, high, pixels) in zip(SETS, cuts):
            file.write(struct.pack("<3I", number, wide, high) + pixels)


if __name__ == "__main__":
    main()
