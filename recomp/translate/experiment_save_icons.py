"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the player's own icons for a game's data, in
place of the Miis and the game's four icons.

How the game does it (measured, see Documentation/RSVE8P_ICONOS_DE_PARTIDA.md):
- f_8037db00 makes the list the file select offers, 8 bytes each at menu+332: a kind (0 a
  Mii of the console, 1 a Mii of a remote, 2 one of the game's icons) and a number. It puts
  every Mii first (their count at menu+296), then the four icons, the whole count at
  menu+300, and fills the rest up to 110 with empty ones (kind 4).
- f_8037c9e0 shows ten of them, five a page (the menu's slot k: its kind at menu+1324+24k,
  its number at menu+1328+24k). A Mii's face is painted into a 128 by 128 RGB5A3 picture
  the game makes for that slot (kept at menu+1636+4k) and tied to the slot's texture (its
  description at slot*64 in the list at menu+1604); an icon is the texture default_icon_0N
  of the file select's archive.
- f_8037328c checks each game's data when the file select opens: an icon past 4 becomes one
  of the four, with the warning that a Mii was deleted from the Mii Channel.
- f_8037c380 shows each game's data the same way (six of them, pictures kept at
  menu+1612+4k, descriptions at menu+1596), its kind and number from the data
  (f_803734c8, f_80373480).

What changes, when the icons' file is there (recomp/runtime/save_icons.c):
- the list is the file's icons only, in the file's order, and the check allows all of them;
- an icon, in either place, is painted into its own picture, as a Mii is, by the console,
  which draws it from the file's larger picture when the game draws that one;
- the file select's texts that speak of Miis speak of icons only (save_icons_texts, when
  f_80372974 sees save_main.one loaded, the archive at menu+3116+4).
- the console's Miis, still read as the file select opens, are checked at once (f_8066a15c).
A game's data keeps the icon's number, as before; the game's own four icons were 0 to 3.

emit.py calls add_hooks on every title it writes. Any other game has none of these
functions, and one whose functions don't look as expected (another version) is left alone.
It is per-game code, which the project's rules keep out of the console: an experiment on
its own branch.

By hand, on a build written before: python recomp/translate/experiment_save_icons.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* save_icons */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = (f"{MARK} int save_icons_count(void); int save_icons_at(int place); "
                "void save_icons_paint(uint32_t address, int number); void save_icons_texts(uint32_t archive);\n")

# Put once, at the top of the file with the menu's functions.
CODE = MARK + r"""
/* An icon painted into a slot's own picture (its pointer kept at `keep`), tied to the slot's
   texture as f_8037c9e0 ties a Mii's: 128 by 128, RGB5A3. Only volatile registers change. */
static void save_icons_slot(uint32_t keep, uint32_t description, uint32_t number) {
  cpu.r[3] = 128; cpu.r[4] = 128; cpu.r[5] = 5; cpu.r[6] = 0; cpu.r[7] = 0; f_8041243c();
  uint32_t bytes = cpu.r[3];
  if (rd32(keep)) { cpu.r[3] = rd32(keep); f_8000fd3c(); wr32(keep, 0); }
  cpu.r[3] = bytes; cpu.r[4] = 0; cpu.r[5] = 0; cpu.r[6] = 0; f_8000fbc4();
  uint32_t picture = cpu.r[3];
  wr32(keep, picture);
  if (!picture) return;
  save_icons_paint(picture, (int)number);
  wr32(description + 8, 5); wr16(description + 12, 128); wr16(description + 14, 128);
  cpu.r[3] = description; cpu.r[4] = picture; cpu.r[5] = 1; cpu.r[6] = 1; cpu.r[7] = 0; cpu.r[8] = 0; cpu.r[9] = 0;
  f_804b038c();
}
""" + MARK + " /* end */\n"

