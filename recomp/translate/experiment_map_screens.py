"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the port's own screens over the world map
(recomp/runtime/map_screens.c): a country's stages, the overall status and the extras. Only a
modern game has them; with the original one everything here does nothing.

The game's own screens are left whole and go on running underneath. The map's object has a state,
and each state a function that runs every frame:

- f_8031aca0 is the map with its pages (the extras and the overall status),
- f_8031ae04 waits for the list of stages to open, or to close,
- f_8031d11c is that list in use,
- f_8031e0c0 waits for what was accepted to flash, and f_8031e0e0 starts that stage.

At the start of each the console notes what there is to show, and changes what the game is about
to read of the pad, which f_8001f054 gives: up and down are the console's own there. The sounds
are the screen's own: moving (f_80350440), another country (f_80350414) and accepting (f_8035034c).

A stage is started by going to the state that does it, from the list as from the overall status, once
f_8031ee2c has listed what its country has. The globe has to go too: its object has a function of its own for what it is doing, run by
f_803d3240, and the one for a list open (f_803dbb28) goes when it is at step 10. The stage itself is
loaded by the script of the country, which the game runs once it is told the country (step 1) and that
a list is open (93), so from the overall status that comes first. The game's own list and its box about a mission are
never gone through.

Going back from the map, f_803dbf38 asks whether to go to the title screen, step by step: its window
is left running unseen, and which of its two answers is chosen is written in the globe's object.

Going back from the list, the game waits for it to go, which f_8015d314 would show again, and the
globe (f_803d7e9c) and then the panel of the country (f_803d8b20) bring in what they have piece by
piece, each with a sound (f_803d4d04): 3.4 seconds. Here each layer the game waits for (f_8015ce3c) is taken
to its last frame at once, so it is still left as it has to be.

The extras are only accepted once their entry has been lit, which f_80322210 does for the one chosen,
when nothing else is moving (f_803221f4).

A stage's pause menu (recomp/runtime/pause_menu.c) is the game's own too, run by f_803018a4 each frame and
closed by f_80300cd8.

The gallery (recomp/runtime/gallery_screen.c) is a task of its own, f_803a8664, which goes round once a frame;
f_8039d7ec goes to another of its kinds.

emit.py calls add_hooks on every title it writes; any other game, or one whose functions
don't look as expected, is left alone.

By hand, on a build written before: python recomp/translate/experiment_map_screens.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* map_screens */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = (f"{MARK} void map_screens_frame(uint32_t map, uint32_t pad, int doing); int map_screens_sound(void); int map_screens_tells(int done); "
                "int map_screens_starts(uint32_t map); int map_screens_places(uint32_t map); int map_screens_closes(void); int map_screens_away(int set); int map_screens_hurries(void); int pause_menu_hurries(void); void map_screens_globe(uint32_t globe); void map_screens_asks(uint32_t globe, uint32_t pad); void map_screens_layer(uint32_t layer); void map_screens_quickens(void); void map_screens_unseen(int is); void map_screens_steps(int is); void pause_menu_frame(uint32_t menu, uint32_t pad, int about); int pause_menu_sound(void); int gallery_screen_frame(uint32_t gallery, uint32_t pad, uint32_t small_data); void pause_menu_closes(void);\n")
SOUNDS = ("switch (map_screens_sound()) { case 1: cpu.r[3] = cpu.r[31]; f_80350440(); break; case 2: cpu.r[3] = cpu.r[31]; f_80350414(); break; "
          "case 3: cpu.r[3] = cpu.r[31]; f_8035034c(); break; case 4: cpu.r[3] = cpu.r[31]; f_803503b0(); break; }")
STARTS = ("if (map_screens_starts(cpu.r[31])) { cpu.r[3] = cpu.r[31]; f_8031ee2c(); if (map_screens_places(cpu.r[31])) { f_802beff0(); cpu.r[4] = 93; f_802bf47c(); } }")
PAGES, LIST_OPENS, LIST, LEAVES = 0, 1, 2, 3  # As in map_screens.h.


def frame(doing):
    return f"{MARK} f_80008860(); f_8001f054(); map_screens_frame(cpu.r[31], cpu.r[3], {doing}); {SOUNDS} {STARTS}\n"


