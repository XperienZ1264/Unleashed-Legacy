#!/usr/bin/env python3
"""Builds the release's kit: everything the installer needs besides the player's disc.

    python release/make_kit.py <work folder> <kit folder> <DolphinTool.exe> <profile.txt> <discovered.txt> [shaders.bin]

The console is compiled here from the committed code, never the working copy, so nothing
unfinished gets in. The compiler, ninja, Python and the libraries come from this computer's
MSYS2 and Python, only the files a title's build uses, with their licences beside them.
"""
import modulefinder
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MSYS2 = Path(os.environ.get("MSYS2_ROOT", "C:/msys64")) / "clang64"
BIN = MSYS2 / "bin"
PACKAGES = {  # The licences to carry, and which package each file is from.
    "clang": "Clang and LLVM", "lld": "LLD", "compiler-rt": "compiler-rt", "libc++": "libc++", "libunwind": "libunwind",
    "crt": "mingw-w64 runtime", "headers": "mingw-w64 headers", "libwinpthread": "winpthreads", "ninja": "Ninja", "glfw": "GLFW", "sdl3": "SDL 3",
    "shaderc": "shaderc", "spirv-tools": "SPIRV-Tools", "glslang": "glslang", "vulkan-loader": "Vulkan loader", "zlib": "zlib", "zstd": "Zstandard",
    "libffi": "libffi", "libxml2": "libxml2", "libiconv": "libiconv",
}


def run(*command, **options):
    print(">", " ".join(str(c) for c in command)[:200], flush=True)
    subprocess.run([str(c) for c in command], check=True, **options)


def libraries(*programs):
    """The files of MSYS2's bin folder that these need, and what those need."""
    found, todo = [], list(programs)
    while todo:
        text = subprocess.run([str(BIN / "llvm-objdump.exe"), "-p", str(BIN / todo.pop())], capture_output=True, text=True).stdout
        for line in text.splitlines():
            name = line.split()[-1] if "DLL Name" in line else ""
            if name and (BIN / name).is_file() and name not in found:
                found.append(name)
                todo.append(name)
    return found


def put(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, target)


def check_older(program):
    """Stops if a program for processors without AVX2 has an instruction they lack."""
    text = subprocess.run([str(BIN / "llvm-objdump.exe"), "-d", "--no-show-raw-insn", str(program)], capture_output=True, text=True, check=True).stdout
    # tzcnt isn't here: an older processor takes it for bsf, and the compiler only writes it where both give the same.
    newer = re.findall(r"^\s*[0-9a-f]+:\s+(v[a-z0-9]+|andn[lq]|bextr[lq]|bls\w+|bzhi[lq]|mulx[lq]|pdep[lq]|pext[lq]|rorx[lq]|s[ah][rl]x[lq]|lzcnt\w*|movbe\w*)\s", text, re.M)
    if newer or len(text) < 1000000:
        raise SystemExit(f"stop: {program.name} for older processors has {len(newer)} instructions they lack, such as {newer[:3]}")


def check(kit):
    """Stops if a file names a folder of this computer's user."""
    names = {str(Path.home()), Path.home().as_posix(), Path.home().name}
    for path in kit.rglob("*"):
        if path.is_file():
            data = path.read_bytes().lower()
            for name in names:
                if re.search(rb"[\\/]" + re.escape(name.lower().encode()) + rb"[\\/]", data) or str(Path.home()).lower().encode("utf-16-le") in data:
                    raise SystemExit(f"stop: {path} names this computer's user")


