"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the mouse as the Wii Remote's pointer in the
menus, with the game still set to the Classic Controller (recomp/runtime/mouse_pointer.c).

0x803716ac reads the game's controller setting: 0 the remote and Nunchuk, 1 the Classic
Controller, 2 the GameCube's. About a hundred places ask. Most choose buttons' pictures, texts
or a menu's first choice, and stay as they are; those below are about the cursor, and get the
remote's answer when the console says so:

- LOADS: where a screen loads its cursor, or waits for it, shows it and puts it away. The
  answer is the remote's for as long as the game has a Classic Controller, so the cursor is
  there whenever the mouse is moved.
- AIMS: where a screen, each frame, finds what the cursor is on and picks it. The remote's
  only while the mouse is what's being used, so that a controller's choice stays put, and not
  once its wheel has moved the choice, until the mouse moves again.
- SHOWS: where the options screen draws its cursor, each frame: for as long as the mouse is used.
- DRAWN: the cursor's own update (0x8033c188) draws it or not: not when the mouse rests. The
  same update shows a remote pointing off the screen, but only for a remote and Nunchuk
  (0x8001ef94 says what is plugged in), which is left as it is: a mouse needs no such warning.
- GLOBE: the world map's globe page asks what is plugged in instead, once, and keeps the answer
  at +4 of its state: 2, a remote and Nunchuk, has a cursor and is pointed at. It gets that
  answer when it loads, and each later look at it is the remote's only while the mouse is used.
  Its cursor is another copy of the same code (0x8021554c), with its own DRAWN.
