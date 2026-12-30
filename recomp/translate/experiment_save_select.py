"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the port's own file select over the game's
(recomp/runtime/save_select.c), which says of each game whether it is played with the modern
Sonic or the original one.

The game's file select is left whole. Its code is at 0x80372570 to 0x8037f400:

- f_80373bcc runs each frame of it, by the state at 256 of its object. The console reads there
  what the screen is at, and moves its cursor when the mouse is on something. What each game holds
  comes from the game's own functions: lives (f_802abb0c), medals of the sun (f_802abae0)
  and of the moon (f_802abab4), out of so many in all (f_8033b6e0 and f_8033b6b8). The sounds are the
  screen's own: moving (f_80350440) and accepting (f_8035034c).
- f_80372e64 draws it. While the console's own is shown, nothing is drawn there. The background,
  the title and the line of buttons are other layouts and stay.

- f_803aa538 opens a notice, by its number: the two that only stop a copy are left out.

With "selector_partidas = original" in the settings' file, both do what they always did.

emit.py calls add_hooks on every title it writes; any other game, or one whose functions
don't look as expected, is left alone.

By hand, on a build written before: python recomp/translate/experiment_save_select.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* save_select */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = (f"{MARK} int save_select_frame(uint32_t menu); void save_select_data(int slot, int lives, int suns, int moons); "
                "void save_select_totals(int suns, int moons); int save_select_sound(void); int save_select_hides(void); int save_select_quiet(uint32_t notice);\n")

# (function, the text the hook goes after, the hook). The text must be in the function once.
HOOKS = (
    ("f_80373bcc", "cpu.r[31] = cpu.r[3] | cpu.r[3];\n",
     f"{MARK} if (save_select_frame(cpu.r[31])) {{ uint32_t saves = rd32(cpu.r[13] + -6088); for (uint32_t i = 0; i < 6; i++) {{ "
     "if (rd8(saves + i * 21664 + 32) == 4) continue; "
     "cpu.r[3] = saves; cpu.r[4] = i; f_802abb0c(); int lives = (int)(cpu.r[3] & 0xffffu); cpu.r[3] = saves; cpu.r[4] = i; f_802abae0(); int suns = (int)(cpu.r[3] & 0xffu); "
     "cpu.r[3] = saves; cpu.r[4] = i; f_802abab4(); save_select_data((int)i, lives, suns, (int)(cpu.r[3] & 0xffu)); } "
     "f_8033b318(); f_8033b6e0(); int all = (int)(cpu.r[3] & 0xffu); f_8033b318(); f_8033b6b8(); save_select_totals(all, (int)(cpu.r[3] & 0xffu)); }\n"
     f"{MARK} switch (save_select_sound()) {{ case 1: cpu.r[3] = cpu.r[31]; f_80350440(); break; case 2: cpu.r[3] = cpu.r[31]; f_8035034c(); break; }}\n"),
    ("f_80372e64", "cpu.cr[0] = cr_compare((int32_t)cpu.r[29], 0);\n if (!cr_bit(2)) { goto L_8037325c; }\n",
     f"{MARK} if (save_select_hides()) goto L_8037325c;\n"),
    # Opens one of the game's notices: left out, it counts as read, and the screen goes on by itself.
    ("f_803aa538", "cpu.r[31] = cpu.r[5] | cpu.r[5];\n",
     f"{MARK} if (save_select_quiet(cpu.r[5])) {{ goto L_803aa9e0; }}\n"),
)


def without_hooks(text):
    return "".join(line for line in text.splitlines(True) if not line.startswith(MARK))


def add_hooks(folder):
    """Changes the functions in a folder of generated code. Returns what it did, or None when
    they aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    after = {}
    for name, line, hook in HOOKS:
        start = f"\nvoid {name}(void) {{"
        found = [path for path, text in before.items() if start in text]
        if len(found) != 1 or INCLUDE not in before[found[0]]:
            return None
        path = found[0]
        if path not in after:
            after[path] = without_hooks(before[path]).replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
        text = after[path]
        begin = text.index(start)
        end = text.index("\n}\n", begin)
        if text[begin:end].count(line) != 1:
            return None
        at = text.index(line, begin) + len(line)
        after[path] = text[:at] + hook + text[at:]
    for path, text in after.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in after)) + ": the port's own file select"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "experiment_save_select: the file select's functions were not found as expected; nothing changed")


if __name__ == "__main__":
    main()
