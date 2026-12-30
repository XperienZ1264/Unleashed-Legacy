"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: day Sonic goes from one animation to the next without
his pose jumping when he changes again before the last change is over.

His animation player (0x80085268 steps it) blends two animations at most: the one he comes from
(+392, 44 bytes) and the one he goes to (+348), with the time left (+436) of the blend's length
(+440). A new blend that starts in the middle of another (0x800856d8 and 0x800857e8) takes the
one he was going to as the one he comes from, all of it, however little of it could be seen yet,
and forgets the other. Moving from side to side does that at every turn: the lean takes 0.6
seconds to blend in and the turn comes after 0.2, so his pose jumped by up to two thirds of the
way in one frame. The Wii does the same.

The player has two readers of animations (+320, made by 0x8034c828), which take turns: a new
blend takes the one that a blend cut short still needs. So each blend here keeps a copy of its
reader, put back in its place only while its pose is read.

Here the blends that were cut short go on underneath: each keeps its animation, its time and
what was left of it, and the pose he comes from is made from them, so what is drawn as a new
blend starts is what was drawn the frame before. They end by themselves when their time is up.
Only what is drawn changes: the animations, when they start and how long they last are the game's.

emit.py calls add_hooks on every title it writes; any other game is left alone.
By hand: python recomp/translate/experiment_sonic_blend.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* sonic_blend */"
INCLUDE = '#include "functions.h"\n'
DECLARATIONS = "extern uint32_t sonic_blend_player; void sonic_blend_cut(uint32_t player); void sonic_blend_pose(uint32_t player, float seconds, float speed);"

