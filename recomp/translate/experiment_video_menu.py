"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the game's options screen with the console's own
menu in it, of four tabs (recomp/runtime/options_menu.c).

The options screen's code is at 0x80354860 to 0x80359210. The game still opens and closes it,
with its background, title and music. The changes to the title:

- f_801d8e60 reads a layout of the game's screens: when it's the options screen's, its list of
  categories is left out before the game makes its own objects from it.
- f_80357f20 runs each frame the screen is open, and gives the controller to its list, a panel
  or a question by the options object's word at 464. Once the screen has opened (f_80356fbc)
  the console's menu takes the list's turn, and says what the title is to do:
  - leave, as B on the list does (f_80355960), which saves;
  - make the menus' sounds: moving (f_80355724), accepting (f_803556c0) and going back (f_8035565c);
  - change the language (f_803588cc), the sound's channels (f_80358a78) or vibration (f_80358b34),
    which the game's panels do by the row their cursor is on, at the options object plus 460.
- f_803da84c is the world map's globe taking buttons: A, B, LB and RB, and f_803db128 the
  same with the list of a country's places open. The same menu opens there with Start, and
  f_80320170, which runs each frame of the map, does what it asks. The changes are made by the
  settings' own functions (f_80371634 language, f_8037167c and f_802228a4 channels, f_80371694
  vibration), as the panels' need the options screen; its sounds don't.
  - The list of the texts' files (f_80042004) is only made at the title, so the console makes it
    again for a language chosen here (game_texts_language).
  - Leaving saves as the title does: f_802ab8fc puts the settings (seven bytes, f_803713c8) in
    the save's memory (f_802ab884) and f_803d0f98 writes system.sav, its result at -5072(r13),
    -120 while it's at it. Not when they are the same, or the player goes without saving
    (f_80008468 of 20), as f_803cf648 has it.
- f_80322570 writes the world map's line of buttons, a letter for each picture of its font. Two
  more follow for the PlayStation 2's and the Classic Controller's: Start, U or b, and E, a word
  that no line has, where recomp/runtime/pad_icons.c paints the one for the options.
- f_80331b0c is how many subtitles a cutscene has (GetSubtitleNum to its script), and with the
  menu's option off it has none. f_80396bd4 goes through them for the other player of films,
  each shown and taken away in its time, if the byte at 24 says there are any.

emit.py calls add_hooks on every title it writes. Any other game has no such functions, and
one whose functions don't look as expected (another version) is left alone. It is per-game
code, which the project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_video_menu.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* video_menu */"
DECLARATIONS = f"{MARK} void options_menu_layout(uint32_t project); int options_menu_on(void); int options_menu_ask(void); void game_sound_again(uint32_t sounds, uint32_t number); int options_menu_subtitles(void); int options_menu_map_ask(int busy); int options_menu_map_start(void); int options_menu_map_line(void); void options_menu_map_lined(void); void game_texts_language(uint32_t at, int language);"


def map_line(letters):
    """Writes a line of buttons of the world map in place of the game's, from the stack: it is copied."""
    return (f"{MARK} options_menu_map_lined(); if (options_menu_on()) {{ static const char line[] = \"{letters}\"; uint32_t under = cpu.r[1]; "
            "cpu.r[1] -= 32; wr32(cpu.r[1], under); for (uint32_t i = 0; i < sizeof line; i++) wr8(cpu.r[1] + 12 + i, (uint8_t)line[i]); "
            "cpu.r[6] = cpu.r[1] + 12; f_8015e5ac(); cpu.r[1] = under; goto L_80322648; }")


# Before one of the menu's three sounds (moving, accepting, going back): what's left of the last one ends (game_sound.c).
AGAIN = ("if (ask >= 2 && ask <= 4) { f_80008670(); f_8002ab98(); "
         "game_sound_again(cpu.r[3], ask == 2 ? 0xa9040900u : ask == 3 ? 0xa9040100u : 0xa9040300u); }")

