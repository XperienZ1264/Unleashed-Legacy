"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the Werehog's fights without their own music, when
the player turns it off in the options. The stage's goes on instead, as in UnleashedRecompiled.

f_80221294 starts a fight's music: it fades the stage's out and plays one of tracks 13 to 16
(bgm_stg_e_btl_a to d), or 17 (btl_boss) when its second argument is 1, for a stage's stronger
enemies. f_802214bc ends it and brings the stage's back. The music's object has at 400 whether
one is on, and with none f_802214bc does nothing, so a fight's end needs no change. Only the
common fights lose theirs. One that begins while the stronger enemies' is on ends that, as the
game would have changed it for a common one.

battle_music_off is in recomp/runtime/game_sound.c.

By hand, on a build written before: python recomp/translate/experiment_battle_music.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* battle_music */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = f"{MARK} int battle_music_off(void);\n"
FUNCTION, PLACE = "void f_80221294(void) {", "cpu.r[31] = cpu.r[3] | cpu.r[3];\n"
HOOK = f"{MARK} if (!cpu.r[4] && battle_music_off()) {{ f_802214bc(); goto L_802214a0; }}\n"


def without_hooks(text):
    """The generated code as it was before this script changed it."""
    return "".join(line for line in text.splitlines(keepends=True) if not line.startswith(MARK))


def add_hooks(folder):
    """Adds the hook to a folder of generated code. Returns what it did, or None when the
    function isn't there (another game) or doesn't look as expected."""
    found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if FUNCTION in (text := path.read_text())]
    if len(found) != 1:
        return None
    path, before = found[0]
    text = without_hooks(before)
    start = text.index(FUNCTION)
    end = text.index("\n}\n", start)
    body = text[start:end]
    if body.count(PLACE) != 1 or "\nL_802214a0:" not in body or INCLUDE not in text:
        return None
    text = text[:start] + body.replace(PLACE, PLACE + HOOK) + text[end:]
    text = text.replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
    if text != before:  # A file left as it was isn't built again.
        path.write_text(text)
    return f"{path.name}: the Werehog's fights without their music, when turned off"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "battle music: the function isn't there or doesn't look as expected; nothing changed")


if __name__ == "__main__":
    main()
