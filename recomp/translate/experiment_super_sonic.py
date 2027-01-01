"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: "SSonic", the modern Sonic with the looks of the
game's own Super Sonic (recomp/runtime/super_sonic.c).

f_800410dc is given a folder of files that has been read and unpacked, in r5, and lists what is in
it. Before it does, the port may change Sonic's model and textures there for Super Sonic's, which it
reads from the player's own disc. In the folder of a stage's effects it puts Super Sonic's.
Sonic's update (f_800a5138) then keeps the aura on him, and its other effect while he boosts, and
his quills are written over each pose (f_80085268), as they move in his own.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_super_sonic.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* super_sonic */"
INCLUDE = '#include "functions.h"\n'
# How long each part of his change takes, which the console's part of it says too.
CHANGE = "".join(line + "\n" for header in ("super_change.h", "super_wall.h") for line in (Path(__file__).parent.parent / "runtime" / header).read_text().splitlines() if line.startswith("#define "))
# His effects, by the numbers the game's own Super Sonic asks for them with (f_80393558, f_80392018). Their handles are kept
# in the game's memory, so that a saved state brings back the right ones. A handle that is no longer anybody's is asked for again.
EFFECTS = """
enum { SS_KEPT = 0x936f0000u, SS_MATRIX = SS_KEPT + 64, SS_FLAMES = SS_KEPT + 28, SS_FLAMES_KNOWN = SS_KEPT + 32, SS_AURA = 340, SS_CHARGE = 341, SS_BOOST = 344 };
static int super_sonic_own;  /* An effect of these is being started or moved. */
static void super_sonic_effect(uint32_t sonic, uint32_t kept, uint32_t effect, int on, int turned) {
  f_8002abc0();
  uint32_t effects = cpu.r[3], handle = rd32(kept);
  if (handle != ~0u) { cpu.r[3] = effects; cpu.r[4] = handle; f_8020ade4(); if (!cpu.r[3]) wr32(kept, handle = ~0u); }
  if (!on) {
    if (handle != ~0u) { cpu.r[3] = effects; cpu.r[4] = handle; f_8020b610(); wr32(kept, ~0u); }
    return;
  }
  cpu.r[3] = SS_MATRIX; f_80014204();
  cpu.r[3] = sonic; cpu.r[4] = SS_MATRIX; f_80392550();
  if (turned) { cpu.r[3] = SS_MATRIX; cpu.r[4] = 32767; f_80137310(); }
  cpu.r[3] = effects;
  if (handle != ~0u) { cpu.r[4] = handle; cpu.r[5] = SS_MATRIX; super_sonic_own = 1; f_8020b3a0(); super_sonic_own = 0; return; }
  cpu.r[4] = effect; cpu.r[5] = SS_MATRIX; cpu.r[6] = rd32(sonic + 176); cpu.r[7] = 0; super_sonic_own = 1; f_8020acfc(); super_sonic_own = 0;
  wr32(kept, cpu.r[3]);
}
/* The Sonic of the daytime stages. The game's own Super Sonic, of its last fight, is another object made from the same code, with a table of functions of his own: nothing here is for him. */
enum { SS_SONIC = 0x80712630u, SS_FORM = SS_KEPT + 12, SS_SPENT = SS_KEPT + 16, SS_PACE = SS_KEPT + 20, SS_CLOCK = SS_KEPT + 24, SS_SUPER = 0x53555052u, SS_PLAIN = 0x504c4149u };
/* The light he goes with (what the game's own gives off as it strikes), how many frames are left of it, and whether those two are known. */
enum { SS_LIGHT = SS_KEPT + 40, SS_LEFT = SS_KEPT + 44, SS_LIGHT_KNOWN = SS_KEPT + 48, SS_BURST = 343, SS_LEAVES = (int)(SUPER_LEAVES_SECONDS * 60) };
enum { SS_RINGS = 3460, SS_POOL = 3472, SS_SEGMENT = 3496, SS_FIRST_RINGS = 50 };
/* His change into Super Sonic (recomp/runtime/super_change.c): how many seconds he is into it, or 0. */
enum { SS_CHANGE = SS_KEPT + 180 };
static float super_sonic_changed(void) { uint32_t bits = rd32(SS_CHANGE); float seconds; memcpy(&seconds, &bits, 4); return seconds > 0 && seconds < SUPER_CHANGE_SECONDS ? seconds : 0; }
/* While he changes he stays where he is, as fast as he was, and goes on from there. Not against a boss, who would go on without him. */
int super_sonic_holds(uint32_t sonic) { float seconds = super_sonic_changed(); return rd32(sonic) == SS_SONIC && seconds > 0 && seconds < SUPER_CHANGE_LETS_GO && !super_sonic_fights(); }
#define SS_RINGS_A_SECOND 1.0f
#define SS_RINGS_BOOSTING 3.0f
int super_sonic_is(uint32_t sonic) { return super_sonic_on() && !super_sonic_away() && rd32(sonic) == SS_SONIC && rd32(SS_FORM) == SS_SUPER; }
int super_sonic_safe(uint32_t sonic) { return super_sonic_is(sonic) || super_sonic_holds(sonic); }
/* He ran into a wall in his boost (recomp/runtime/super_wall.c): how many seconds ago, or 0. The game's own state for it goes on under it, held where it began. */
enum { SS_WALL = SS_KEPT + 184 };
static float super_sonic_walled(void) { uint32_t bits = rd32(SS_WALL); float seconds; memcpy(&seconds, &bits, 4); return seconds > 0 && seconds < SUPER_WALL_SECONDS ? seconds : 0; }
static void super_sonic_wall_is(float seconds) { uint32_t bits; memcpy(&bits, &seconds, 4); wr32(SS_WALL, bits); super_wall_at(seconds > 0 ? seconds : -1); }
int super_sonic_at_wall(uint32_t sonic) { float seconds = super_sonic_walled(); return super_sonic_is(sonic) && seconds > 0 && seconds < SUPER_WALL_LETS_GO; }
int super_sonic_kept_at_wall(uint32_t sonic) { return super_sonic_at_wall(sonic) && super_sonic_walled() > 0.05f; }  /* Not at once: the game ends his boost first. */
int super_sonic_leaves_wall(uint32_t sonic) { return super_sonic_is(sonic) && super_sonic_walled() > 0; }  /* Or is still held by it. */
static float super_sonic_boosted;  /* How long ago he last boosted, in seconds. */
int super_sonic_meets_wall(uint32_t sonic, int hard) { if (!super_sonic_is(sonic) || (!hard && super_sonic_boosted > 0.4f)) return 0; if (!super_sonic_at_wall(sonic)) super_sonic_wall_is(0.001f); return 1; }
/* The state's turn: once he is let go it goes to the one the game's leads to in the end, by the game's name for it, without lying down first. */
int super_sonic_off_wall(uint32_t sonic, uint32_t state) {
  if (!super_sonic_walled()) return 0;
  if (super_sonic_at_wall(sonic)) return 1;
  uint32_t string = cpu.r[1] + 24, handle = cpu.r[1] + 8;
  cpu.r[3] = sonic; f_800af7f8();
  uint32_t name = rd32(cpu.r[13] + (cpu.r[3] ? -20376 : -23424));  /* "Walk" on his feet, "Fall" in the air. */
  cpu.r[3] = string; cpu.r[4] = name; f_800189f0();
  cpu.f[1] = cpu.p[1] = 0; cpu.r[3] = handle; cpu.r[4] = state; cpu.r[5] = string; f_80089c90();
  cpu.r[3] = handle; cpu.r[4] = ~0u; f_80036048();
  cpu.r[3] = string; cpu.r[4] = ~0u; f_8000a230();
  return 1;
}
/* The game works out how fast he may go only when something changes: here, when he is no longer Super Sonic, or has more or fewer rings by 25. Its registers are left as they were. */
static void super_sonic_pace(uint32_t sonic, int is) {
  uint32_t pace = is ? 1 + rd32(sonic + SS_RINGS) / 25 : 0;
  if (rd32(SS_PACE) == pace) return;
  wr32(SS_PACE, pace);
  Cpu before = cpu;
  cpu.r[3] = sonic; f_80112588();
  cpu = before;
}
/* A stage starts, or a new try at it after losing a life: he is the modern Sonic, with the rings the game gives him, until he has 50 and the player changes him. */
void super_sonic_starts(uint32_t sonic) {
  if (rd32(sonic) != SS_SONIC) return;
  wr32(SS_LEFT, 0), wr32(SS_CHANGE, 0), wr32(SS_WALL, 0);
  wr32(SS_FORM, SS_PLAIN), wr32(SS_SPENT, 0), wr32(SS_PACE, ~0u);
}
/* He spends a ring a second, and more in his boost, while the stage's clock runs: it counts the frames played, 60 a second, and stands still before the start, in a pause and at the end. With the last one he is the modern Sonic again, until he has 50. */
static void super_sonic_spends(uint32_t sonic, int boosts) {
  uint32_t clock = rd32(0x80761844), passed = clock - rd32(SS_CLOCK), bits = rd32(SS_SPENT);
  float spent;
  wr32(SS_CLOCK, clock);
  if (!passed || passed > 10) return;
  memcpy(&spent, &bits, 4);
  spent += (float)passed / 60 * (boosts ? SS_RINGS_BOOSTING : SS_RINGS_A_SECOND);
  int rings = (int32_t)rd32(sonic + SS_RINGS), whole = (int)spent;
  spent -= whole, rings -= whole;
  memcpy(&bits, &spent, 4);
  wr32(SS_SPENT, bits);
  wr32(sonic + SS_RINGS, rings > 0 ? rings : 0);
  if (rings > 0) return;
  wr32(SS_FORM, SS_PLAIN), wr32(SS_LEFT, SS_LEAVES);
  wr32(sonic + SS_POOL, 0), wr32(sonic + SS_SEGMENT, 0);
}
/* Whatever touches him is hit as if he boosted into it: for as long as the game answers the contact, his is the boost's attack, the kind at 0x8086ed38. Nothing changes when he attacks already. */
static uint32_t super_sonic_struck, super_sonic_struck_at;  /* Who took his last blow, and when. */
int super_sonic_touches(uint32_t sonic, uint32_t message, int answered) {
  if (!answered && !super_sonic_is(sonic)) return 0;
  if (!answered) super_sonic_struck = rd32(message), super_sonic_struck_at = rd32(0x80761844);
  uint32_t kept[13], lr = cpu.lr, ctr = cpu.ctr;
  for (int i = 0; i < 13; i++) kept[i] = cpu.r[i];
  cpu.r[3] = sonic; f_800b6e40();
  int attacks = cpu.r[3] != 0;
  if (answered || !attacks) { cpu.r[3] = sonic; cpu.r[4] = 0x8086ed38u; if (answered) f_800b6d78(); else f_800b6c80(); }
  for (int i = 0; i < 13; i++) cpu.r[i] = kept[i];
  cpu.lr = lr; cpu.ctr = ctr;
  return !attacks;
}
/* What he moves with, out of `kind`, his attack: what stands in the way of a boost is struck and broken as he goes, and stops him only if it holds. He goes through the same, but for bosses. */
uint32_t super_sonic_rams(uint32_t sonic, uint32_t kind) {
  if (!super_sonic_is(sonic) || super_sonic_fights()) return kind;
  Cpu before = cpu;
  cpu.r[3] = sonic; f_800b6e40();
  if (!cpu.r[3]) {
    cpu.r[3] = sonic; cpu.r[4] = 0x8086ed38u; f_800b6c80();
    kind = rd32(sonic + 848);
    cpu.r[3] = sonic; cpu.r[4] = 0x8086ed38u; f_800b6d78();
  }
  cpu = before;
  return kind;
}
/* The color of the trail he leaves as a ball, which the game has among Sonic's numbers: its blue is gold in his. */
uint32_t super_sonic_trail(uint32_t sonic, uint32_t color) {
  uint32_t r = color >> 24, g = color >> 16 & 255, b = color >> 8 & 255, gold = b * 85 / 100;
  if (b <= r || !super_sonic_is(sonic)) return color;
  return b << 24 | (gold > g ? gold : g) << 16 | r << 8 | (color & 255);
}
/* The spray he raises from the water comes from his feet, at `place`. Flying he lies forward, with his feet behind him: there it comes from behind them, against the way he goes. */
int super_flight_on(void);
#define SS_WAKE_BEHIND 0.6f
void super_sonic_wake(uint32_t sonic, uint32_t place) {
  float way[3], at, speed = 0;
  if (!super_sonic_is(sonic) || !super_flight_on()) return;
  for (int i = 0; i < 3; i++) { uint32_t bits = rd32(sonic + 368 + i * 4); memcpy(&way[i], &bits, 4); speed += way[i] * way[i]; }
  speed = __builtin_sqrtf(speed);
  if (!(speed > 1)) return;
  for (int i = 0; i < 3; i++) { uint32_t bits = rd32(place + i * 4); memcpy(&at, &bits, 4); at -= way[i] / speed * SS_WAKE_BEHIND; memcpy(&bits, &at, 4); wr32(place + i * 4, bits); }
}
/* The particles he leaves have a color of their own on top of their texture's. The game's effects don't say whose they are, but it starts or moves his in his own update, so those are marked there, by where each is in its memory. */
/* Also marked is what is his but not Super Sonic's own, which isn't drawn while he is held still: the dust of the run he was in would hide him. */
static unsigned char super_sonic_marks[0x4000000 / 32];
enum { SS_GOLD = 1, SS_HIS = 2 };
static int super_sonic_updates, super_sonic_draws, super_sonic_stills;
void super_sonic_leads(uint32_t sonic) { super_sonic_updates = !sonic ? 0 : super_sonic_is(sonic) ? SS_GOLD | SS_HIS : SS_HIS, super_sonic_stills = sonic && super_sonic_holds(sonic); }
/* Held still as he changes, he leaves no dust of the run he was in: of what he starts then, only what is Super Sonic's is known to the game. */
int super_sonic_starts_effect(uint32_t effect, int known) { return known && (!super_sonic_stills || (effect >= SS_AURA && effect <= SS_BOOST)); }
int super_sonic_marked(uint32_t effect, int drawn) {  /* Whether it is not to be drawn. */
  uint32_t mark = (effect - 0x90000000u) / 32;
  if (mark >= sizeof super_sonic_marks) { if (drawn) super_sonic_draws = 0; return 0; }
  if (!drawn) { super_sonic_marks[mark] = super_sonic_updates & (super_sonic_own ? SS_GOLD : SS_GOLD | SS_HIS); return 0; }
  super_sonic_draws = super_sonic_marks[mark] & SS_GOLD;
  return (super_sonic_marks[mark] & SS_HIS) && super_sonic_changed() > 0 && !super_sonic_fights();
}
void super_sonic_particle(uint32_t color) {
  float part[3];
  if (!super_sonic_draws) return;
  for (int i = 0; i < 3; i++) { uint32_t bits = rd32(color + i * 4); memcpy(&part[i], &bits, 4); }
  if (!(part[2] > part[0])) return;
  float gold[3] = {part[2], part[2] * 0.85f > part[1] ? part[2] * 0.85f : part[1], part[0]};
  for (int i = 0; i < 3; i++) { uint32_t bits; memcpy(&bits, &gold[i], 4); wr32(color + i * 4, bits); }
}
/* A blow meant for him, a message whose first word is who gave it: that one takes the damage instead, as if they had touched. Not a boss, whose fight goes by its own steps, nor one just struck. */
void super_sonic_strikes(uint32_t object, uint32_t sonic, uint32_t message) {
  enum { CONTACT = SS_KEPT + 128 };
  uint32_t who = rd32(message), since = rd32(0x80761844) - super_sonic_struck_at;
  if (!super_sonic_is(sonic) || super_sonic_fights() || (who == super_sonic_struck && since < 30)) return;
  uint32_t kept[13], lr = cpu.lr, ctr = cpu.ctr;
  for (int i = 0; i < 13; i++) kept[i] = cpu.r[i];
  for (int i = 0; i < 40; i += 4) wr32(CONTACT + i, 0);
  wr32(CONTACT, who);
  for (int i = 0; i < 12; i += 4) wr32(CONTACT + 28 + i, rd32(message + 80 + i));  /* The name of what was hit. */
  cpu.r[3] = object; cpu.r[4] = CONTACT; f_800fbe9c();
  for (int i = 0; i < 13; i++) cpu.r[i] = kept[i];
  cpu.lr = lr; cpu.ctr = ctr;
}
/* The modern Sonic has 50 rings, whether he had lost them all as Super Sonic or not: he changes when the player presses the top button, on the ground or in the air, while the stage's clock runs. Its time waits for him. */
/* That button also takes him along a line of rings, which goes first: he changes only if some frames later he isn't on one. */
enum { SS_TOP_BUTTON = 0x400, SS_WAITS = 4, SS_GIVES_UP = 20 };
static int super_sonic_pressed(uint32_t sonic) {
  static int was;
  int held = modern_controls_rings_held(), pressed = held && !was;
  was = held;
  if (modern_controls_on()) return pressed && rd8(sonic + 180) && rd8(sonic + 181);  /* While the player has him. */
  Cpu before = cpu;
  cpu.r[3] = sonic; cpu.r[4] = SS_TOP_BUTTON; f_80096cac();
  pressed = cpu.r[3] != 0;
  cpu = before;
  return pressed;
}
/* A quick-time event is going on: he is in a trick jump, by the game's name for what he does, also between its buttons; or, in any other, a button to press shows. The same button can be asked for there, and changing would hold him still and spoil it. */
int pad_icons_quick_time(void);
static int super_sonic_quick_time(uint32_t sonic) {
  Cpu before = cpu;
  cpu.r[3] = sonic; f_800976b8();
  uint32_t name = cpu.r[3];  /* Short ones are kept after their length, and long ones elsewhere. */
  cpu = before;
  name = rd8(name) & 0x80 ? rd32(name + 8) : name + 1;
  if (rd32(name) == 0x54726963u && rd8(name + 4) == 0x6b) return 1;  /* Trick... */
  return pad_icons_quick_time();
}
static void super_sonic_changes(uint32_t sonic, uint32_t passed, float step) {
  static int asked;  /* How many frames ago the button was pressed, from 1 on. */
  float seconds = super_sonic_changed();
  int ready = !(seconds > 0) && rd32(SS_FORM) == SS_PLAIN && !rd32(SS_LEFT) && super_sonic_on() && super_sonic_in() && !super_sonic_away() && (int32_t)rd32(sonic + SS_RINGS) >= SS_FIRST_RINGS && passed && passed <= 10 && !super_sonic_quick_time(sonic);
  super_ready_at(ready, step);
  if (!ready || asked > SS_GIVES_UP) asked = 0;
  if (super_sonic_pressed(sonic) && ready) asked = 1;
  else if (asked) asked++;
  if (seconds > 0) {
    if (!(step > 0 && step < 0.1f)) step = 0;
    if (super_sonic_holds(sonic)) {
      uint32_t time = rd32(0x80761848);  /* The stage's time, in seconds. */
      float spent;
      memcpy(&spent, &time, 4), spent -= step, memcpy(&time, &spent, 4);
      wr32(0x80761848, time);
    }
    seconds += step;
    if (rd32(SS_FORM) != SS_SUPER && seconds >= SUPER_CHANGE_BURST) {
      wr32(SS_FORM, SS_SUPER), wr32(SS_SPENT, 0), wr32(SS_PACE, ~0u);
      Cpu before = cpu;  /* It sounds, and shakes the picture, as his boost does when it starts. */
      cpu.r[3] = 0xa9050700u; cpu.r[4] = 0; f_800bf004();
      cpu = before;
    }
    if (seconds >= SUPER_CHANGE_SECONDS) seconds = 0;
  } else if (asked >= SS_WAITS && super_sonic_stands())
    asked = 0, seconds = super_sonic_fights() ? SUPER_CHANGE_SHORT : 0.001f;
  uint32_t bits;
  memcpy(&bits, &seconds, 4);
  wr32(SS_CHANGE, bits);
  super_change_at(seconds > 0 ? seconds : -1);
}
static void super_sonic_step(uint32_t sonic, float step) {
  if (rd32(sonic) != SS_SONIC) { super_sonic_seen(0); super_change_at(-1); super_leaves_at(-1); super_wall_at(-1); return; }
  if (rd32(SS_FORM) != SS_SUPER && rd32(SS_FORM) != SS_PLAIN) {  /* A saved state from before he had rings to spend. */
    wr32(SS_FORM, SS_PLAIN), wr32(SS_SPENT, 0);
  }
  if (rd32(SS_LIGHT_KNOWN) != SS_SUPER) wr32(SS_LIGHT_KNOWN, SS_SUPER), wr32(SS_LIGHT, ~0u), wr32(SS_LEFT, 0), wr32(SS_CHANGE, 0);
  uint32_t left = rd32(SS_LEFT), passed = rd32(0x80761844) - rd32(SS_CLOCK);
  super_sonic_changes(sonic, passed, step);
  super_sonic_boosted = modern_boost_running(sonic) ? 0 : super_sonic_boosted + (step > 0 && step < 0.1f ? step : 0);
  float walled = super_sonic_walled();
  super_sonic_wall_is(walled > 0 ? walled + (step > 0 && step < 0.1f ? step : 0) : 0);
  float changed = super_sonic_changed();
  if (super_sonic_is(sonic)) super_sonic_spends(sonic, modern_boost_running(sonic)), left = rd32(SS_LEFT);
  else wr32(SS_CLOCK, rd32(0x80761844)), left = passed < left ? left - passed : 0, wr32(SS_LEFT, left);
  int is = super_sonic_is(sonic);
  if (is) left = 0;
  super_sonic_waits(super_sonic_holds(sonic));
  super_sonic_seen(is);
  const float leaves = left ? (float)(SS_LEAVES - left) / 60 : -1;  /* How long he has been going back to being Sonic. */
  super_leaves_at(leaves);
  super_sonic_looks(is || (left && leaves < SUPER_LEAVES_FLASH));
  /* His gold leaves him as he goes back, and comes over him in the burst. */
  super_sonic_leaves(left ? leaves / SUPER_LEAVES_FLASH : is && changed > 0 ? 1 - (changed - SUPER_CHANGE_BURST) / 0.2f : 0);
  super_sonic_pace(sonic, is);
  if (rd32(SS_FLAMES_KNOWN) != SS_SUPER) wr32(SS_FLAMES_KNOWN, SS_SUPER), wr32(SS_FLAMES, ~0u);
  if (!is && !left && (rd32(SS_KEPT) != sonic || (rd32(SS_KEPT + 4) == ~0u && rd32(SS_KEPT + 8) == ~0u && rd32(SS_FLAMES) == ~0u && rd32(SS_LIGHT) == ~0u))) return;
  uint32_t kept[13], lr = cpu.lr, ctr = cpu.ctr;
  double f[14], p[14];
  for (int i = 0; i < 14; i++) f[i] = cpu.f[i], p[i] = cpu.p[i];
  for (int i = 0; i < 13; i++) kept[i] = cpu.r[i];
  if (rd32(SS_KEPT) != sonic) { wr32(SS_KEPT, sonic); wr32(SS_KEPT + 4, ~0u); wr32(SS_KEPT + 8, ~0u); wr32(SS_FLAMES, ~0u); wr32(SS_LIGHT, ~0u); }
  super_sonic_effect(sonic, SS_KEPT + 4, SS_AURA, is, 0);
  super_sonic_effect(sonic, SS_LIGHT, SS_BURST, (left && leaves < 0.4f) || (is && changed > 0), 0);
  if (is) { cpu.r[3] = sonic; cpu.f[1] = cpu.p[1] = 1000; f_80111784(); }  /* His bar is always full. */
  super_sonic_effect(sonic, SS_KEPT + 8, SS_BOOST, is && modern_boost_running(sonic), 1);
  /* The flames he gathers for his charge at Dark Gaia (f_803adf28), for as long as he boosts. */
  super_sonic_effect(sonic, SS_FLAMES, SS_CHARGE, is && modern_boost_running(sonic), 0);
  cpu.r[3] = sonic; f_800b0ef4();
  super_sonic_moves((float)cpu.f[1], modern_boost_running(sonic));
  for (int i = 0; i < 13; i++) cpu.r[i] = kept[i];
  for (int i = 0; i < 14; i++) cpu.f[i] = f[i], cpu.p[i] = p[i];
  cpu.lr = lr; cpu.ctr = ctr;
}
"""
# (function, text the hook follows, the hook, what it needs before the functions).
HOOKS = [
    # Which of his six pairs of hands are shown, a bit each from the one in r3's third word on.
    ("f_801f3ff0", "if (1) { cpu.lr = 0x801f4040u; f_801f42f8(); }\n", "cpu.r[3] = super_sonic_hands(cpu.r[3], rd32(cpu.r[30] + 8));", "uint32_t super_sonic_hands(uint32_t shown, uint32_t first);"),
    # The shadow of who is played is drawn from here to there, with the model in r30; and a piece of a model, in r3, is about to be. Each
    # is asked about when he is drawn, and not for his shadow, which had all his hands at once.
    ("f_800940cc", "if (1) { cpu.lr = 0x8009431cu; f_804a7cf0(); }\n", "modern_shadow_of(cpu.r[30]);", "void modern_shadow_of(uint32_t model);"),
    ("f_800940cc", "if (1) { cpu.lr = 0x800943b4u; f_80093dd4(); }\n", "modern_shadow_of(0);", "void modern_shadow_of(uint32_t model);"),
    ("f_804a7cd0", "cpu.r[12] = rd32((cpu.r[13] + -2824));\n", "if (modern_shadow_hides(cpu.r[3])) { cpu.r[3] = 0; return; }", "int modern_shadow_hides(uint32_t piece);"),
    # A step of Sonic's, in r31, may have to be heard, on whatever is under him: not while he flies.
    ("f_800e7cf0", "wr32((cpu.r[30] + 108), double_to_single(cpu.f[1]));\n", "if (super_sonic_is(cpu.r[31]) && super_flight_on()) goto L_800e7ea0;", "int super_sonic_is(uint32_t sonic); int super_flight_on(void);"),
    # The results show the rank, in r4, and he reacts to it.
    ("f_80296ea8", "cpu.r[31] = cpu.r[3] | cpu.r[3];\n", "super_victory_rank((int32_t)cpu.r[4]);", "void super_victory_rank(int rank);"),
    # Which of Sonic's three reactions the game has under Super Sonic's: always the second, as in the third, on his knees, it moves his feet afterwards.
    ("f_80296ea8", "if (1) { cpu.lr = 0x80296eccu; f_80296e58(); }\n", "if (super_sonic_shown() && cpu.r[3] == 2) cpu.r[3] = 1;", "int super_sonic_shown(void);"),
    # A folder of files is about to be listed: it is in r30.
    ("f_800410dc", "cpu.r[30] = cpu.r[5] | cpu.r[5];\n", "super_sonic_opens(cpu.r[30]);", "void super_sonic_opens(uint32_t folder);"),
    # Sonic's update, near its end: he is in r31.
    ("f_800a5138", "L_800a5244:;\n", "super_sonic_step(cpu.r[31], (float)single_to_double(rd32(cpu.r[28])));", "#include <string.h>\n" + CHANGE + "int modern_controls_on(void); int modern_controls_rings_held(void); void f_80096cac(void); void super_ready_at(int ready, float seconds); void super_change_at(float seconds); void super_leaves_at(float seconds); void super_wall_at(float seconds); int super_sonic_stands(void); void super_sonic_waits(int does); int super_sonic_on(void); void super_sonic_moves(float speed, int boosts); void super_sonic_seen(int is); void super_sonic_looks(int super); void super_sonic_leaves(float part); int super_sonic_in(void); int super_sonic_away(void); int super_sonic_fights(void); int modern_boost_running(uint32_t sonic);" + EFFECTS),
    # Before that, what moves him: nothing does while he changes into Super Sonic.
    ("f_800a5138", "if (1) { cpu.lr = 0x800a516cu; f_800b36ac(); }\n", "if (super_sonic_holds(cpu.r[31]) || super_sonic_kept_at_wall(cpu.r[31])) goto L_800a5244;", "int super_sonic_holds(uint32_t sonic); int super_sonic_kept_at_wall(uint32_t sonic);"),
    # The state of having run into a wall, in r30, begins for Sonic in r31, hard or not so hard: it has started its movement, and is
    # about to throw him back, as fast as its word at 100 says, with a cry. Then its turn each frame.
    *[("f_8014bd8c", f"if (1) {{ cpu.lr = {back}u; f_80096fa0(); }}\n", "if (super_sonic_meets_wall(cpu.r[31], 1)) { wr32(cpu.r[30] + 100, 0); goto L_8014bf10; }", "int super_sonic_meets_wall(uint32_t sonic, int hard);")
      for back in ("0x8014be7c", "0x8014bee0")],
    ("f_802cdedc", "if (1) { cpu.lr = 0x802cdfc8u; f_80096fa0(); }\n", "if (super_sonic_meets_wall(cpu.r[31], 0)) wr32(cpu.r[30] + 100, 0);", "int super_sonic_meets_wall(uint32_t sonic, int hard);"),
    ("f_8014c25c", "if (1) { cpu.lr = 0x8014c290u; f_8014cbd0(); }\n", "if (super_sonic_off_wall(cpu.r[31], cpu.r[30])) goto L_8014c38c;", "int super_sonic_off_wall(uint32_t sonic, uint32_t state);"),
    ("f_802cdff0", "if (1) { cpu.lr = 0x802ce028u; f_8014cbd0(); }\n", "if (super_sonic_off_wall(cpu.r[30], cpu.r[31])) goto L_802ce10c;", "int super_sonic_off_wall(uint32_t sonic, uint32_t state);"),
    # Touching a wall begins that state again, each frame in which he is held there, and in the next: once is enough.
    ("f_800fb548", "if (1) { cpu.lr = 0x800fb564u; f_800fab34(); }\n", "if (super_sonic_leaves_wall(cpu.r[3])) goto L_800fb5a0;", "int super_sonic_leaves_wall(uint32_t sonic);"),
    # Something would hurt Sonic (in r3), at once or a little: the answer 0 is that it doesn't.
    ("f_8011c690", "cpu.r[30] = cpu.r[6] | cpu.r[6];\n", "if (super_sonic_safe(cpu.r[27])) { cpu.r[3] = 0; goto L_8011c918; }", "int super_sonic_safe(uint32_t sonic);"),
    # Something touches Sonic, who is in r3 and then in r30: what he attacks takes the damage.
    ("f_800fbe9c", "if (1) { cpu.lr = 0x800fbed4u; f_800fab34(); }\n", "int touched = super_sonic_touches(cpu.r[3], cpu.r[29], 0);", "int super_sonic_touches(uint32_t sonic, uint32_t message, int answered);"),
    ("f_800fbe9c", "L_800fc018:;\n", "if (touched) super_sonic_touches(cpu.r[30], 0, 1);", "int super_sonic_touches(uint32_t sonic, uint32_t message, int answered);"),
    ("f_800fae18", "if (1) { cpu.lr = 0x800fae3cu; f_800fab34(); }\n", "super_sonic_strikes(cpu.r[30], cpu.r[3], cpu.r[31]);", "void super_sonic_strikes(uint32_t object, uint32_t sonic, uint32_t message);"),
    # How fast he can go (into f31), for Sonic in r30, who boosts when r31 isn't 0.
    ("f_801128bc", "L_801129a0:;\n", "if (super_sonic_is(cpu.r[30])) cpu.f[31] = cpu.p[31] = super_sonic_speed((float)cpu.f[31], (int32_t)rd32(cpu.r[30] + 3460), cpu.r[31] != 0);",
     "int super_sonic_is(uint32_t sonic); float super_sonic_speed(float usual, int rings, int boosts);"),
    # Sonic, in r31, moves: by foot, along a path and on rails. The kind of his attack goes to what looks for obstacles.
    *[(function, f"if (1) {{ cpu.lr = {back}u; f_800b6e64(); }}\n", "cpu.r[3] = super_sonic_rams(cpu.r[31], cpu.r[3]);", "uint32_t super_sonic_rams(uint32_t sonic, uint32_t kind);")
      for function, back in (("f_8009b71c", "0x8009b950"), ("f_8009b71c", "0x8009bad8"), ("f_8015022c", "0x801506c8"), ("f_8015022c", "0x801507c4"),
                             ("f_801b6e54", "0x801b7208"), ("f_801b89a0", "0x801b8cbc"), ("f_801b89a0", "0x801b8e44"))],
    # A new piece of the trail he leaves, in r27, has its color in r0. He is in r31.
    ("f_803045fc", "cpu.r[0] = cpu.r[5] | cpu.r[0];\n", "cpu.r[0] = super_sonic_trail(cpu.r[31], cpu.r[0]);", "uint32_t super_sonic_trail(uint32_t sonic, uint32_t color);"),
    # The spray from the water, as he runs on it and as he boosts: where it goes is at r1+16, for Sonic in r31.
    *[(function, "cpu.r[4] = cpu.r[1] + (uint32_t)(16);\n", "super_sonic_wake(cpu.r[31], cpu.r[1] + 16);", "void super_sonic_wake(uint32_t sonic, uint32_t place);")
      for function in ("f_803ba084", "f_8030da28")],
    # What goes with Sonic, in r31, is updated from here to there: his effects are started and moved then. An effect, in r3, is
    # started or moved; one, in r31, is drawn; and one of its particles is, with its color where r28 points.
    ("f_800fa384", "L_800fa464:;\n", "super_sonic_leads(cpu.r[31]);", "void super_sonic_leads(uint32_t sonic);"),
    ("f_800fa384", "L_800fa514:;\n", "super_sonic_leads(0);", "void super_sonic_leads(uint32_t sonic);"),
    ("f_8020acfc", "if (1) { cpu.lr = 0x8020ad50u; f_8028d710(); }\n", "cpu.r[3] = super_sonic_starts_effect(cpu.r[28], cpu.r[3]);", "int super_sonic_starts_effect(uint32_t effect, int known);"),
    ("f_80191a50", "cpu.r[0] = rd32((cpu.r[3] + 364));\n", "super_sonic_marked(cpu.r[3], 0);", "int super_sonic_marked(uint32_t effect, int drawn);"),
    ("f_801913f0", "cpu.r[31] = cpu.r[3] | cpu.r[3];\n", "if (super_sonic_marked(cpu.r[31], 1)) goto L_80191668;", "int super_sonic_marked(uint32_t effect, int drawn);"),
    ("f_8048bf54", "cpu.r[28] = cpu.r[6] | cpu.r[6];\n", "super_sonic_particle(cpu.r[28]);", "void super_sonic_particle(uint32_t color);"),
    # A stage or a new try starts, for Sonic in r31, once the modern boost has his bar ready.
    ("f_80111584", "if (1) { cpu.lr = 0x801115c4u; f_8011fcbc(); }\n", "super_sonic_starts(cpu.r[31]);", "void super_sonic_starts(uint32_t sonic);"),
    # The HUD's count of rings is less than before: no jolt nor red numbers, as when he is hurt, for those he spends.
    ("f_802ec1b8", "L_802ec26c:;\n", "if (super_sonic_shown()) goto L_802ec2ac;", "int super_sonic_shown(void);"),
    # A model like his, in r3, is about to be moved: f30 is how fast its movement is played.
    ("f_80085268", "cpu.r[31] = cpu.r[4] | cpu.r[4];\n", "cpu.f[30] = super_sonic_steps(cpu.r[3], (float)cpu.f[30]);", "float super_sonic_steps(uint32_t model, float rate);"),
    # The pose of a model like his is worked out, after the port's kick: the model is in r30, and r31 points to the frame's length.
    ("f_80085268", "cpu.r[0] = (uint32_t)(40);\n", "super_sonic_pose(cpu.r[30], (float)single_to_double(rd32(cpu.r[31])));", "void super_sonic_pose(uint32_t model, float seconds);"),
]


def add_hooks(folder):
    """Changes the functions in a folder of generated code. Returns what it did, or None when
    they aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    texts = {}
    for function, place, hook, needs in HOOKS:
        start = f"\nvoid {function}(void) {{"
        found = [path for path, text in before.items() if start in text]
        if len(found) != 1:
            return None
        path = found[0]
        if path not in texts:
            texts[path] = "".join(line for line in before[path].splitlines(True) if not line.startswith(MARK))
        text = texts[path]
        begin = text.index(start)
        end = text.index("\n}\n", begin)
        body = text[begin:end]
        if body.count(place) != 1 or text.count(INCLUDE) != 1:
            return None
        text = text[:begin] + body.replace(place, f"{place}{MARK} {hook}\n") + text[end:]
        texts[path] = text.replace(INCLUDE, INCLUDE + "".join(f"{MARK} {line}\n" for line in needs.strip().splitlines()))
    for path, text in texts.items():
        if text != before[path]:  # A file left as it was isn't built again.
            path.write_text(text)
    return f"{', '.join(path.name for path in texts)}: Super Sonic's looks and effects for the modern Sonic"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
