"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: with the modern boost on, moves of the modern
Sonic that the Wii game has only in part or not at all. With it off, the game is as it was.

- While he boosts he takes the rings he passes close to, as on the Xbox 360. That game doesn't pull
  them: what takes things for Sonic grows, from 0.3 metres around him to 0.75, and a ring is 0.3 more.
  The Wii game sends for the rings within 3 to 6 metres in front of him (f_80119de4), which it doesn't
  do here. A save state made when the port looked further away has a larger wedge to look in
  (f_8011c234), which is built again.
- A low spinning kick, by pressing the crouch's button twice within 0.3 seconds on the ground,
  as on the Xbox 360. The Wii game has no such move or animation. It is made of its own slide,
  whose attack already hits enemies and breaks boxes. How he moves and the trail he leaves are
  the Xbox 360's own, from a file the player makes with their disc (recomp/runtime/modern_kick.c).
  Without the file, Sonic is turned once around as he is drawn (f_80129c8c). It goes to its end
  even standing still, where a slide would end at once. Then he slides on if the button is
  held, or else runs, or stands.
- Rings he takes trail around him and fly to the counter, as on the Xbox 360
  (recomp/runtime/modern_rings.c). The game counts them as always, when he touches them.
- While he boosts, the scene is blurred by the camera's movement, as on the Xbox 360, instead of by
  the Wii's CPostEffectBlur, which lays the last picture over the new one (recomp/runtime/modern_blur.c).

modern_controls_on and modern_moves_kick, which sees the presses, are in recomp/runtime/pad_ps2.c.

By hand, on a build written before: python recomp/translate/experiment_modern_moves.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* modern_moves */"
INCLUDES = ('#include "functions.h"\n', '#include "m0_functions.h"\n')  # The program's and its module's.
DECLARATIONS = ["int modern_controls_on(void); int modern_moves_kick(uint32_t sonic, int on_ground, float seconds);",
                "int modern_moves_kicking(uint32_t sonic); float modern_moves_turn(uint32_t sonic); int modern_moves_crouch_held(void);",
                "void super_ready_drawn(void); int super_change_on(void); void super_change_drawn(uint32_t world, uint32_t view); void modern_kick_pose(uint32_t model); void modern_kick_drawn(uint32_t sonic, uint32_t model, uint32_t world, uint32_t view);",
                "void modern_rings_sonic(uint32_t sonic); void modern_rings_sonic_at(uint32_t sonic, uint32_t world); void modern_rings_taken(uint32_t ring); void modern_rings_reach(int boosts, const float *place); int modern_rings_touched(uint32_t matrix); int modern_boost_running(uint32_t);",
                "void modern_rings_update(float seconds); int modern_rings_flying(void); void modern_rings_draw(uint32_t rings, uint32_t view); void f_8001b1a8(void);",
                "void modern_blur_boosting(void); void modern_blur_update(uint32_t sonic, float seconds); int modern_blur_follows(uint32_t sonic);",
                "void modern_blur_drawn(uint32_t world, uint32_t view); int modern_blur_on(void);"]