# Lights the entry chosen. One it thinks lit already has to be put out first, as when another is chosen.
LIGHTS = (f"{MARK} int lights = map_screens_tells(0); if (lights) {{ cpu.r[3] = cpu.r[31]; f_803221f4(); if (!cpu.r[3]) {{ map_screens_tells(1); "
          "uint32_t mine = rd32(cpu.r[31] + 3676); if (lights == 2) { wr32(cpu.r[31] + 3676, (mine + 1) % 4); cpu.r[3] = cpu.r[31]; f_80322210(); wr32(cpu.r[31] + 3676, mine); } "
          "cpu.r[3] = cpu.r[31]; f_80322210(); } }\n")

# The notice's own sounds are made with the globe's object: moving is its number 5.
ASKS = f"{MARK} f_80008860(); f_8001f054(); map_screens_asks(cpu.r[26], cpu.r[3]); if (map_screens_sound() == 1) {{ cpu.r[3] = cpu.r[26]; cpu.r[4] = 5; cpu.r[5] = 0; f_803d4d04(); }}\n"
NO_SOUNDS = f"{MARK} if (map_screens_hurries()) wr32(cpu.r[28] + 1660, 0);\n"  # How many are left to make.
# The pause menu's: whether it is night, its third entry (the string is that layer's name), whether there is only the first,
# whether that third goes to the world map, whether there is nothing to lose, and whether it is open. The bits are pause_menu.h's.
PAUSES = (f"{MARK} f_8001f1d0(); cpu.r[4] = cpu.r[5] = 0; f_80128090(); int about = cpu.r[3] != 0; cpu.r[3] = rd32(cpu.r[31] + 3540); cpu.r[4] = 0x806b459cu; f_8015d42c(); about |= cpu.r[3] ? 2 : 0; "
          "cpu.r[3] = cpu.r[31]; f_802f63ac(); about |= cpu.r[3] ? 4 : 0; f_802beff0(); cpu.r[4] = 3; f_802c2b98(); about |= cpu.r[3] == 2 ? 8 : 0; cpu.r[3] = 0x80792828u; f_8004cc54(); about |= cpu.r[3] ? 16 : 0; cpu.r[3] = cpu.r[31]; f_803008cc(); about |= cpu.r[3] ? 32 : 0; "
          "f_80008860(); f_8001f054(); pause_menu_frame(cpu.r[31], cpu.r[3], about); if (pause_menu_sound()) { cpu.r[3] = cpu.r[31]; f_803501f8(); } cpu.r[3] = cpu.r[31]; }\n").replace("f_8001f1d0();", "{ f_8001f1d0();", 1)
# What the pause menu waits for, which the port's own doesn't show: an entry's or answer's animation of being chosen, which only
# has to have begun, and the question's of coming in.
PAUSE_CHOSEN = f"{MARK} if (pause_menu_hurries()) f_8015cecc(); else\n"
PAUSE_OPEN = f"{MARK} if (pause_menu_hurries()) cpu.r[3] = 1;\n"
# The gallery's, at the start of each of its frames: the kind to go to, and the sound of moving are its own.
GALLERY = (f"{MARK} {{ f_80008860(); f_8001f054(); int does = gallery_screen_frame(rd32(cpu.r[30] + 4), cpu.r[3], cpu.r[13]); "
           "if (does & 15) { cpu.r[3] = rd32(cpu.r[30] + 4); f_803a7420(); } "
           "if (does >> 4) { cpu.r[3] = rd32(cpu.r[30] + 4); cpu.r[4] = (does >> 4) - 1; cpu.r[5] = 0; f_8039d7ec(); } }\n")
# The title screen's flash of what is chosen ("decide"), and its way to the dark ("open_bk_out"): the game asks
# each frame whether the first is over, whichever is playing, so first it is asked which that is.
QUICK_FLASH = (f"{MARK} {{ uint32_t layers = cpu.r[3], name = cpu.r[4], plays = cpu.r[5]; f_8015cecc(); if (cpu.r[3]) map_screens_quickens(); "
               "cpu.r[3] = layers; cpu.r[4] = name; cpu.r[5] = plays; }\n")