def main():
    work, kit, dolphin, profile, discovered = (Path(a).resolve() for a in sys.argv[1:6])
    os.environ["PATH"] = f"{BIN}{os.pathsep}{os.environ['PATH']}"
    work.mkdir(parents=True, exist_ok=True)
    tree = work / "tree"
    shutil.rmtree(tree, ignore_errors=True)
    shutil.rmtree(kit, ignore_errors=True)
    run("git", "-C", ROOT, "archive", "--format=zip", "-o", work / "tree.zip", "HEAD")
    zipfile.ZipFile(work / "tree.zip").extractall(tree)

    build = tree / "recomp/build"
    (build / "obj").mkdir(parents=True)
    (build / "generated").mkdir()
    # Relative names, so no folder of this computer's ends up in the program.
    (tree / "recomp/runtime/control_pipe.c").unlink()  # Another program could look into the game with it, and play it.
    run(sys.executable, "../translate/build_file.py", ".", "vulkan", cwd=build)
    text = (build / "build.ninja").read_text()
    if "-march=x86-64-v3" not in text:
        raise SystemExit("stop: build_file.py doesn't name the processor as expected")
    # Save states are for making the port, not for playing it: savestate.h leaves them out. So are the control pipe and most
    # of the console's settings in the environment: player_env.c knows only the ones for playing.
    alone = "-DNO_SAVESTATES -DNO_DEVELOPER_TOOLS -Dgetenv=player_getenv "
    (build / "build.ninja").write_text(text.replace(" -Wl,--out-implib", " -s -Wl,--out-implib").replace("cflags = ", "cflags = " + alone, 1).replace("  cflags = ", "  cflags = " + alone))
    run("ninja", "--quiet", "wii-recomp.exe", cwd=build)
    # The same console again for processors without AVX2. The installer puts in one or the other.
    older = tree / "recomp/build-older"
    (older / "obj").mkdir(parents=True)
    (older / "build.ninja").write_text((build / "build.ninja").read_text().replace("-march=x86-64-v3", "-march=x86-64-v2"))
    run("ninja", "--quiet", "wii-recomp.exe", cwd=older)

    runtime = kit / "runtime"
    if b"WII_RECOMP_SAVESTATES" in (build / "wii-recomp.exe").read_bytes():
        raise SystemExit("stop: the console was built with save states")
    for program in (build / "wii-recomp.exe", older / "wii-recomp.exe"):
        if b"CreateNamedPipe" in program.read_bytes():
            raise SystemExit(f"stop: {program} was built with the control pipe")
    check_older(older / "wii-recomp.exe")
    put(build / "wii-recomp.exe", runtime / "wii-recomp.exe")
    put(older / "wii-recomp.exe", kit / "runtime-older/wii-recomp.exe")
    put(build / "libconsole.a", runtime / "libconsole.a")
    listed = subprocess.run([str(BIN / "llvm-objdump.exe"), "-p", str(build / "wii-recomp.exe")], capture_output=True, text=True).stdout
    direct = [line.split()[-1] for line in listed.splitlines() if "DLL Name" in line and (BIN / line.split()[-1]).is_file()]
    for name in direct + libraries(*direct):
        put(BIN / name, runtime / name)

    engine = kit / "engine"
    for path in sorted((tree / "recomp/translate").glob("*")):
        if path.is_file():
            put(path, engine / "recomp/translate" / path.name)
    for path in sorted((tree / "recomp/runtime").glob("*.h")):
        put(path, engine / "recomp/runtime" / path.name)
    for path in sorted((tree / "recomp/runtime/win").rglob("*.h")):
        put(path, engine / path.relative_to(tree))
    put(ROOT / "release/title_build.py", kit / "title_build.py")
    put(profile, kit / "hints/profile.txt")
    put(discovered, kit / "hints/discovered.txt")
    if len(sys.argv) > 6:
        put(Path(sys.argv[6]), kit / "hints/shaders.bin")

    tools = kit / "toolchain"
    for name in ["clang.exe", "ld.lld.exe", "ninja.exe"] + libraries("clang.exe", "ld.lld.exe", "ninja.exe"):
        put(BIN / name, tools / "bin" / name)
    # The headers a title's code reaches, found by asking the compiler.
    probe = work / "probe.c"
    probe.write_text("#include <math.h>\n#include <string.h>\n#include <stdio.h>\n#include <stdlib.h>\n" +
                     "".join(f'#include "{(tree / "recomp/runtime" / name).as_posix()}"\n' for name in ("cpu.h", "guest_memory.h", "title.h", "modules.h")))
    made = subprocess.run([str(BIN / "clang.exe"), "-march=x86-64-v3", "-DTITLE_INTERFACE=1", "-I" + str(tree / "recomp/runtime/win"), "-M", str(probe)], stdout=subprocess.PIPE, text=True, check=True).stdout
    for name in made.replace("\\\n", " ").split():
        path = Path(name)
        if path.is_file() and path.resolve().is_relative_to(MSYS2.resolve()):
            put(path, tools / path.resolve().relative_to(MSYS2.resolve()))
    # What linking opens, found by asking the linker.
    (work / "empty.c").write_text("double f(double x) { extern double sin(double); return sin(x); }\n")
    asked = subprocess.run([str(BIN / "clang.exe"), "-shared", str(work / "empty.c"), "-o", str(work / "empty.dll"), "-###"], capture_output=True, text=True).stderr
    wanted = {word.strip('"') for word in asked.split()}
    for word in sorted(wanted):
        path = Path(word)
        if path.suffix in {".o", ".a"} and path.is_file() and MSYS2 in path.parents:
            put(path, tools / path.relative_to(MSYS2))
        if word.startswith("-l"):
            for name in (f"lib{word[2:]}.dll.a", f"lib{word[2:]}.a"):
                if (MSYS2 / "lib" / name).is_file():
                    put(MSYS2 / "lib" / name, tools / "lib" / name)

    # Python: the program, its library and the modules the translator imports.
    home = Path(sys.base_prefix)
    python = tools / "python"
    # The only places it looks for modules, whatever else the player's computer has installed.
    (python / f"python{sys.version_info[0]}{sys.version_info[1]}._pth").parent.mkdir(parents=True)
    (python / f"python{sys.version_info[0]}{sys.version_info[1]}._pth").write_text(f"python{sys.version_info[0]}{sys.version_info[1]}.zip\n.\n../../engine/recomp/translate\n")
    for name in ("python.exe", f"python{sys.version_info[0]}{sys.version_info[1]}.dll", "vcruntime140.dll", "LICENSE.txt"):
        put(home / name, python / name)
    finder = modulefinder.ModuleFinder(path=[str(tree / "recomp/translate"), str(tree / "recomp/tools"), str(home / "Lib"), str(home / "DLLs")])
    finder.run_script(str(tree / "recomp/translate/emit.py"))
    finder.load_file(str(tree / "recomp/translate/build_file.py"))
    archive = zipfile.ZipFile(python / f"python{sys.version_info[0]}{sys.version_info[1]}.zip", "w", zipfile.ZIP_DEFLATED)
    library = home / "Lib"
    names = {Path(m.__file__) for m in finder.modules.values() if m.__file__}
    names |= set((library / "encodings").glob("*.py")) | set((library / "collections").glob("*.py")) | set((library / "importlib").glob("*.py"))
    for name in ("site.py", "codecs.py", "io.py", "abc.py", "os.py", "stat.py", "ntpath.py", "posixpath.py", "genericpath.py", "_sitebuiltins.py", "runpy.py", "pkgutil.py"):
        names.add(library / name)
    for path in sorted(names):
        if path.suffix == ".py" and library in path.parents:
            archive.write(path, path.relative_to(library).as_posix())
        elif path.name in ("_multiprocessing.pyd", "_socket.pyd", "select.pyd"):
            put(path, python / path.name)
    archive.close()

    put(dolphin, tools / "dolphin/DolphinTool.exe")
    for path in sorted((dolphin.parent / "Licenses").glob("*")):
        put(path, tools / "dolphin/Licenses" / path.name)
    put(dolphin.parent / "COPYING", tools / "dolphin/COPYING")

    licences = MSYS2 / "share/licenses"
    for name, title in PACKAGES.items():
        folder = licences / name
        if not folder.is_dir():
            print("no licence folder for", title, f"({name})")
            continue
        for path in folder.rglob("*"):
            if path.is_file():
                put(path, kit / "licenses" / title / path.relative_to(folder))
    check(kit)
    size = sum(p.stat().st_size for p in kit.rglob("*") if p.is_file())
    print(f"the kit is {size / 1e6:.0f} MB in {kit}")


if __name__ == "__main__":
    main()
