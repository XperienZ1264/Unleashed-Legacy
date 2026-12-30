"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: a third word on the title screen, to close the port.

0x802fb8fc runs the title screen each frame, with its object in r3: which of its two words is
chosen, 0 or 1, is at +3980, and at +3988 are what was accepted (0x20 to start, 0x10 the options),
0x40 once that has finished and 0x80 once the screen has come in. Its layers are drawn from +2952,
the words being "index_01" and "index_02" and what is behind them "select_base". Those are hidden here (0x8015d2ac), and the port draws
the three (recomp/runtime/title_menu.c), after reading the pad before the game does.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_title_menu.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* title menu */"
INCLUDE = '#include "functions.h"\n'
DECLARATION = f"{MARK} int title_menu_frame(uint32_t menu, uint32_t pad, int ready);\n"
START = "\nvoid f_802fb8fc(void) {"
AFTER = "cpu.r[31] = cpu.r[3] | cpu.r[3];\n"
HOOK = (f"{MARK} {{ const uint32_t menu = cpu.r[31]; "
        "cpu.r[3] = menu + 2952; cpu.r[4] = 0x806b30c0u + 2196; f_8015d2ac(); cpu.r[3] = menu + 2952; cpu.r[4] = 0x806b30c0u + 2205; f_8015d2ac(); "
        "cpu.r[3] = menu + 2952; cpu.r[4] = 0x806b396du; f_8015d2ac(); "
        "f_80008860(); f_8001f054(); const int does = title_menu_frame(menu, cpu.r[3], rd8(menu + 3988) >> 7); "
        # As the game does when its own choice moves: the wait for its film starts again, and the sounds.
        "if (does) { f_802f5920(); cpu.f[1] = cpu.p[1] = single_to_double(rd32(cpu.r[2] + -24504)); f_8015aee0(); } "
        "if (does & 1) { cpu.r[3] = 0xa9040900u; cpu.r[4] = 0; f_800bf004(); } "
        "if (does & 2) { cpu.r[3] = menu; f_8035034c(); } cpu.r[3] = menu; }\n")


# After the wait on the title, as its film comes back and the picture goes dark: the words go with it.
LEAVES = " if (cr_bit(2)) { goto L_802fb958; }\n"
# One of the flat pieces of the picture, in r29, is about to be drawn.
PIECE_START = "\nvoid f_801e597c(void) {"
PIECE = " if (1) { cpu.lr = 0x801e59ccu; f_801e5c20(); }\n"
HOOKS = (
    (START, AFTER, HOOK, DECLARATION),
    (START, LEAVES, f"{MARK} title_menu_leaves();\n", f"{MARK} void title_menu_leaves(void);\n"),
    (PIECE_START, PIECE, f"{MARK} title_piece_reaches(cpu.r[29]);\n", f"{MARK} void title_piece_reaches(uint32_t piece);\n"),
)


def add_hooks(folder):
    """Adds the calls to a folder of generated code. Returns what it did, or None when a
    function isn't there (another game) or doesn't look as expected."""
    texts, before = {}, {}
    for path in sorted(Path(folder).glob("*.c")):
        text = path.read_text()
        if any(start in text for start, *_ in HOOKS):
            before[path] = text
            texts[path] = "".join(line for line in text.splitlines(True) if not line.startswith(MARK))
    for start, after, hook, declaration in HOOKS:
        found = [path for path, text in texts.items() if start in text]
        if len(found) != 1:
            return None
        text = texts[found[0]]
        begin = text.index(start)
        body = text[begin:text.index("\n}\n", begin)]
        if body.count(after) != 1 or INCLUDE not in text or (start == START and "f_802fb858();" not in body):
            return None
        texts[found[0]] = (text[:begin] + body.replace(after, after + hook) + text[begin + len(body):]).replace(INCLUDE, INCLUDE + declaration, 1)
    for path, text in texts.items():
        if text != before[path]:
            path.write_text(text)
    return f"{', '.join(path.name for path in texts)}: the title screen's words, with one to close the port, and its sky up to the edge"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the title screen's function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
