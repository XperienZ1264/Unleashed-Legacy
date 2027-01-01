"""Traduce a C el juego del disco del jugador, en Android: arma.py <kit> <carpeta sys> <carpeta de trabajo>."""
import shutil
import subprocess
import sys
from pathlib import Path

CHANGES = 25  # Los juegos de cambios del port que informa emit.py, como en release/title_build.py.


def main():
    kit, disc, work = (Path(a).resolve() for a in sys.argv[1:4])
    generated = work / "build/generated"
    generated.mkdir(parents=True, exist_ok=True)
    shutil.copytree(kit / "engine/recomp/runtime", work / "runtime", dirs_exist_ok=True)  # Lo que incluye el C: ../../runtime.
    changes, missing = 0, []
    command = [sys.executable, "-B", "-X", "utf8", str(kit / "traduce.py"), str(kit / "engine/recomp/translate/emit.py"), str(disc / "main.dol"), str(generated),
               "--all-code", "--virtual-bluetooth", "--profile", str(kit / "hints/profile.txt"), "--discovered", str(kit / "hints/discovered.txt")]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace") as process:
        for line in process.stdout:
            print(line, end="", flush=True)
            if line.startswith("experiment: "):
                changes += "steps by the frame rate" not in line
                if "not found" in line or "not as expected" in line: missing.append(line)
    if process.returncode or missing or changes != CHANGES:
        print(f"stop: emit.py {process.returncode}, {changes} of {CHANGES} sets of changes, {len(missing)} functions not found")
        return 1
    return 0


sys.exit(main())
