"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the game's warnings name the player's controller.

The game says which controller its settings are for as it starts, and stops when that one goes
away, speaking of the Classic Controller and the Wii Remote. recomp/runtime/pad_words.c writes
the same warnings for the controller the player chose. The game has two windows for them.
0x803a9e90 and 0x803aec0c take in the file of texts for each, once; 0x803aa538 and 0x803af7e0
lay out a warning as its window opens. The console is called at the start of the four, on the
game's thread: the first two for the file, the others because the controller can be changed
in the options after it was read.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_pad_words.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* pad_words */"
# Each function, and a line it has once: where the texts are taken in, or the text's number kept.
FUNCTIONS = (
    ("f_803a9e90", " if (1) { cpu.lr = 0x803a9f4cu; f_802a5c18(); }\n"),
    ("f_803aec0c", " if (1) { cpu.lr = 0x803aecb4u; f_802a5c18(); }\n"),
    ("f_803aa538", "cpu.r[31] = cpu.r[5] | cpu.r[5];\n"),
    ("f_803af7e0", "cpu.r[5] = rd32((cpu.r[31] + 128));\n"),
)
INCLUDE = '#include "functions.h"\n'
DECLARATION = f"{MARK} void pad_words_write(void);\n"
HOOK = f"{MARK} pad_words_write();\n"


def add_hooks(folder):
    """Changes the functions in a folder of generated code. Returns what it did, or None when
    they aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    after = {}
    for name, expected in FUNCTIONS:
        start = f"\nvoid {name}(void) {{"
        found = [path for path, text in before.items() if start in text]
        if len(found) != 1 or INCLUDE not in before[found[0]]:
            return None
        path = found[0]
        if path not in after:
            text = "".join(line for line in before[path].splitlines(True) if not line.startswith(MARK))
            after[path] = text.replace(INCLUDE, INCLUDE + DECLARATION, 1)
        text = after[path]
        begin = text.index(start)
        first = text.index("\n", begin + 1) + 1
        if text[begin:text.index("\n}\n", begin)].count(expected) != 1:
            return None
        after[path] = text[:first] + HOOK + text[first:]
    for path, text in after.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in after)) + ": the controller's warnings name the player's own"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the warnings' function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
