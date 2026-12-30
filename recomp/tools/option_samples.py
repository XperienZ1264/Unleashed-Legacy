"""Makes the pictures that show what each video option does, for the options menu of Sonic
Unleashed (RSVE8P) (recomp/runtime/option_samples.c).

    python recomp/tools/option_samples.py <folder of pictures> <muestras-opciones.bin>

The folder holds pictures of the game's window at 1920x1080 (or of the game's own picture, which
is stretched to that), all of the same place, one for each setting (SAMPLES names them): "base"
has every setting at its best, "limpia" is the same without the HUD, "luz" the scenery's baked
light alone, as in the finished picture the light's filter hardly shows, and "cine" one moment of a
cutscene twice, plainly enlarged on the left half and with gx_film_improved on the right.
ffmpeg reads them. A piece of each is cut out: small ones, which the menu enlarges with their
pixels square, where the pixels themselves are the point, and larger ones, made smaller here,
where the whole view is.

The file is the player's pictures of the game: it stays beside the console, never in the
repository.
"""
import struct
import subprocess
import sys
from pathlib import Path

VIEW = (784, 336)  # As large as the menu shows them on a screen 1440 lines high.
LAMP, LEAVES, FAR_ROAD = (420, 34, 196, 84), (1190, 84, 196, 84), (640, 330, 392, 168)
FEET, STREET, BOOST = (820, 848, 280, 120), (0, 130, 1920, 823), (500, 210, 1400, 600)
SONIC, COUNTER = (770, 545, 392, 168), (1528, 0, 392, 168)

# Name in the menu: (picture, the piece cut: x, y, width, height, the size it is made).
SAMPLES = {}
for step, samples in enumerate((0, 2, 4, 8)):
    SAMPLES[f"msaa{step}"] = (f"msaa{samples}", LAMP, None)
SAMPLES["alfa0"], SAMPLES["alfa1"] = ("msaa8", LEAVES, None), ("base", LEAVES, None)
SAMPLES["fxaa0"], SAMPLES["fxaa1"] = ("msaa0", LAMP, None), ("fxaa1", LAMP, None)
for step, name in enumerate(("tex0", "tex2", "tex4", "tex8", "base")):
    SAMPLES[f"texturas{step}"] = (name, FAR_ROAD, None)
for step, name in enumerate(("som0", "som512", "som1024", "som2048", "limpia", "som8192")):
    SAMPLES[f"sombras{step}"] = (name, FEET, None)
SAMPLES["gi0"], SAMPLES["gi1"] = ("luz0", STREET, VIEW), ("luz1", STREET, VIEW)
for percent in range(50, 201, 25):
    SAMPLES[f"escala{percent}"] = (f"esc{percent}", LAMP, None)
for shape in range(4):
    SAMPLES[f"forma{shape}"] = (f"forma{shape}" if shape else "base", (0, 0, 1920, 1080), (596, 336))
SAMPLES["escena"], SAMPLES["detalle"] = ("limpia", STREET, VIEW), ("limpia", SONIC, None)
SAMPLES["contador0"], SAMPLES["contador1"] = ("base", COUNTER, None), ("gi0", COUNTER, None)
SAMPLES["turbo0"], SAMPLES["turbo1"] = ("turbo0", BOOST, VIEW), ("turbo1", BOOST, VIEW)
SAMPLES["vsync0"], SAMPLES["vsync1"] = (("giro0", "giro1"), BOOST, VIEW), ("giro1", BOOST, VIEW)
AMULET = (330, 330, 392, 168)
SAMPLES["cine0"], SAMPLES["cine1"] = ("cine", AMULET, None), ("cine", (AMULET[0] + 960, *AMULET[1:]), None)
for frame in range(10):
    SAMPLES[f"cuadro{frame}"] = (f"cuadro{frame}", (500, 150, 880, 720), (410, 336))

TORN_AT = (0.36, 0.78)  # Between these parts of its height a torn picture still shows the frame before.


def cut(folder, name, piece, size):
    """The piece's pixels, RGB, with its width and height."""
    x, y, width, height = piece
    found = [path for path in (Path(folder) / f"{name}.png", Path(folder) / f"{name}.ppm") if path.exists()]
    if not found:
        raise SystemExit(f"option samples: there is no picture {name} in {folder}")
    steps = f"scale=1920:1080,crop={width}:{height}:{x}:{y}"
    if size:
        width, height = size
        steps += f",scale={width}:{height}:flags=area"
    pixels = subprocess.run(["ffmpeg", "-v", "error", "-i", str(found[0]), "-vf", steps, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                            stdout=subprocess.PIPE, check=True).stdout
    if len(pixels) != width * height * 3:
        raise SystemExit(f"option samples: {found[0]} can't be read")
    return pixels, width, height


def torn(before, after, width, height):
    """What a screen shows when the picture changes while it is being drawn."""
    first, last = (int(height * part) * width * 3 for part in TORN_AT)
    return after[:first] + before[first:last] + after[last:]


def main():
    folder, out = sys.argv[1], Path(sys.argv[2])
    parts = [b"OPTPICS1", struct.pack("<I", len(SAMPLES))]
    for name, (source, piece, size) in SAMPLES.items():
        if isinstance(source, tuple):
            before, after = (cut(folder, each, piece, size) for each in source)
            pixels, width, height = torn(before[0], after[0], *after[1:]), *after[1:]
        else:
            pixels, width, height = cut(folder, source, piece, size)
        parts += [name.encode().ljust(16, b"\0"), struct.pack("<II", width, height), pixels]
    out.write_bytes(b"".join(parts))
    print(f"{out}: {len(SAMPLES)} pictures, {out.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
