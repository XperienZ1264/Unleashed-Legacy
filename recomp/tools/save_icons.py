"""Makes the file of save icons for Sonic Unleashed (RSVE8P): the pictures a game's data can
show, chosen on the file select in place of the Miis and the game's four icons
(recomp/runtime/save_icons.c, recomp/translate/experiment_save_icons.py).

    python recomp/tools/save_icons.py <picture> <iconos-partidas.bin>

The picture is a sheet of ten heads on a plain background, five on each of two rows, like the
one the icons were first drawn on. ffmpeg reads it (any format it knows). Each head is cut out
of the background: what is close to the background's colour and joined to the sheet's edge
becomes clear, with a soft edge, and the background's colour is taken out of the edge pixels.
Each is then centred on a square and made SIDE pixels wide.

The heads keep their places on the sheet as the order the file select lists them in; the
file has them by number, which is what a game's data keeps. The game's own four icons were
Sonic, Chip, Tails and Amy (0 to 3), so a game that had one of them shows the same character.

The file is the player's pictures: it stays beside the console, never in the repository.
"""
import math
import struct
import subprocess
import sys

SIDE = 256
COLUMNS, ROWS = 5, 2
# The number each place on the sheet gets, left to right, top row first: Sonic, Eggman, Tails,
# Knuckles, Shadow, Amy, Metal Sonic, Silver, Rouge, Chip.
NUMBER_AT = (0, 4, 2, 5, 6, 3, 7, 8, 9, 1)
CLEAR, SOLID = 18.0, 46.0  # Distance from the background's colour: clear below, solid above.
MARGIN = 0.06              # Of the square left empty on each side.


def read_picture(path):
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                            "-of", "csv=p=0", path], capture_output=True, text=True, check=True).stdout
    width, height = (int(v) for v in probe.strip().split(",")[:2])
    rgb = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                         capture_output=True, check=True).stdout
    return width, height, rgb


