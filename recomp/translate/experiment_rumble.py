"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: vibration with the game set to the Classic
Controller, as every Xbox and PlayStation controller plays it (recomp/runtime/pad_ps2.c).

0x801afa04 takes a pattern of on and off times that the game wants to be felt, and 0x801af85c
turns the motor on in each of its on times, if the option is on. Both ask which controller is
set (0x803716ac): the remote and Nunchuk are served, once a Nunchuk is seen plugged in (bit 2
of the word at +4), and so is the GameCube's, but for the Classic Controller, which has no
motor, they do nothing. A PC
controller standing in for the Classic one does have motors, so here it gets the remote's
answers. The remote's vibration then reaches the controller as in any other game
(wii_remote.c, input.c, pads.c). 0x801af96c, which turns the motor off, already serves both.

emit.py calls add_hooks on every title it writes. A game without these functions, or where they
don't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_rumble.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* rumble */"
DECLARATIONS = f"{MARK} uint32_t pad_ps2_rumbles_as(uint32_t controller); uint32_t pad_ps2_rumbles_plugged(uint32_t plugged);"
FUNCTIONS = {"f_801af85c": 0x801af898, "f_801afa04": 0x801afa30}  # Each with where its question returns.
PLUGGED = "cpu.r[0] = rotl(cpu.r[0], 0) & 0x2u;\n"


def add_hooks(folder):
    """Adds the calls to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    include = '#include "functions.h"\n'
    changed = {}
    for function, returns in FUNCTIONS.items():
        start = f"\nvoid {function}(void) {{"
        asks = f" if (1) {{ cpu.lr = 0x{returns:08x}u; f_803716ac(); }}\n"
        found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if start in (text := path.read_text())]
        if len(found) != 1:
            return None
        path, text = found[0]
        if path in changed:
            text = changed[path]
        else:  # Without an earlier run's calls, which may differ.
            text = "".join(line for line in text.splitlines(True) if not line.startswith(MARK))
        begin = text.index(start)
        end = text.index("\n}\n", begin)
        body = text[begin:end]
        if body.count(asks) != 1 or body.count(PLUGGED) != 1 or include not in text:
            return None
        body = body.replace(asks, asks + f"{MARK} cpu.r[3] = pad_ps2_rumbles_as(cpu.r[3]);\n")
        body = body.replace(PLUGGED, f"{MARK} cpu.r[0] = pad_ps2_rumbles_plugged(cpu.r[0]);\n" + PLUGGED)
        changed[path] = text[:begin] + body + text[end:]
    for path, text in changed.items():
        path.write_text(text.replace(include, include + DECLARATIONS + "\n", 1))
    return ", ".join(sorted(path.name for path in changed)) + ": vibration with a Classic Controller"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the vibration's functions aren't there, or don't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