# (function, text the hook goes after, the hook). The text must be in the function once.
HOOKS = [
    ("f_801d8e60", "{ cpu.lr = 0x801d8eb8u; f_801d9078(); }\ncpu.r[0] = rd32((cpu.r[3] + 12));", f"{MARK} options_menu_layout(cpu.r[3]);"),
    ("f_80357f20", "cpu.r[0] = rd32((cpu.r[31] + 464));",
     f"{MARK} if (!cpu.r[0] && options_menu_on()) {{ uint32_t row = rd32(cpu.r[31] + 460); for (int ask; (ask = options_menu_ask()) != 0;) {{ "
     f"wr32(cpu.r[31] + 460, (uint32_t)ask & 15); {AGAIN} cpu.r[3] = cpu.r[31]; "
     "switch (ask) { case 1: f_80355960(); break; case 2: f_80355724(); break; case 3: f_803556c0(); break; case 4: f_8035565c(); break; "
     "default: if (ask >> 4 == 1) f_803588cc(); else if (ask >> 4 == 2) f_80358a78(); else if (ask >> 4 == 3) f_80358b34(); } } "
     "wr32(cpu.r[31] + 460, row); goto L_80357f8c; }"),
    ("f_80320170", "cpu.r[30] = cpu.r[3] | cpu.r[3];",
     f"{MARK} f_80042004(); uint32_t files = cpu.r[3]; f_803713c8(); f_80371610(); game_texts_language(files, (int32_t)cpu.r[3]); "
     "uint32_t saver = rd32(cpu.r[13] + -5072); int busy = (int32_t)rd32(saver) == -120; "
     "for (int ask; (ask = options_menu_map_ask(busy)) != 0;) { int row = ask & 15; if (ask == 1) { "
     "cpu.r[3] = rd32(cpu.r[13] + -6088); f_802ab884(); uint32_t saved = cpu.r[3] + 4; f_803713c8(); uint32_t now = cpu.r[3]; int same = 1; "
     "for (uint32_t i = 0; i < 7; i++) same &= rd8(saved + i) == rd8(now + i); "
     "cpu.r[3] = cpu.r[13] + -7988; f_800084b0(); cpu.r[4] = 20; f_80008468(); "
     "if (!same && cpu.r[3]) { cpu.r[3] = rd32(cpu.r[13] + -6088); f_802ab8fc(); cpu.r[3] = saver; f_803d0f98(); } } "
     f"{AGAIN} "
     "switch (ask) { case 1: case 4: f_8035565c(); break; case 2: f_80355724(); break; case 3: f_803556c0(); break; default: f_803713c8(); "
     "if (ask >> 4 == 1) { static const uint8_t language[6] = {0, 1, 3, 4, 6, 5}; cpu.r[4] = language[row % 6]; f_80371634(); } "
     "else if (ask >> 4 == 2) { cpu.r[4] = (uint32_t)row; f_8037167c(); f_80008670(); cpu.r[4] = row == 2 ? 2 : !row; f_802228a4(); } "
     "else if (ask >> 4 == 3) { cpu.r[4] = !row; f_80371694(); } } } if (options_menu_map_line()) { cpu.r[3] = cpu.r[30]; f_80322570(); } cpu.r[3] = cpu.r[30]; cpu.r[4] = 0x806c0000u;"),
    ("f_803da84c", "cpu.r[29] = cpu.r[3] | cpu.r[3];",
     f"{MARK} if (options_menu_map_start()) {{ f_803556c0(); goto L_803dace8; }}"),
    ("f_803db128", "cpu.r[28] = cpu.r[3] | cpu.r[3];", f"{MARK} if (options_menu_map_start()) f_803556c0();"),
    ("f_80322570", "cpu.r[6] = cpu.r[6] + (uint32_t)(1322);", map_line("fjVCQARBUE")),
    ("f_80322570", "cpu.r[6] = cpu.r[6] + (uint32_t)(1331);", map_line("gjcCXAYBbE")),
    ("f_80331b0c", "cpu.r[3] = rd16((cpu.r[3] + 2064));", f"{MARK} if (!options_menu_subtitles()) cpu.r[3] = 0;"),
    ("f_80396bd4", "cpu.r[0] = rd8((cpu.r[31] + 24));", f"{MARK} if (!options_menu_subtitles()) cpu.r[0] = 0;"),
]


def without_hooks(text):
    """The generated code as it was before this script changed it."""
    text = text.replace(f"{MARK} 4u", "2u")  # An earlier menu's, in the game's own panels.
    return "".join(line for line in text.splitlines(keepends=True) if not line.startswith(MARK))


def function_body(text, name):
    start = text.index(f"void {name}(void) {{")
    return start, text.index("\n}\n", start)


def add_hooks(folder):
    """Adds the calls to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    files = {}
    for name in sorted({change[0] for change in HOOKS}):
        found = [path for path in sorted(Path(folder).glob("*.c")) if f"void {name}(void) {{" in path.read_text()]
        if len(found) != 1:
            return None
        files[name] = found[0]
    # An earlier version of this script changed more functions, some in other files.
    marked = {path for path in Path(folder).glob("*.c") if MARK in path.read_text()}
    before = {path: path.read_text() for path in set(files.values()) | marked}
    texts = {path: without_hooks(text) for path, text in before.items()}
    for name, after, hook in HOOKS:
        path = files[name]
        text = texts[path]
        start, end = function_body(text, name)
        body = text[start:end]
        if body.count(after) != 1:
            return None
        texts[path] = text[:start] + body.replace(after, after + "\n" + hook, 1) + text[end:]
    for path, text in texts.items():
        include = '#include "functions.h"\n'
        if include not in text:
            return None
        if path in files.values():
            text = text.replace(include, include + DECLARATIONS + "\n", 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in texts)) + ": the options screen has the video menu"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the options screen's functions aren't there, or don't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
