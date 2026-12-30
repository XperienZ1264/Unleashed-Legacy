"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: "360test", the Werehog who moves and fights as the
Xbox 360's.

f_801b2600 is the step in time of the Werehog's model, a Havok one: it moves its movement on and
works out how each bone is turned, in Havok's pose at +48. Right after, and before anything reads
that, werehog_360_pose, in recomp/runtime/werehog_360.c, writes the Xbox 360's over it, when that
style is chosen. (The list at +28 is only filled from it as he is drawn.)

f_801b4a60 draws the model: the place in the world and the camera go to werehog_360_drawn there, for
the trails of his blows.

By hand, on a build written before: python recomp/translate/experiment_werehog_360.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* werehog_360 */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = f"{MARK} void werehog_360_pose(uint32_t); void werehog_360_drawn(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);\n"
# Function, the place in it, and what goes there: after a label, before a call.
HOOKS = [
    ("void f_801b2600(void) {", "L_801b28b8:;\n", "{place}{mark} werehog_360_pose(cpu.r[30]);\n"),
    ("void f_801b4a60(void) {", " if (1) { cpu.lr = 0x801b4be4u; f_804abf88(); }\n",
     "{mark} werehog_360_drawn(cpu.r[22], cpu.r[24], cpu.r[25], cpu.r[5], cpu.r[4]);\n{place}"),
]


def add_hooks(folder):
    """Adds the hooks to a folder of generated code. Returns what it did, or None when a function
    isn't there (another game) or doesn't look as expected."""
    texts, done = {}, []
    for path in sorted(Path(folder).glob("*.c")):
        text = path.read_text()
        if any(function in text for function, _, _ in HOOKS):
            texts[path] = text
    for function, place, hook in HOOKS:
        path = next((p for p, text in texts.items() if function in text), None)
        if not path or INCLUDE not in texts[path]:
            return None
        if path not in done:
            texts[path] = "".join(line for line in texts[path].splitlines(keepends=True) if not line.startswith(MARK))
            texts[path] = texts[path].replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
            done.append(path)
        text = texts[path]
        start = text.index(function)
        end = text.index("\n}\n", start)
        body = text[start:end]
        if body.count(place) != 1:
            return None
        texts[path] = text[:start] + body.replace(place, hook.replace("{place}", place).replace("{mark}", MARK)) + text[end:]
    for path in done:
        if texts[path] != path.read_text():  # A file left as it was isn't built again.
            path.write_text(texts[path])
    return ", ".join(path.name for path in done) + ": the Xbox 360's Werehog"


def main():
    print(add_hooks(sys.argv[1]) or "werehog 360: the function isn't there or doesn't look as expected; nothing changed")


if __name__ == "__main__":
    main()
