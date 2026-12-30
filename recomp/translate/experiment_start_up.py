"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: starting goes straight to Sega's logo.

As it reads the saved data on starting, the game shows a notice of which controller it is set to
("your current configuration is for..."), and waits for it to be accepted. The notice is opened by
0x803aefe4, only then and after the controller is changed in the Wii's own options, which the port's
take the place of. Here it isn't opened: that it was to be shown is forgotten, as the game does once
it has opened it (0x80371710), and the game goes on by itself. The notice of a controller that is
unplugged is another (0x803aec0c), and stays.

The strap's warning, before it, is recomp/runtime/strap_skip.c's.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_start_up.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* start up */"
START = "\nvoid f_803aefe4(void) {"
FIRST = "{ uint32_t e = (cpu.r[1] + -16); wr32s(e, cpu.r[1]); cpu.r[1] = e; }\n"
HOOK = f"{MARK} {{ cpu.r[3] = 0; f_80371710(); return; }}\n"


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
    if body.count(FIRST) != 1 or body.count("f_80371710();") != 6:
        return None
    text = text[:begin] + body.replace(FIRST, HOOK + FIRST) + text[begin + len(body):]
    if text != before:
        path.write_text(text)
    return f"{path.name}: no notice of the controller on starting"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the notice's function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
