"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: a pause menu in the cutscenes
(recomp/runtime/cutscene_menu.c).

Cutscenes are run by a script, movie.nut, which the game compiles from text each time one
plays. The changes to the title:

- f_80275734 compiles a script (r5 its text, r6 its name): the console adds the menu to the
  cutscenes' first.
- f_80338f00 is the scripts' CheckSkipMovie, whose number is a cutscene's, 0 to 59. The menu
  calls it with numbers from 1000 for what a script can't do itself. Most are answered by the
  console; here, 1001 asks the game whether it is stopped for something else (f_80337400: its
  own error screens and such), and 1004 to 1007 make the sounds of the game's menus. Those of
  a stage's pause screen can't be used: their file isn't loaded in a cutscene.

emit.py calls add_hooks on every title it writes. Any other game has no such functions, and
one whose functions don't look as expected (another version) is left alone. It is per-game
code, which the project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_cutscene_menu.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* cutscene_menu */"
DECLARATIONS = f"{MARK} void cutscene_menu_script(uint32_t text, uint32_t name); int cutscene_menu_ask(uint32_t number);"
SOUNDS = {1004: "f_80350414", 1005: "f_80350440", 1006: "f_8035034c", 1007: "f_803503b0"}  # Open, move, choose, go back.

CHECK_SKIP = " if (1) { cpu.lr = 0x80338f44u; f_8033728c(); }"
# r31 is the game's manager of these scenes, and 0x80338f4c the function's end. Its caller
# hands r3 to the script as a whole number.
ASK = (f"{MARK} if (cpu.r[4] >= 1000u && cpu.r[4] < 1014u) {{ uint32_t ask = cpu.r[4]; int answer = 0; "
       "if (ask == 1001u) { cpu.r[3] = cpu.r[31]; f_80337400(); answer = !cpu.r[3]; } "
       + " ".join(f"else if (ask == {number}u) {name}();" for number, name in SOUNDS.items())
       + " else answer = cutscene_menu_ask(ask); "
       "cpu.r[3] = (uint32_t)answer; goto L_80338f4c; }")
# (function, text, the hook, whether it goes before the text).
HOOKS = [
    ("f_80275734", "", f"{MARK} cutscene_menu_script(cpu.r[5], cpu.r[6]);", False),
    ("f_80338f00", CHECK_SKIP, ASK, True),
]
NEEDED = ["f_80337400", *SOUNDS.values()]


def without_hooks(text):
    """The generated code as it was before this script changed it."""
    return "".join(line for line in text.splitlines(keepends=True) if not line.startswith(MARK))


def add_hooks(folder):
    """Adds the calls to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    texts = {}
    if any(not any(f"void {name}(void) {{" in text for text in before.values()) for name in NEEDED):
        return None
    for name, place, hook, first in HOOKS:
        found = [path for path, text in before.items() if f"void {name}(void) {{" in text]
        if len(found) != 1:
            return None
        text = texts.get(found[0]) or without_hooks(before[found[0]])
        start = text.index(f"void {name}(void) {{")
        end = text.index("\n}\n", start)
        body = text[start:end]
        place = place or body[:body.index("\n")]
        if body.count(place) != 1 or (first and "L_80338f4c:;" not in body):
            return None
        body = body.replace(place, f"{hook}\n{place}" if first else f"{place}\n{hook}")
        texts[found[0]] = text[:start] + body + text[end:]
    include = '#include "functions.h"\n'
    if any(include not in text for text in texts.values()):
        return None
    for path, text in texts.items():
        text = text.replace(include, include + DECLARATIONS + "\n", 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in texts)) + ": cutscenes have a pause menu"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the cutscenes' functions aren't there, or don't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