# seconds is the frame's time and speed how fast the animations go (r2 - 30256: 60 frames a second).
CODE = """
#include <stdio.h>
#include <string.h>
enum { SONIC_BLENDS = 6, SONIC_CLIP = 11, SONIC_READER = 16384 };
typedef struct { uint32_t clip[SONIC_CLIP]; float left, length; uint32_t reader[SONIC_READER]; } SonicBlend;
static SonicBlend sonic_blends[SONIC_BLENDS];
static int sonic_blend_count;
static uint32_t sonic_blend_from;
static float sonic_blend_left;
static uint32_t sonic_blend_words;
uint32_t sonic_blend_player;
static float sonic_blend_float(uint32_t bits) { float value; memcpy(&value, &bits, 4); return value; }
static uint32_t sonic_blend_bits(float value) { uint32_t bits; memcpy(&bits, &value, 4); return bits; }
void sonic_blend_cut(uint32_t player) {
  if (player != sonic_blend_player) return;
  float left = sonic_blend_float(rd32(player + 436)), length = sonic_blend_float(rd32(player + 440));
  if (!rd8(player + 444) || !(left > 0) || !(length > 0)) { sonic_blend_count = 0; return; }
  if (rd32(player + 396) != sonic_blend_from || (sonic_blend_left >= 0 && left != sonic_blend_left)) sonic_blend_count = 0;
  if (sonic_blend_count == SONIC_BLENDS) memmove(sonic_blends, sonic_blends + 1, --sonic_blend_count * sizeof *sonic_blends);
  Cpu saved = cpu;
  cpu.r[3] = rd32(player + 312); f_8034c8e8();
  sonic_blend_words = cpu.r[3] / 4;
  cpu = saved;
  if (sonic_blend_words > SONIC_READER) {
    static int said;
    if (!said++) fprintf(stderr, "experiment: day Sonic's animation reader takes %u words, more than there is room for; his blends are the game's\\n", sonic_blend_words);
    sonic_blend_count = 0;
    return;
  }
  SonicBlend *blend = &sonic_blends[sonic_blend_count++];
  for (uint32_t i = 0; i < sonic_blend_words; i++) blend->reader[i] = rd32(rd32(player + 400) + 4 * i);
  for (int i = 0; i < SONIC_CLIP; i++) blend->clip[i] = rd32(player + 392 + 4 * i);
  blend->left = left; blend->length = length;
  sonic_blend_from = rd32(player + 352);
  sonic_blend_left = -1;
}
static void sonic_blend_clip(uint32_t player, uint32_t pose, uint32_t animation, float time) {
  cpu.r[3] = pose; cpu.r[4] = rd32(player + 4); cpu.r[5] = animation; cpu.f[1] = cpu.p[1] = time;
  f_8065d43c();
}
static void sonic_blend_read(uint32_t player, uint32_t pose, SonicBlend *blend) {
  static uint32_t held[SONIC_READER];
  uint32_t reader = blend->clip[2];
  for (uint32_t i = 0; i < sonic_blend_words; i++) { held[i] = rd32(reader + 4 * i); wr32(reader + 4 * i, blend->reader[i]); }
  sonic_blend_clip(player, pose, reader, sonic_blend_float(blend->clip[3]));
  for (uint32_t i = 0; i < sonic_blend_words; i++) { blend->reader[i] = rd32(reader + 4 * i); wr32(reader + 4 * i, held[i]); }
}
void sonic_blend_pose(uint32_t player, float seconds, float speed) {
  if (player != sonic_blend_player || !sonic_blend_count) return;
  float left = sonic_blend_float(rd32(player + 436));
  if (rd32(player + 396) != sonic_blend_from || (sonic_blend_left >= 0 && left > sonic_blend_left)) { sonic_blend_count = 0; return; }
  sonic_blend_left = left;
  float amount = seconds * speed * sonic_blend_float(rd32(cpu.r[2] - 30256u));
  int over = 0;
  for (int i = 0; i < sonic_blend_count; i++) {
    SonicBlend *blend = &sonic_blends[i];
    if ((blend->left -= seconds) <= 0) over = i + 1;
    if (blend->clip[0] & 8) continue;
    float time = sonic_blend_float(blend->clip[3]) + amount, start = sonic_blend_float(blend->clip[6]), end = sonic_blend_float(blend->clip[7]);
    if (time >= end) {
      if ((blend->clip[0] & 1) && end > start) time = start + (time - end);
      else { time = end; blend->clip[0] = 8; }
    }
    blend->clip[3] = sonic_blend_bits(time);
  }
  sonic_blend_count -= over;
  memmove(sonic_blends, sonic_blends + over, sonic_blend_count * sizeof *sonic_blends);
  if (!sonic_blend_count) return;
  Cpu saved = cpu;
  uint32_t pose = rd32(player + 236), next = rd32(player + 240);
  sonic_blend_read(player, pose, &sonic_blends[0]);
  for (int i = 0; i < sonic_blend_count; i++) {
    if (i + 1 < sonic_blend_count) sonic_blend_read(player, next, &sonic_blends[i + 1]);
    else sonic_blend_clip(player, next, rd32(player + 400), sonic_blend_float(rd32(player + 404)));
    cpu.r[3] = pose; cpu.r[4] = pose; cpu.r[5] = next; cpu.r[6] = rd32(rd32(player + 4) + 40);
    cpu.f[1] = cpu.p[1] = 1.0f - sonic_blends[i].left / sonic_blends[i].length;
    f_804b6bb4();
  }
  cpu = saved;
}
"""
HOOKS = [
    # Day Sonic's update: which animation player is his.
    ("void f_800a5138(void) {", "L_800a5244:;", "sonic_blend_player = rd32(cpu.r[27] + 244);"),
    # A blend starts while another may be going on.
    ("void f_800856d8(void) {", "cpu.r[3] = cpu.r[29] + (uint32_t)(392);", "sonic_blend_cut(cpu.r[29]);"),
    ("void f_800857e8(void) {", "cpu.r[3] = cpu.r[29] + (uint32_t)(392);", "sonic_blend_cut(cpu.r[29]);"),
    # The pose he comes from has been worked out.
    ("void f_80085268(void) {", "if (1) { cpu.lr = 0x8008539cu; f_8065d43c(); }",
     "sonic_blend_pose(cpu.r[30], (float)single_to_double(rd32(cpu.r[31])), (float)cpu.f[30]);"),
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
        if body.count(place) != 1 or INCLUDE not in text:
            return None
        texts[found[0]] = text[:start] + body.replace(place, f"{place}\n{MARK} {hook}") + text[end:]
    for path, text in texts.items():
        text = text.replace(INCLUDE, INCLUDE + marked(DECLARATIONS), 1)
        if "void f_80085268(void) {" in text:
            text = text.replace("void f_80085268(void) {", marked(CODE) + "void f_80085268(void) {", 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    return ", ".join(sorted(path.name for path in texts)) + ": day Sonic's animations blend from the pose he has"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "sonic blend: the functions aren't there or don't look as expected; nothing changed")


if __name__ == "__main__":
    main()
