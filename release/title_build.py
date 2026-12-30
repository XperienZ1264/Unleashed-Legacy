#!/usr/bin/env python3
"""Turns the player's own disc into title.dll, with the tools the release carries.

    python title_build.py <kit> <the disc's sys folder> <work folder> [x86-64-v2]

It runs twice in the installer's hands: this writes the C and the ninja file, and ninja, which
the installer starts itself, compiles it. The kit holds engine/ (the translator and the
console's headers), hints/ (which functions run in play, by address) and toolchain/.
"""
import subprocess
import sys
from pathlib import Path


CHANGES = 24  # How many of the port's sets of changes to the game emit.py reports, each on a line.


def translate(command):
    """Runs emit.py, and says why its work can't be used, or None. Part of the port's changes
    going missing leaves a game that runs, without them: that isn't a finished install."""
    changes, missing = 0, []
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace") as process:
        for line in process.stdout:
            print(line, end="", flush=True)
            if line.startswith("experiment: "):
                changes += "steps by the frame rate" not in line
                if "not found" in line or "not as expected" in line:
                    missing.append(line.strip())
    if process.returncode:
        return f"emit.py ended with {process.returncode}"
    if missing or changes != CHANGES:
        return f"{changes} of the port's {CHANGES} sets of changes are in place, and {len(missing)} functions weren't found"
    return None


def main():
    kit, disc, work = (Path(a).resolve() for a in sys.argv[1:4])
    processor = sys.argv[4] if len(sys.argv) > 4 else "x86-64-v3"  # v2 for one without AVX2.
    engine, tools = kit / "engine", kit / "toolchain"
    sys.path.insert(0, str(engine / "recomp/translate"))
    import build_file
    generated = work / "recomp/build/generated"
    generated.mkdir(parents=True, exist_ok=True)
    (work / "recomp/build/obj").mkdir(exist_ok=True)
    hints = kit / "hints"
    # -B: nothing is written into the kit.
    wrong = translate([sys.executable, "-B", "-X", "utf8", str(engine / "recomp/translate/emit.py"), str(disc / "main.dol"), str(generated),
                            "--all-code", "--virtual-bluetooth", "--profile", str(hints / "profile.txt"),
                            "--discovered", str(hints / "discovered.txt")])
    if wrong:
        print("stop:", wrong)
        return 1
    # The C asks for ../../runtime, so what it includes sits beside it there.
    runtime = work / "recomp/runtime"
    for header in (engine / "recomp/runtime").rglob("*.h"):
        copy = runtime / header.relative_to(engine / "recomp/runtime")
        copy.parent.mkdir(parents=True, exist_ok=True)
        copy.write_bytes(header.read_bytes())
    interface = build_file.interface_check(runtime)
    flags = f"-w -fno-crash-diagnostics -fno-strict-aliasing -fwrapv -fsigned-char -ffp-contract=off -I../runtime/win -march={processor} -D_FILE_OFFSET_BITS=64"
    clang = '"' + (tools / "bin/clang.exe").as_posix() + '"'
    lines = [f"cflags = -O2 {flags} -fPIC -fvisibility=hidden {interface}", "",
             "rule cc", f"  command = {clang} $cflags -c $in -o $out", "  description = $in", "",
             # A list in a file: the objects' names together are too long for a command line.
             "rule link", f"  command = {clang} @$out.rsp -o $out -shared", "  rspfile = $out.rsp", "  rspfile_content = $in title.def libconsole.a", ""]
    objects = []
    for source in sorted(generated.glob("*.c")):
        objects.append(f"obj/{source.stem}.o")
        lines.append(f"build {objects[-1]}: cc generated/{source.name}")
    lines.append(f"build title.dll: link {' '.join(objects)}")
    build = work / "recomp/build"
    (build / "title.def").write_bytes((engine / "recomp/translate/title.def").read_bytes())
    (build / "libconsole.a").write_bytes((kit / "runtime/libconsole.a").read_bytes())
    (build / "build.ninja").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(len(objects), "files to compile", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
