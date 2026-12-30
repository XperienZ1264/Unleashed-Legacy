"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: with the modern boost on, Sonic's buttons do what
they do in the Xbox 360 version. With it off, the game is as it was.

The game turns a controller's buttons into actions, one bit each, and asks for them by bit:
- 0x10, a boost in the air, and 0x8000, a homing attack (f_80112cf4). On the Classic Controller
  they are x and b, the jump. The homing attack goes to its target, or straight ahead with none.
  With the modern boost, x does it too when there is a target (f_801227ac, asked after the game
  has looked for one), and is the boost's only when there isn't.
- 0x400, held, runs along a line of rings (f_8011cc14). On the Classic Controller that is x too,
  which with the modern boost is left to a, a button Sonic has no other use for.
- 0x200, a stomp (f_8011b014), is y, as the crouch and the drift are. L2 and R2 send y to drift,
  and shouldn't stomp.
- 0x1000, held or just pressed, is also y: it crouches, crawls and slides, on the ground and on a
  rail, and stops Sonic from there. For L2 and R2 it isn't pressed at all (f_80096cac and
  f_80096d0c, the two questions). 0x4000, y again, is the drift (f_80110e6c), which starts when it
  is pressed while steering at speed. As L2 and R2 no longer slide first, holding them is enough:
  the drift starts when he is steered, at a run (f_800b0ef4 gives his speed: up to about 40
  without the boost), so that he doesn't drift from a walk or after hitting a wall.
- 0x800, the dash at the start of a stage (f_802defe8), is x and a. With the modern boost only x
  gives it, and while the game waits for it the crouch's button is x too.

Which of the player's buttons are x, y, b and a is up to recomp/runtime/pad_ps2.c, which also
answers modern_controls_on, modern_controls_rings_held, modern_controls_stomp_allowed, modern_controls_drift_only and modern_controls_dash. It also changes the button Chip names
for the homing attack (modern_controls_advice) in the file of his lines, which f_80263418, the
reader of every file of texts, gets in r4.

By hand, on a build written before: python recomp/translate/experiment_modern_controls.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* modern_controls */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = f"{MARK} int modern_controls_on(void); int modern_controls_rings_held(void); int modern_controls_stomp_allowed(void); int modern_controls_drift_only(void); int modern_controls_dash(void); void modern_controls_advice(uint32_t);\n"
# (function, text the hook follows, the hook).
HOOKS = [
    # r31 is "boost in the air pressed", r30 "homing attack pressed" and Sonic is in r28.
    ("void f_80112cf4(void) {", "if (1) { cpu.lr = 0x80112d98u; f_8011a8a8(); }",
     f"{MARK} if (modern_controls_on() && cpu.r[31]) {{ cpu.r[3] = cpu.r[28]; f_801227ac(); if (cpu.r[3]) cpu.r[30] = 1, cpu.r[31] = 0; else cpu.r[30] = 0; }}"),
    # Sonic is in r31. His bytes 180 and 181 say whether he answers to the controller at all,
    # as in the game's own question (f_80096d0c).
    ("void f_8011cc14(void) {", "if (1) { cpu.lr = 0x8011cc54u; f_80096d0c(); }",
     f"{MARK} if (modern_controls_on()) cpu.r[3] = rd8(cpu.r[31] + 180) && rd8(cpu.r[31] + 181) && modern_controls_rings_held();"),
    ("void f_8011b014(void) {", "if (1) { cpu.lr = 0x8011b048u; f_80096cac(); }",
     f"{MARK} if (!modern_controls_stomp_allowed()) cpu.r[3] = 0;"),
    # The actions asked about are in r31.
    ("void f_80096cac(void) {", "cpu.r[31] = cpu.r[4] | cpu.r[4];", f"{MARK} if (modern_controls_drift_only()) cpu.r[31] &= ~0x1000u;"),
    ("void f_80096d0c(void) {", "cpu.r[31] = cpu.r[4] | cpu.r[4];", f"{MARK} if (modern_controls_drift_only()) cpu.r[31] &= ~0x1000u;"),
    ("void f_80110e6c(void) {", "if (1) { cpu.lr = 0x80110fbcu; f_80096cac(); }",
     f"{MARK} if (modern_controls_drift_only()) {{ cpu.r[3] = cpu.r[30]; f_800b0ef4(); cpu.r[3] = cpu.f[1] >= 15 && rd8(cpu.r[30] + 180) && rd8(cpu.r[30] + 181); }}"),
    ("void f_802defe8(void) {", "cpu.r[30] = cpu.r[3] | cpu.r[3];",
     f"{MARK} if (modern_controls_on() && !modern_controls_dash()) cpu.r[30] = 0;"),
    ("void f_80263418(void) {", "wr32s((cpu.r[1] + 36), cpu.r[0]);", f"{MARK} modern_controls_advice(cpu.r[4]);"),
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
    return ", ".join(sorted(path.name for path in texts)) + ": modern Sonic's buttons, with the modern boost"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "modern controls: the functions aren't there or don't look as expected; nothing changed")


if __name__ == "__main__":
    main()