- OFFERS: a menu over a stage (a failed mission's) asks what the cursor is on whatever the
  controller. The mouse works only in menus, so this is what tells one from a hint or play.
- PLACE: where the remote's position is copied for the Classic Controller, the mouse's own
  goes over it, for the first player.

The stage list's 0x80301934 shows the cursor for the remote or lights up the first row for the
others; it does both here.

emit.py calls add_hooks on every title it writes. A game without these functions, or whose
functions don't look as expected (another version), is left alone. It is per-game code, which
the project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_mouse_pointer.py <build dir>/generated
"""
import re
import sys
from pathlib import Path

MARK = "/* mouse_pointer */"
DECLARATIONS = (f"{MARK} uint32_t mouse_pointer_loads(uint32_t controller); uint32_t mouse_pointer_aims(uint32_t controller); "
                "uint32_t mouse_pointer_shows(uint32_t controller); uint32_t mouse_pointer_hides(uint32_t hidden); uint32_t mouse_pointer_globe_loads(uint32_t type); "
                "uint32_t mouse_pointer_globe_aims(uint32_t type); void mouse_pointer_offers(void); "
                "int mouse_pointer_place(float at[2]);")

CONTROLLER = "f_803716ac"

# Where each call is, by its own address.
LOADS = [0x8031a41c, 0x80323894, 0x80369cf0, 0x80373628, 0x8037ee64, 0x8037f1dc, 0x8033fe1c, 0x803ad89c, 0x803606c0, 0x802f7568,
         0x8037723c, 0x8037b414, 0x8037b49c, 0x8039825c, 0x803982f0, 0x803988bc, 0x8039a6b8]
AIMS = [0x802fb974, 0x803018f8, 0x80302de4, 0x8031ace8, 0x8031d14c, 0x8031dc38, 0x8031f4a4, 0x8033f228, 0x80357980, 0x80357c1c,
        0x8035fe84, 0x80368fa4, 0x803ad404, 0x8037b4e8, 0x8037b7d8, 0x8037bd00, 0x80399b08, 0x803ab430, 0x8039a884, 0x8035f0f4,
        0x8036642c]
SHOWS = [0x80355560]
DRAWN = [0x8033c9f8, 0x80215f08]
GLOBE_LOADS = 0x803d7694
OFFERS = 0x802fcaac
# Its functions that look at the answer. The second and third are the first's own insides,
# written again where something else enters them, so a build may lack them.
GLOBE_AIMS = ["f_803d3acc", "f_803d3e58", "f_803d4000", "f_803d508c", "f_803d5b28"]
GLOBE_LOOKS = 4
STAGE_LIST = 0x803019bc
# The end of 0x801aef54: r3 is the controller (its number first), r4 where the position goes.
PLACE = "wr32((cpu.r[4] + 212), double_to_single(cpu.f[0]));\nL_801aef88:;\n"


def call_text(address, function):
    return f" if (1) {{ cpu.lr = 0x{address + 4:08x}u; {function}(); }}\n"


def hooks():
    """The text of each call, and what goes after it."""
    for addresses, name in ((LOADS, "loads"), (AIMS, "aims"), (SHOWS, "shows")):
        for address in addresses:
            yield call_text(address, CONTROLLER), f"{MARK} cpu.r[3] = mouse_pointer_{name}(cpu.r[3]);\n"
    yield call_text(GLOBE_LOADS, "f_8001ef94"), f"{MARK} cpu.r[3] = mouse_pointer_globe_loads(cpu.r[3]);\n"
    yield call_text(OFFERS, "f_8033ddb0"), f"{MARK} mouse_pointer_offers();\n"
    yield (call_text(STAGE_LIST, CONTROLLER),
           f"{MARK} if (mouse_pointer_loads(cpu.r[3]) != cpu.r[3]) {{ uint32_t controller = cpu.r[3]; cpu.r[3] = cpu.r[31]; "
           "f_802f7408(); cpu.r[3] = controller; }\n")
    yield (PLACE, f"{MARK} {{ float at[2]; if (rd32(cpu.r[3]) == 0 && rd8(cpu.r[3] + 384) && mouse_pointer_place(at)) {{ "
           "wr32(cpu.r[4] + 196, double_to_single(at[0])); wr32(cpu.r[4] + 200, double_to_single(at[1])); } }\n")


def add_hooks(folder):
    """Adds the calls to a folder of generated code. Returns what it did, or None when the
    places aren't there (another game) or don't look as expected."""
    texts = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    changed = {}
    for path, text in texts.items():
        if MARK in text:  # From an earlier run, whose calls may differ.
            texts[path] = changed[path] = "".join(line for line in text.splitlines(True) if not line.startswith(MARK))
    for call, hook in hooks():
        found = [path for path, text in texts.items() if call in text]
        if len(found) != 1 or texts[found[0]].count(call) != 1:
            return None
        texts[found[0]] = changed[found[0]] = texts[found[0]].replace(call, call + hook)
    # The cursors' pictures: before the call that shows or hides them.
    for address in DRAWN:
        call = call_text(address, "f_801e03a8")
        found = [path for path, text in texts.items() if call in text]
        if len(found) != 1:
            return None
        texts[found[0]] = changed[found[0]] = texts[found[0]].replace(call, f"{MARK} cpu.r[4] = mouse_pointer_hides(cpu.r[4]);\n" + call)
    # The globe's looks at what is plugged in.
    looks = 0
    for function in GLOBE_AIMS:
        start = f"\nvoid {function}(void) {{"
        for path in [path for path, text in texts.items() if start in text]:
            text = texts[path]
            begin = text.index(start)
            end = text.index("\n}\n", begin)
            body, count = re.subn(r"( *cpu\.r\[0\] = rd32\(\(cpu\.r\[(?:23|28|30)\] \+ [^;]*?\b4\)\)?\);\n)",
                                  rf"\1{MARK} cpu.r[0] = mouse_pointer_globe_aims(cpu.r[0]);\n", text[begin:end])
            texts[path] = changed[path] = text[:begin] + body + text[end:]
            looks += count
    if looks < GLOBE_LOOKS:
        return None
    include = '#include "functions.h"\n'
    if any(include not in text for text in changed.values()):
        return None
    for path, text in changed.items():
        path.write_text(text.replace(include, include + DECLARATIONS + "\n", 1))
    return ", ".join(sorted(path.name for path in changed)) + ": the mouse can point in the menus"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the cursor's places aren't there, or don't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