# (function, the line to put the hook after, the hook, whether the shared code goes in its file)
HOOKS = (
    # The list: the file's icons, no Miis.
    ("f_8037db00", "cpu.r[31] = (uint32_t)(0);\ncpu.r[29] = (uint32_t)(0);\n",
     f"{MARK} if (save_icons_count()) {{ int n = save_icons_count(); for (int k = 0; k < n; k++) {{ "
     "wr8(cpu.r[30] + 332 + 8 * k, 2); wr32(cpu.r[30] + 336 + 8 * k, (uint32_t)save_icons_at(k)); } "
     "wr32(cpu.r[30] + 296, 0); wr32(cpu.r[30] + 300, (uint32_t)n); cpu.r[31] = (uint32_t)n; goto L_8037dc14; }\n", True),
    # A slot of the list showing an icon.
    ("f_8037c9e0", "L_8037cd48:;",
     f"\n{MARK} if (save_icons_count()) {{ uint32_t k = cpu.r[28] & 0xffffu; save_icons_slot(cpu.r[26] + 1636 + 4 * k, "
     "rd32(rd32(cpu.r[30]) + 4) + k * 64, rd32(cpu.r[26] + 1328 + 24 * k)); goto L_8037ced4; }", False),
    # A game's data showing an icon.
    ("f_8037c380", "L_8037c6fc:;",
     f"\n{MARK} if (save_icons_count()) {{ uint32_t k = cpu.r[28] & 0xffffu; cpu.r[3] = rd32(cpu.r[13] + -6088); cpu.r[4] = k; "
     "f_80373480(); save_icons_slot(cpu.r[26] + 1612 + 4 * k, rd32(rd32(cpu.r[30]) + 4) + k * 64, cpu.r[3]); goto L_8037c860; }", False),
    # The check of each game's icon when the file select opens: the game's own allow 0 to 4
    # and any other becomes one of 0 to 3, with a warning that a Mii was deleted.
    ("f_8037328c", "cpu.cr[0] = cr_compare_unsigned(cpu.r[3], 4u);",
     f"\n{MARK} if (save_icons_count()) cpu.cr[0] = cr_compare_unsigned(cpu.r[3], (uint32_t)save_icons_count() - 1);", False),
    # The texts, once save_main.one is loaded.
    ("f_80372974", "if (1) { cpu.lr = 0x803729b0u; f_80040ec0(); }",
     f"\n{MARK} if (cpu.r[3]) {{ uint32_t loaded = cpu.r[3]; save_icons_texts(rd32(cpu.r[31] + 3116 + 4)); cpu.r[3] = loaded; }}", False),
    # The Miis' file is checked 5120 bytes at a time, one time every 19 ms, and the game stands still until it is
    # done: half a second the first time the file select opens. The whole of it takes a PC some milliseconds.
    ("f_8066a15c", "cpu.cr[0] = cr_compare_unsigned(cpu.r[8], 5120u);", f"\n{MARK} cpu.cr[0] = cr_compare_unsigned(cpu.r[8], ~0u);", False),
)


def strip(text):
    """The text without anything this script added before."""
    if MARK + "\n" in text:
        begin = text.index(MARK + "\n")
        text = text[:begin] + text[text.index(MARK + " /* end */\n", begin) + len(MARK + " /* end */\n"):]
    return "".join(line for line in text.splitlines(True) if not line.startswith(MARK))


def add_hooks(folder):
    """Changes the functions in a folder of generated code. Returns what it did, or None when
    they aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    after = {}
    for name, line, hook, shared in HOOKS:
        start = f"\nvoid {name}(void) {{"
        found = [path for path, text in before.items() if start in text]
        if len(found) != 1 or INCLUDE not in before[found[0]]:
            return None
        path = found[0]
        if path not in after:
            after[path] = strip(before[path]).replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
        text = after[path]
        begin = text.index(start)
        end = text.index("\n}\n", begin)
        if text[begin:end].count(line) != 1:
            return None
        at = text.index(line, begin) + len(line)
        text = text[:at] + hook + text[at:]
        if shared:  # After the declarations, before any function that calls it.
            top = text.index(DECLARATIONS) + len(DECLARATIONS)
            text = text[:top] + CODE + text[top:]
        after[path] = text
    for path, text in after.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in after)) + ": the player's own icons for a game's data"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "experiment_save_icons: the file select's functions were not found as expected; nothing changed")


if __name__ == "__main__":
    main()