def background_colours(width, height, rgb, block=48):
    """The background's colour near each pixel: per block, the mean of the pixels close to the
    colour at the sheet's border, blocks without any taking their neighbours'."""
    border = [rgb[(y * width + x) * 3:(y * width + x) * 3 + 3] for x in range(0, width, 7) for y in (0, height - 1)]
    border += [rgb[(y * width + x) * 3:(y * width + x) * 3 + 3] for y in range(0, height, 7) for x in (0, width - 1)]
    overall = [sorted(p[c] for p in border)[len(border) // 2] for c in range(3)]
    bw, bh = (width + block - 1) // block, (height + block - 1) // block
    grid = [[None] * bw for _ in range(bh)]
    for by in range(bh):
        for bx in range(bw):
            total, count = [0, 0, 0], 0
            for y in range(by * block, min(height, (by + 1) * block), 2):
                for x in range(bx * block, min(width, (bx + 1) * block), 2):
                    p = rgb[(y * width + x) * 3:(y * width + x) * 3 + 3]
                    if sum((p[c] - overall[c]) ** 2 for c in range(3)) < 40 ** 2:
                        total = [total[c] + p[c] for c in range(3)]
                        count += 1
            if count > 20:
                grid[by][bx] = [t / count for t in total]
    for _ in range(max(bw, bh)):
        for by in range(bh):
            for bx in range(bw):
                if grid[by][bx] is None:
                    near = [grid[y][x] for y, x in ((by - 1, bx), (by + 1, bx), (by, bx - 1), (by, bx + 1))
                            if 0 <= y < bh and 0 <= x < bw and grid[y][x] is not None]
                    if near:
                        grid[by][bx] = [sum(n[c] for n in near) / len(near) for c in range(3)]
    for row in grid:
        for i, v in enumerate(row):
            if v is None:
                row[i] = list(overall)

    def at(x, y):  # Bilinear between block centres.
        fx = min(max((x + 0.5) / block - 0.5, 0), bw - 1)
        fy = min(max((y + 0.5) / block - 0.5, 0), bh - 1)
        x0, y0 = int(fx), int(fy)
        x1, y1 = min(x0 + 1, bw - 1), min(y0 + 1, bh - 1)
        tx, ty = fx - x0, fy - y0
        return [(grid[y0][x0][c] * (1 - tx) + grid[y0][x1][c] * tx) * (1 - ty) +
                (grid[y1][x0][c] * (1 - tx) + grid[y1][x1][c] * tx) * ty for c in range(3)]
    return at


def cut_out(width, height, rgb):
    """RGBA floats (0 to 1) of the whole sheet with the background made clear."""
    bg = background_colours(width, height, rgb)
    near = bytearray(width * height)  # 1: close enough to the background to be part of it.
    distance = [0.0] * (width * height)
    backs = [None] * (width * height)
    for y in range(height):
        for x in range(width):
            i = y * width + x
            b = bg(x, y)
            backs[i] = b
            d = math.sqrt(sum((rgb[i * 3 + c] - b[c]) ** 2 for c in range(3)))
            distance[i] = d
            near[i] = d < SOLID
    # Only the background that reaches the sheet's edge is cleared, so a dark part inside a
    # head stays.
    outside = bytearray(width * height)
    stack = [y * width + x for x in range(width) for y in (0, height - 1)] + [y * width + x for y in range(height) for x in (0, width - 1)]
    while stack:
        i = stack.pop()
        if outside[i] or not near[i]:
            continue
        outside[i] = 1
        x, y = i % width, i // width
        if x > 0: stack.append(i - 1)
        if x < width - 1: stack.append(i + 1)
        if y > 0: stack.append(i - width)
        if y < height - 1: stack.append(i + width)
    out = [None] * (width * height)
    for i in range(width * height):
        p = [rgb[i * 3 + c] / 255 for c in range(3)]
        if not outside[i]:
            out[i] = p + [1.0]
            continue
        a = min(max((distance[i] - CLEAR) / (SOLID - CLEAR), 0.0), 1.0)
        a = a * a * (3 - 2 * a)
        if a <= 0:
            out[i] = [0.0, 0.0, 0.0, 0.0]
            continue
        b = [v / 255 for v in backs[i]]
        out[i] = [min(max((p[c] - (1 - a) * b[c]) / a, 0.0), 1.0) for c in range(3)] + [a]
    return out


def icon(width, height, pixels, column, row):
    """One head, centred on a SIDE square, in RGBA bytes."""
    left, right = column * width // COLUMNS, (column + 1) * width // COLUMNS
    top, bottom = row * height // ROWS, (row + 1) * height // ROWS
    xs = [x for y in range(top, bottom) for x in range(left, right) if pixels[y * width + x][3] > 0.08]
    ys = [y for y in range(top, bottom) for x in range(left, right) if pixels[y * width + x][3] > 0.08]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    size = max(x1 - x0, y1 - y0) / (1 - 2 * MARGIN)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    scale = size / SIDE  # Sheet pixels in one icon pixel.
    out = bytearray(SIDE * SIDE * 4)
    taps = max(1, math.ceil(scale * 2))
    for oy in range(SIDE):
        for ox in range(SIDE):
            total, weight = [0.0, 0.0, 0.0, 0.0], 0.0
            for j in range(taps):
                for i in range(taps):
                    sx = cx + ((ox + (i + 0.5) / taps) / SIDE - 0.5) * size
                    sy = cy + ((oy + (j + 0.5) / taps) / SIDE - 0.5) * size
                    px, py = int(math.floor(sx - 0.5)), int(math.floor(sy - 0.5))
                    fx, fy = sx - 0.5 - px, sy - 0.5 - py
                    for yy, wy in ((py, 1 - fy), (py + 1, fy)):
                        for xx, wx in ((px, 1 - fx), (px + 1, fx)):
                            w = wx * wy
                            if w <= 0:
                                continue
                            if left <= xx < right and top <= yy < bottom:
                                p = pixels[yy * width + xx]
                                total[0] += p[0] * p[3] * w
                                total[1] += p[1] * p[3] * w
                                total[2] += p[2] * p[3] * w
                                total[3] += p[3] * w
                            weight += w
            a = total[3] / weight if weight else 0
            o = (oy * SIDE + ox) * 4
            if a > 0:
                for c in range(3):
                    out[o + c] = round(min(total[c] / total[3], 1.0) * 255)
            out[o + 3] = round(a * 255)
    return bytes(out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    width, height, rgb = read_picture(sys.argv[1])
    pixels = cut_out(width, height, rgb)
    icons = [None] * len(NUMBER_AT)
    for place, number in enumerate(NUMBER_AT):
        icons[number] = icon(width, height, pixels, place % COLUMNS, place // COLUMNS)
        print(f"icon {number}: place {place + 1} on the sheet")
    with open(sys.argv[2], "wb") as file:
        # Header: the mark, how many, width, height, then the order of the list (16 bytes).
        order = bytes(NUMBER_AT) + bytes(16 - len(NUMBER_AT))
        file.write(b"SUIC" + struct.pack("<III", len(icons), SIDE, SIDE) + order + b"".join(icons))
    print(f"{sys.argv[2]}: {len(icons)} icons, {SIDE}x{SIDE}")


if __name__ == "__main__":
    main()
