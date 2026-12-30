"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the game is always set to the controller there is.

The game keeps which controller it is played with among its options: 0 for the Wii Remote and
Nunchuk, 1 for the Classic Controller, 2 for the GameCube's. A game never played before has the
first (0x803713d0), and shows its buttons and waits for its shakes until another is chosen in
the Wii's own options, which the port's (options_menu.c) take the place of. The port plugs in a
Classic Controller, so whoever asks for the setting (0x803716ac) gets that one, and it is put
right where it is kept, to be saved so (recomp/runtime/pad_ps2.c).

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_classic_controller.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* classic controller */"
INCLUDE = '#include "functions.h"\n'
DECLARATION = f"{MARK} uint32_t pad_ps2_controller(uint32_t set);\n"
START = "\nvoid f_803716ac(void) {"
READS = "cpu.r[0] = rd8((cpu.r[3] + 5));\n"
HOOK = f"{MARK} if (pad_ps2_controller(rd8(cpu.r[3] + 5)) != rd8(cpu.r[3] + 5)) wr8(cpu.r[3] + 5, pad_ps2_controller(rd8(cpu.r[3] + 5)));\n"


def add_hooks(folder):
    """Adds the call to a folder of generated code. Returns what it did, or None when the
    function isn't there (another game) or doesn't look as expected."""
    found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if START in (text := path.read_text())]
    if len(found) != 1:
        return None
    path, before = found[0]
    text = "".join(line for line in before.splitlines(True) if not line.startswith(MARK))
    begin = text.index(START)
    end = text.index("\n}\n", begin)
    body = text[begin:end]
    if body.count(READS) != 1 or INCLUDE not in text:
        return None
    text = (text[:begin] + body.replace(READS, HOOK + READS) + text[end:]).replace(INCLUDE, INCLUDE + DECLARATION, 1)
    if text != before:
        path.write_text(text)
    return f"{path.name}: the game is set to the Classic Controller"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the setting's function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
