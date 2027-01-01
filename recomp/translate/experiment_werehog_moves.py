"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the Werehog throws what he holds with the button on
the left as well as the jump's, and with his modern style dashes with the right trigger and takes
hold of poles and doors with the button on the right.

f_801c661c is what he does while he holds something, and throws it when the jump's bit (8) is in
the controller's word. f_801991a0 has his stick read by f_801bc5a4, which sets +48 for a frame when
it has been tilted twice, and that starts the dash (f_801ca178): afterwards werehog_dash, in
recomp/runtime/werehog_moves.c, sets it by the trigger instead, and takes the dash's mark (+79) away
when it is let go. f_801bd8e0 moves him as he runs: there werehog_slows brings his speed down. f_803245dc puts the button's sign over
him while there is something to take hold of, and its second argument says which: werehog_prompt.

By hand, on a build written before: python recomp/translate/experiment_werehog_moves.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* werehog_moves */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = f"{MARK} int werehog_throws(void); void werehog_dash(uint32_t); void werehog_prompt(uint32_t); double werehog_slows(double, double);\n"
# (function, text the hook follows, the hook).
HOOKS = [
    ("void f_801c661c(void) {", "cpu.r[0] = rotl(cpu.r[0], 0) & 0x8u;", f"{MARK} if (werehog_throws()) cpu.r[0] = 0x8u;"),
    ("void f_801991a0(void) {", "f_801bc5a4(); }", f"{MARK} werehog_dash(cpu.r[29] + 2800u);"),
    ("void f_801bd8e0(void) {", "L_801bd9b8:;", f"{MARK} if (!cpu.r[31]) cpu.f[31] = cpu.p[31] = werehog_slows(cpu.f[31], single_to_double(rd32((cpu.r[13] + -32496))) * 0.5);"),
    ("void f_803245dc(void) {", "cpu.r[31] = cpu.r[4] | cpu.r[4];", f"{MARK} werehog_prompt(cpu.r[4]);"),
]


def without_hooks(text):
    """The generated code as it was before this script changed it."""
    return "".join(line for line in text.splitlines(keepends=True) if not line.startswith(MARK))


def add_hooks(folder):
    """Adds the hooks to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    texts = {}
    for function, place, hook in HOOKS:
        found = [path for path, text in before.items() if function in text]
        if len(found) != 1:
            return None
        text = texts.get(found[0]) or without_hooks(before[found[0]])
        start = text.index(function)
        end = text.index("\n}\n", start)
        body = text[start:end]
        if body.count(place) != 1 or INCLUDE not in text:
            return None
        texts[found[0]] = text[:start] + body.replace(place, f"{place}\n{hook}") + text[end:]
    for path, text in texts.items():
        text = text.replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in texts)) + ": the Werehog's throw, dash and hold"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "werehog moves: the functions aren't there or don't look as expected; nothing changed")


if __name__ == "__main__":
    main()