# The kick and the search in the air, once a frame. The game's own functions are called with
# room for a text on its stack. Names of states are pointed to from r13.
UPDATE = """
static int modern_moves_state_is(uint32_t sonic, int32_t name) {
  cpu.r[1] -= 64;
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = rd32(cpu.r[13] + (uint32_t)name); f_800189f0();
  cpu.r[3] = sonic; f_800976b8();
  cpu.r[4] = cpu.r[1] + 32; f_80088e74();
  int is = cpu.r[3] != 0;
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = (uint32_t)-1; f_8000a230();
  cpu.r[1] += 64;
  return is;
}
static void modern_moves_go_to(uint32_t sonic, int32_t name) {
  cpu.r[1] -= 64;
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = rd32(cpu.r[13] + (uint32_t)name); f_800189f0();
  cpu.r[3] = sonic; cpu.r[4] = cpu.r[1] + 32; f_8009759c();
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = (uint32_t)-1; f_8000a230();
  cpu.r[1] += 64;
}
enum { STATE_WALK = -24976, STATE_SQUAT = -24952, STATE_SLIDING = -24948, STATE_STAND_TO_SQUAT = -24880, STATE_SLIDING_TO_SQUAT = -27284, STATE_SLIDING_END = -27288, STATE_SQUAT_TO_STAND = -27244, STATE_SQUAT_WALK = -27240 };
static void modern_moves_update(uint32_t sonic, float seconds) {
  if (!modern_controls_on() || !rd32(0x80761858u) || rd32(0x807618a8u + 12 * rd32(0x807618d0u)) == 1) return;  /* Not in a stage, or the Werehog. */
  modern_rings_sonic(sonic);
  float place[3];
  cpu.r[1] -= 64;
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = sonic; f_80096b90();
  for (uint32_t i = 0; i < 3; i++) place[i] = (float)single_to_double(rd32(cpu.r[1] + 32 + i * 4));
  cpu.r[3] = cpu.r[1] + 32; cpu.r[4] = (uint32_t)-1; f_800166e8();
  cpu.r[1] += 64;
  modern_rings_reach(modern_boost_running(sonic), place);
  modern_blur_update(sonic, seconds);
  cpu.r[3] = sonic; f_800af7f8();
  int on_ground = cpu.r[3] != 0;
  int kick = modern_moves_kick(sonic, on_ground, seconds);
  if (kick > 0 && rd8(sonic + 180) && rd8(sonic + 181)) {
    static const int32_t from[] = {STATE_WALK, STATE_SQUAT, STATE_SLIDING, STATE_STAND_TO_SQUAT, STATE_SLIDING_TO_SQUAT, STATE_SLIDING_END, STATE_SQUAT_TO_STAND, STATE_SQUAT_WALK};
    int may = 0;
    for (int i = 0; i < 8 && !may; i++) may = modern_moves_state_is(sonic, from[i]);
    if (may) { modern_moves_go_to(sonic, STATE_SLIDING); modern_moves_kick(sonic, -1, 0); }
  } else if (kick < 0 && on_ground && !modern_moves_crouch_held() && modern_moves_state_is(sonic, STATE_SLIDING)) {
    cpu.r[3] = sonic; f_80113c68();  /* Whether there is room to stand up. */
    if (cpu.r[3]) modern_moves_go_to(sonic, STATE_WALK);
  }
}
"""
# Turns what is drawn, around its own up.
SPIN = """
static void modern_moves_spin(uint32_t matrix, float turn) {
  float c = cosf(turn), s = sinf(turn);
  for (int row = 0; row < 3; row++, matrix += 16) {
    float x = (float)single_to_double(rd32(matrix)), z = (float)single_to_double(rd32(matrix + 8));
    wr32(matrix, double_to_single(x * c - z * s));
    wr32(matrix + 8, double_to_single(x * s + z * c));
  }
}
"""
# An object that is drawn: whose it is at 516, its model at 244, its matrix at 128.
DRAWN = """
static void modern_moves_drawn(uint32_t object) {
  uint32_t sonic = rd32(object + 516), kept[13], lr = cpu.lr, ctr = cpu.ctr;
  modern_rings_sonic_at(sonic, object + 128);
  super_ready_drawn();  /* The sign that he can be Super Sonic, over the finished picture. */
  int his = modern_blur_follows(sonic);
  int changes = super_change_on();  /* Into Super Sonic: he may have emeralds around him. */
  if (!modern_moves_kicking(sonic) && !his && !changes) return;
  for (int i = 0; i < 13; i++) kept[i] = cpu.r[i];
  f_8001b1a8();  /* The camera's matrix. */
  uint32_t view = cpu.r[3];
  if (his) modern_blur_drawn(object + 128, view);
  if (changes) super_change_drawn(object + 128, view);
  if (modern_moves_kicking(sonic)) modern_kick_drawn(sonic, rd32(object + 244), object + 128, view);
  for (int i = 0; i < 13; i++) cpu.r[i] = kept[i];
  cpu.lr = lr; cpu.ctr = ctr;
}
"""
# The game's rings are about to be drawn, from the lists in this object of its module's.
RINGS = """
static void modern_rings_drawn(uint32_t rings) {
  uint32_t kept[13], lr = cpu.lr, ctr = cpu.ctr;
  if (!modern_rings_flying()) return;
  for (int i = 0; i < 13; i++) kept[i] = cpu.r[i];
  f_8001b1a8();  /* The camera's matrix. */
  modern_rings_draw(rings, cpu.r[3]);
  for (int i = 0; i < 13; i++) cpu.r[i] = kept[i];
  cpu.lr = lr; cpu.ctr = ctr;
}
"""
# (function, text the hook follows, the hook).
HOOKS = [
    # Sonic's update, near its end: he is in r31, and the frame's length is what r28 points to.
    ("void f_800a5138(void) {", "L_800a5244:;", "modern_moves_update(cpu.r[31], (float)single_to_double(rd32(cpu.r[28])));"),
    # The matrix an object is drawn with, and its shadow, at 128 in it. Sonic is at 516.
    ("void f_80129c8c(void) {", "if (1) { cpu.lr = 0x80129d20u; f_804ab960(); }", "if (modern_moves_kicking(rd32(cpu.r[31] + 516))) modern_moves_spin(cpu.r[31] + 128, modern_moves_turn(rd32(cpu.r[31] + 516)));"),
    # Drawn in the scene, once a frame (his shadow is drawn apart): for the kick's trail.
    ("void f_80093bd0(void) {", "L_80093c88:;", "modern_moves_drawn(cpu.r[29]);"),
    # After a hit he blinks: he isn't drawn now and then, but the sign that he can be Super Sonic is.
    ("void f_80093bd0(void) {", "if (1) { cpu.lr = 0x80093c18u; f_80097d7c(); }", "if (!cpu.r[3]) super_ready_drawn();"),
    # A ring he has taken is counted. The rings' update has the frame's length in f1. Their draw.
    ("void f_c01eca68(void) {", "cpu.r[30] = cpu.r[3] | cpu.r[3];", "modern_rings_taken(cpu.r[30]);"),
    # A ring that waits sees whether he touches it. It is in r29, and its matrix at 192.
    ("void f_c01ec93c(void) {", "if (1) { cpu.lr = (m0_code + 0x1ec9c0u); dispatch(m0_import[621]); }", "if (!cpu.r[3]) cpu.r[3] = (uint32_t)modern_rings_touched(cpu.r[29] + 192);"),
    ("void f_c01eb27c(void) {", "f_c01eb2e4(); }", "modern_rings_update((float)cpu.f[1]);"),
    ("void f_c01eb3f8(void) {", "cpu.r[31] = cpu.r[3] | cpu.r[3];", "modern_rings_drawn(cpu.r[31]);"),
    # A boost goes on. The Wii's own blur is drawn, which keeps the last picture: it is told to
    # start afresh, with 200 in it, as when the blur has just come on.
    ("void f_800cd614(void) {", "void f_800cd614(void) {", "modern_blur_boosting();"),
    ("void f_802e0994(void) {", "void f_802e0994(void) {", "if (modern_blur_on()) { wr32(cpu.r[3] + 200, 1); return; }"),
    # The pose of a model like his for this frame, at its end: the model is in r30.
    ("void f_80085268(void) {", "L_80085464:;", "modern_kick_pose(cpu.r[30]);"),
    # A slide ends when he is slower than f31: not in the middle of the kick.
    ("void f_800e5efc(void) {", "if (1) { cpu.lr = 0x800e606cu; f_800b0ef4(); }",
     "if (modern_moves_kicking(cpu.r[31])) cpu.f[1] = cpu.p[1] = cpu.f[31];"),
    # Nor for another move, asked for by a button (f_801130cc, when r30 isn't 0), until it is over.
    ("void f_800e5efc(void) {", "L_800e60c8:;", "if (modern_moves_kicking(cpu.r[31])) cpu.r[30] = 0;"),
    # The reach of the Wii's own search (f30).
    ("void f_80119de4(void) {", "if (1) { cpu.lr = 0x80119ef8u; f_80098f9c(); }", "if (modern_controls_on()) cpu.f[1] = cpu.p[1] = 0;"),
    # The wedge's place is the matrix at 3952, whose last column says how far behind it starts.
    ("void f_8011afac(void) {", "cpu.r[31] = cpu.r[3] | cpu.r[3];",
     "if (fabs(single_to_double(rd32(cpu.r[31] + 3952 + 44))) > 5) { cpu.r[3] = cpu.r[31]; f_8011c234(); }"),
]


def marked(text):
    return "".join(f"{MARK} {line}\n" for line in text.strip().splitlines())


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
        if body.count(place) != 1 or not any(include in text for include in INCLUDES):
            return None
        texts[found[0]] = text[:start] + body.replace(place, f"{place}\n{MARK} {hook}") + text[end:]
    for path, text in texts.items():
        include = next(include for include in INCLUDES if include in text)
        text = text.replace(include, include + marked("\n".join(["#include <math.h>"] + DECLARATIONS)), 1)
        for function, helpers in (("void f_800a5138(void) {", UPDATE), ("void f_80129c8c(void) {", SPIN), ("void f_80093bd0(void) {", DRAWN),
                                  ("void f_c01eb3f8(void) {", RINGS)):
            if function in text:
                text = text.replace(function, marked(helpers) + function, 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in texts)) + ": modern Sonic's reach for rings, taken rings and low kick, with the modern boost"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "modern moves: the functions aren't there or don't look as expected; nothing changed")


if __name__ == "__main__":
    main()
