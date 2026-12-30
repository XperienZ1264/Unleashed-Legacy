"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: three more of the game's screens in a modern game.

After a mission is failed the game asks whether to try it again. Its object keeps running, unseen, and
the port draws the two answers (recomp/runtime/pause_menu.c): 0x8029bf58 runs it each frame, and
0x8029bfd0 what comes before.

While something loads the game shows a small globe between two arcs, with the word at the top
(0x80361aa4 draws them). They are hidden, and the port draws its own (recomp/runtime/loading_screen.c). Hidden, their animations still run, which the game waits for.

In a new game each stage ends with a question, whether to go on playing (MNextStageSelect,
0x803ad760). It is answered with a yes before anything of it is loaded: the same two marks its own yes
leaves once its animation ends.

A game played as it was, with the original Sonic, has all three as they were.

emit.py calls add_hooks on every title it writes. A game without these functions, or where they
don't look as expected (another version), is left alone. It is per-game code, which the project's
rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_modern_screens.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* modern screens */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = (f"{MARK} int pause_menu_retry(uint32_t result, uint32_t pad, int night); int pause_menu_sound(void); void map_screens_unseen(int is); "
                "int video_settings_modern(void); int loading_screen_frame(int shown, int night); static int loading_hid;\n")
KEPT = "cpu.r[31] = cpu.r[3] | cpu.r[3];\n"


def each(layer, names, base, what):
    return " ".join(f"cpu.r[3] = {layer}; cpu.r[4] = 0x{base + name:08x}u; {what}" for name in names)


# The window, the two answers and the line under them. 0x8002a9c4 tells day from night.
RETRY = (f"{MARK} {{ cpu.r[3] = 0x80792828u; f_8002a9c4(); const int night = cpu.r[3] != 0; f_80008860(); f_8001f054(); "
         "if (pause_menu_retry(cpu.r[31], cpu.r[3], night)) { map_screens_unseen(1); "
         + each("cpu.r[31] + 472", (676, 689, 802), 0x8069FAF0, "f_8015d2ac();") +
         " if (pause_menu_sound()) { cpu.r[3] = cpu.r[31]; f_8029bb68(); cpu.r[3] = 0xa9030000u + 3840; cpu.r[4] = 0; f_800bf004(); } } cpu.r[3] = cpu.r[31]; }\n")
# The game first brings its title in, for three seconds. That is left out, but for its sound.
FAILED = (f"{MARK} if (video_settings_modern()) {{ " + each("cpu.r[31] + 472", (676, 689, 802), 0x8069FAF0, "f_8015d2ac();") + " "
          + each("cpu.r[31] + 396", (846,), 0x8069FAF0, "f_8015d2ac();") +
          " if (!rd32(cpu.r[31] + 112)) { wr32(cpu.r[31] + 112, 0xffffffffu); cpu.r[3] = 0xa9030000u + 7168; cpu.r[4] = 0; f_800bf004(); } "
          "cpu.r[3] = cpu.r[31]; f_802977fc(); goto L_8029c2b4; }\n")
# The globe, the word, the arcs and what is behind them. The game shows each again whenever it opens
# them, so for a game played as it was only the drawing that comes right after is to be put right.
# 0x10 of its flags is that the globe is there and 0x80 that it is open.
SCENES = (9, 22, 47, 159)
LAYER = "rd32(cpu.r[31] + 80) + 56"
LOADING = (f"{MARK} if (video_settings_modern()) {{ f_80360f44(); loading_screen_frame(rd8(rd32(cpu.r[31] + 80) + 4) & 0x90, cpu.r[3] != 0); loading_hid = 1; "
           + each(LAYER, SCENES, 0x806BF0D0, "f_8015d2ac();") +
           f" }} else if (loading_hid) {{ loading_hid = 0; if (rd8(rd32(cpu.r[31] + 80) + 4) & 0x80) {{ {each(LAYER, SCENES[1:], 0x806BF0D0, 'f_8015d314();')} }} }}\n")
# Accepted (0x20) and over (0x80); 924 is where the function goes on from the next frame.
GOES_ON = (f"{MARK} if (video_settings_modern()) {{ const uint32_t asks = rd32(cpu.r[30] + 4); wr8(asks + 288, rd8(asks + 288) | 0xa0); "
           "wr16(cpu.r[31], 924); cpu.r[3] = 0; goto L_803ad9e0; }\n")

# A function, the line in it that the hook goes with, the hook, and whether it goes before the line.
HOOKS = (
    ("f_8029bfd0", "L_8029c234:;\n", FAILED, False),
    ("f_8029bf58", KEPT, RETRY, False),
    ("f_8029bf58", "L_8029bfbc:;\n", f"{MARK} map_screens_unseen(0);\n", False),
    ("f_80361aa4", " if (1) { cpu.lr = 0x80361ad8u; f_8015de34(); }\n", LOADING, True),
    ("f_803ad760", " if (1) { cpu.lr = 0x803ad82cu; f_803713c8(); }\n", GOES_ON, True),
)


def add_hooks(folder):
    """Adds the lines to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    after = {}
    for name, line, hook, first in HOOKS:
        start = f"\nvoid {name}(void) {{"
        found = [path for path, text in before.items() if start in text]
        if len(found) != 1 or INCLUDE not in before[found[0]]:
            return None
        path = found[0]
        if path not in after:
            text = "".join(line for line in before[path].splitlines(True) if not line.startswith(MARK))
            after[path] = text.replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
        text = after[path]
        begin = text.index(start)
        end = text.index("\n}\n", begin)
        if text[begin:end].count(line) != 1:
            return None
        after[path] = text[:begin] + text[begin:end].replace(line, hook + line if first else line + hook) + text[end:]
    for path, text in after.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in after)) + ": the port's own screens after a failed mission and while loading"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the screens' functions aren't there, or don't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
