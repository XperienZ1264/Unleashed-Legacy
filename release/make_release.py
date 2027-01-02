#!/usr/bin/env python3
"""Makes the release: the folder to install from, its ZIP and the source code's ZIP.

    python release/make_release.py <output folder> --dolphin <DolphinTool.exe> --title-data <folder> --disc <DATA folder>

--title-data is the console's title-data/00010000-52535645 of someone who has played: only its
addresses (profile.txt, discovered.txt) and graphics settings (shaders.bin) are taken.
"""
import argparse
import hashlib
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
VERSION = "1.6.0"
CLANG = "C:/msys64/clang64/bin/clang.exe"
CSC = "C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe"
# Nothing that comes out of a disc may be in a release.
GAME_FILES = {".iso", ".rvz", ".wbfs", ".wad", ".wrd", ".onz", ".arc", ".gvr", ".gvm", ".adx", ".sfd", ".rso", ".sel", ".state", ".sav", ".dol"}
GAME_NAMES = {"patada-moderna.bin", "werehog-360.bin", "iconos-mandos.bin", "title.dll", "main.dol", "sysconf"}


def run(*command, **options):
    subprocess.run([str(c) for c in command], check=True, **options)


def icon(icons, path, picture=0, sizes=(256, 64, 48, 32, 16)):
    """The program's icon, out of the file of save icons that make_art.c draws."""
    data = icons.read_bytes()
    _, side, _ = struct.unpack_from("<3i", data, 4)
    pixels = data[32 + picture * side * side * 4:][:side * side * 4]
    images = []
    for size in sizes:
        rows = []
        for y in range(size):
            row = bytearray()
            for x in range(size):
                box = [(j * side + i) * 4 for j in range(y * side // size, max((y + 1) * side // size, y * side // size + 1))
                       for i in range(x * side // size, max((x + 1) * side // size, x * side // size + 1))]
                cover = sum(pixels[p + 3] for p in box)
                row += bytes([sum(pixels[p + c] * pixels[p + 3] for p in box) // cover if cover else 0 for c in (2, 1, 0)] + [cover // len(box)])
            rows.append(bytes(row))
        mask = bytes(((size + 31) // 32 * 4) * size)
        images.append(struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, size * size * 4 + len(mask), 0, 0, 0, 0) + b"".join(reversed(rows)) + mask)
    at, head = 6 + 16 * len(sizes), struct.pack("<HHH", 0, 1, len(sizes))
    for size, image in zip(sizes, images):
        head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), at)
        at += len(image)
    path.write_bytes(head + b"".join(images))


def pack(folder, target, inside):
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                archive.write(path, f"{inside}/{path.relative_to(folder).as_posix()}")


def sums(kit, disc, processor, work):
    """Compiles the game twice, as a player's computer does, and keeps only the sums of what comes out."""
    found = [compiled(kit, disc, processor, work) for _ in range(2)]
    if found[0] != found[1]:
        raise SystemExit(f"stop: the game came out different the second time, for {processor}")
    (kit / f"objects-{processor}.txt").write_text(found[0], newline="\n")


def compiled(kit, disc, processor, work):
    tools = kit / "toolchain"
    run(tools / "python/python.exe", "-I", "-B", "-X", "utf8", kit / "title_build.py", kit, disc / "sys", work, processor)
    build = work / "recomp/build"
    # Clang ends by itself in one file of several thousand, a different one each time. Again, it doesn't.
    for turn in range(5):
        if not subprocess.run([str(tools / "bin/ninja.exe"), "--quiet", "-k", "20", "title.dll"], cwd=build).returncode:
            break
    else:
        raise SystemExit("stop: the game doesn't compile")
    lines = [f"{hashlib.sha256(path.read_bytes()).hexdigest()[:16]} obj/{path.name}\n" for path in sorted((build / "obj").glob("*.o"))]
    shutil.rmtree(work)
    return "".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("output", type=Path)
    parser.add_argument("--dolphin", type=Path, required=True)
    parser.add_argument("--title-data", type=Path, required=True)
    parser.add_argument("--disc", type=Path, required=True, help="the extracted disc's DATA folder, to know what the game compiles to")
    options = parser.parse_args()
    changed = subprocess.run(["git", "-C", str(ROOT), "status", "--porcelain", "release"], capture_output=True, text=True, check=True).stdout
    if changed:
        raise SystemExit("stop: release/ has changes that aren't committed, so the source wouldn't match:\n" + changed)
    with tempfile.TemporaryDirectory(prefix="release-") as temporary:
        work = Path(temporary)
        app = work / "Unleashed Legacy"
        data = options.title_data
        run(sys.executable, HERE / "make_kit.py", work / "work", app / "kit", options.dolphin, data / "profile.txt", data / "discovered.txt", data / "shaders.bin")
        defaults = app / "kit/defaults"
        shutil.copytree(HERE / "defaults", defaults)
        run(CLANG, "-O3", "-march=x86-64-v3", "-ffast-math", "-w", HERE / "make_art.c", "-o", work / "make_art.exe")
        run(work / "make_art.exe", defaults.as_posix())
        run(CLANG, "-O3", "-march=x86-64-v3", "-ffast-math", "-w", HERE / "make_music.c", "-o", work / "make_music.exe")
        run(work / "make_music.exe", app / "kit/music.wav")
        icon(defaults / "iconos-partidas.bin", work / "icon.ico")
        run(CSC, "/nologo", "/optimize", "/target:winexe", "/platform:x64", "/codepage:65001", f"/win32icon:{work / 'icon.ico'}",
            f"/out:{app / 'UnleashedLegacy.exe'}", *sorted((HERE / "launcher").glob("*.cs")))
        for name in ("LEEME.txt", "README.txt"):
            (app / name).write_text((HERE / "docs" / name).read_text(encoding="utf-8"), encoding="utf-8-sig", newline="\r\n")
        (app / "kit/textures").mkdir()
        for path in (HERE / "docs/textures").iterdir():  # what the installed game's "Textures" folder starts with
            (app / "kit/textures" / path.name).write_text(path.read_text(encoding="utf-8"), encoding="utf-8-sig" if path.suffix == ".txt" else "utf-8", newline="\r\n")
        shutil.copy2(HERE / "docs/programs.txt", app / "kit/licenses/programs.txt")
        (app / "LICENSE.txt").write_bytes((ROOT / "LICENSE").read_bytes())
        shutil.copy2(ROOT / "CREDITS.md", app / "CREDITS.md")
        for processor in ("x86-64-v3", "x86-64-v2"):
            sums(app / "kit", options.disc, processor, work / processor)
        for path in app.rglob("*"):
            if path.suffix.lower() in GAME_FILES or path.name.lower() in GAME_NAMES:
                raise SystemExit(f"stop: {path} looks like a game's file")
        zips = options.output / "GitHub"
        zips.mkdir(parents=True, exist_ok=True)
        named = zips / f"UnleashedLegacy-{VERSION}-windows.zip"
        pack(app, named, "Unleashed Legacy")
        source = zips / f"UnleashedLegacy-{VERSION}-source.zip"
        run("git", "-C", ROOT, "archive", "--format=zip", f"--prefix=unleashed-legacy-{VERSION}/", "-o", source, "HEAD")
        (zips / "SHA256SUMS.txt").write_text("".join(f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in (named, source)))
        shutil.copytree(app, options.output, dirs_exist_ok=True)
    print(f"{named.stat().st_size / 1e6:.0f} MB in {named}")


if __name__ == "__main__":
    main()