QUICK_DARK = f"{MARK} map_screens_quickens();\n"
QUICK_OPTIONS = f"{MARK} map_screens_quickens();\n"  # Coming in and going: its list of categories, which draws nothing.
KEPT_28 = "cpu.r[28] = cpu.r[3] | cpu.r[3];\n"
KEPT = "cpu.r[31] = cpu.r[3] | cpu.r[3];\n"
# (function, the text the hook goes after, the hook). The text must be in the function once, or
# with a number as many times as that says, and then the hook goes after each.
HOOKS = (
    ("f_8031aca0", KEPT, frame(PAGES) + LIGHTS +
     f"{MARK} cpu.r[3] = cpu.r[31];\n"),
    ("f_8031ae04", KEPT, f"{MARK} map_screens_frame(cpu.r[31], 0, {LIST_OPENS}); if (map_screens_closes()) {{ map_screens_away(1); cpu.r[3] = cpu.r[31]; f_8031af64(); map_screens_away(0); "
     "cpu.r[3] = cpu.r[31]; f_8031add8(); goto L_8031ae74; }\n"),
    ("f_8015d314", "cpu.r[4] = (uint32_t)(0);\n", f"{MARK} cpu.r[4] = (uint32_t)map_screens_away(-1);\n"),
    ("f_803d3240", KEPT, f"{MARK} map_screens_globe(cpu.r[31]);\n"),
    ("f_803dbf38", "cpu.r[26] = cpu.r[3] | cpu.r[3];\n", ASKS),
    ("f_803018a4", KEPT, PAUSES),
    ("f_80368eb0", "cpu.r[29] = cpu.r[3] | cpu.r[3];\n", f"{MARK} {{ f_8036756c(); int goes = cpu.r[3] != 0; cpu.r[3] = cpu.r[29]; f_80364d2c(); map_screens_steps(goes || !cpu.r[3]); cpu.r[3] = cpu.r[29]; }}\n"),
    ("f_80368eb0", "L_80368fcc:;\n", f"{MARK} map_screens_steps(0);\n"),
    ("f_80302e18", KEPT, f"{MARK} map_screens_unseen(pause_menu_hurries());\n"),
    ("f_80302e18", "L_80302e64:;\n", f"{MARK} map_screens_unseen(0);\n"),
    ("f_80300cd8", KEPT, f"{MARK} pause_menu_closes(); cpu.r[3] = cpu.r[31];\n"),
    ("f_8030173c", "cpu.r[5] = cpu.r[5] + (uint32_t)(176);\n", PAUSE_CHOSEN),
    ("f_80302ae0", "cpu.r[5] = cpu.r[5] + (uint32_t)(176);\n", PAUSE_CHOSEN),
    ("f_80302ae0", "f_8015ce3c(); }\n", PAUSE_OPEN),
    ("f_80302324", "f_8015ce3c(); }\n", PAUSE_OPEN),
    ("f_802fb264", "cpu.r[5] = cpu.r[5] + (uint32_t)(2345);\n", QUICK_FLASH),
    ("f_802fb264", "cpu.r[5] = cpu.r[1] + (uint32_t)(32);\n", QUICK_DARK),
    ("f_80355b8c", "f_80355c88(); }\n", QUICK_OPTIONS),
    ("f_803a8664", "L_803a8898:;\n", GALLERY),
    ("f_803d7e9c", KEPT_28, NO_SOUNDS),
    ("f_803d8b20", KEPT_28, NO_SOUNDS),
    ("f_8015ce3c", "f_8000a358(); }\n", f"{MARK} map_screens_layer(cpu.r[3]);\n"),
    ("f_803d4d04", "wr32s((cpu.r[1] + 20), cpu.r[0]);\n", f"{MARK} if (map_screens_hurries()) goto L_803d4e20;\n"),
    ("f_8031e0c0", "wr32s((cpu.r[1] + 20), cpu.r[0]);\n", f"{MARK} map_screens_frame(cpu.r[3], 0, {LEAVES});\n"),
    ("f_8031e0e0", "cpu.r[29] = cpu.r[3] | cpu.r[3];\n", f"{MARK} map_screens_frame(cpu.r[29], 0, {LEAVES});\n"),
    ("f_8031d11c", KEPT, frame(LIST) + f"{MARK} cpu.r[3] = cpu.r[31];\n"),
)


def without_hooks(text):
    return "".join(line for line in text.splitlines(True) if not line.startswith(MARK))


def add_hooks(folder):
    """Changes the functions in a folder of generated code. Returns what it did, or None when
    they aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    after = {}
    for name, line, hook, *times in HOOKS:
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
        if text[begin:end].count(line) != (times[0] if times else 1):
            return None
        after[path] = text[:begin] + text[begin:end].replace(line, line + hook) + text[end:]
    for path, text in after.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in after)) + ": the port's own screens over the map"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "experiment_map_screens: the map's functions were not found as expected; nothing changed")


if __name__ == "__main__":
    main()
