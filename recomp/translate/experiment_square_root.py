"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: square roots worked out by the processor.

The Wii's processor has no exact square root, so the game's library (0x80426bd4) finds one a bit at a
time, over a hundred steps, and a stage asks for thousands in a frame: 6 % of the game's work. The
library rounds its result correctly, as the PC's own instruction does, so both give the same number to
the last bit. The instruction takes the ordinary numbers above zero, in the ordinary rounding. The rest
(zero, numbers too small to be normal, below zero, infinite or not a number) go on through the
library, which also notes the error where there is one.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_square_root.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* square root */"
START = "\nvoid f_80426bd4(void) {"
FIRST = "{ uint32_t e = (cpu.r[1] + -32); wr32s(e, cpu.r[1]); cpu.r[1] = e; }\n"
# What makes it the library's square root: its first step for zero and below, and its last.
SIGNS = ("cpu.f[1] = cpu.f[1] + cpu.f[0];", "cpu.r[4] = cpu.r[4] + 0x3fe00000u;", "cpu.r[0] = cpu.r[3] + (uint32_t)(-1023);")
HOOK = (f"{MARK} if (double_bits(cpu.f[1]) - 0x0010000000000000ull < 0x7fe0000000000000ull && !(cpu.fpscr & FPSCR_ROUNDING)) "
        "{ cpu.f[1] = __builtin_sqrt(cpu.f[1]); return; }\n")


def add_hooks(folder):
    """Adds the line to a folder of generated code. Returns what it did, or None when the
    function isn't there (another game) or doesn't look as expected."""
    found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if START in (text := path.read_text())]
    if len(found) != 1:
        return None
    path, before = found[0]
    text = "".join(line for line in before.splitlines(True) if not line.startswith(MARK))
    begin = text.index(START)
    body = text[begin:text.index("\n}\n", begin)]
    if body.count(FIRST) != 1 or any(body.count(sign) != 1 for sign in SIGNS):
        return None
    text = text[:begin] + body.replace(FIRST, HOOK + FIRST) + text[begin + len(body):]
    if text != before:
        path.write_text(text)
    return f"{path.name}: square roots by the processor"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the square root isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
