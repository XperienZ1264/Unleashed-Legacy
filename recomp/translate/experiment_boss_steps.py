"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the bosses at any frame rate. Most of a boss keeps
the time by itself, but some of its amounts are fixed for a frame at 30 a second: the speed its
animations play at, how fast it speeds up and turns, how long until the next shot. At 60 those
were twice as fast. experiment_fps.py calls scale_bosses, which scales each by the frame's step.

An amount is named by the function that adds it and the field it is added to, with how many times
the function does it, so a function that isn't as expected is left alone and said so.
"""
import re

STEP = "(single_to_double(rd32((cpu.r[13] + -32496))) * 0.5)"  # 1 at 30 frames a second, 0.5 at 60.
MARK = "/* experiment_boss_steps */"
# Adds one stored vector to another (what f_c0002a30 does with r3 and r4), but only a step of it.
ADD = "f_c0002a30(); }"
ADD_STEP = ("for (int i = 0; i < 12; i += 4) wr32(cpu.r[3] + i, double_to_single((double)(float)("
            f"single_to_double(rd32(cpu.r[3] + i)) + single_to_double(rd32(cpu.r[4] + i)) * {STEP}))); }}")
DECLARED = "extern unsigned int frame_limit_ticks(void); extern void boss_opening(void);"

# Decimal fields: `field += amount` and `field -= amount` take the amount times the step, and
# `field *= amount` the amount to the power of the step.
FIELDS = [
    # Every animated object with two motions: how much of the new pose is in, as it changes.
    ("802e2270", 300, 1), ("802e260c", 300, 1), ("800160c4", 288, 1), ("80016330", 288, 1),
    # Egg Dragoon: how it speeds up, falls and turns (its speeds are for a frame at 30).
    ("c0149b44", 2348, 1), ("c0149b74", 2348, 1), ("c0149ba4", 2348, 2), ("c0149c08", 3704, 2),
    ("c01499e8", 3704, 1),
    ("c0149c6c", 2340, 1), ("c014ad2c", 3972, 1), ("c014b950", 2340, 2), ("c014b9a4", 2340, 2),
    ("c0151448", 112, 1),   # Its camera, on the way from one place to the next.
    ("c014ee0c", 3128, 1), ("c014ff7c", 3080, 1),  # Its ice, growing.
    # Dark Gaia Phoenix: its tilt, its speed, the wait between feathers and the light of its shield.
    ("c01681cc", 3136, 3), ("c01684e0", 3136, 1), ("c0169328", 2528, 1), ("c01697b4", 2528, 3),
    ("c01698bc", 2528, 3), ("c01732c8", 2528, 1), ("c0173e50", 2528, 1), ("c0169e08", 3812, 1),
    ("c016d098", 2564, 1), ("c016d774", 2564, 1), ("c016de4c", 2736, 1),
    ("c0175484", 1392, 1), ("c0175800", 1340, 1),   # The wave it sends out, and how long it lasts.
    # Egg Lancer: its place across the road, its turn, and how it slows down as it is hit.
    ("c01cc6a4", 2624, 1), ("c01cc608", 3136, 1), ("c01d1de0", 2624, 4), ("c01d3748", 2624, 2),
    ("c01d227c", 2608, 2), ("c01d227c", 2628, 2),
    ("c01d3b78", 2608, 1), ("c01d4078", 124, 1), ("c01d8648", 1384, 1),
    ("c0137cd0", 32, 1), ("c0136d38", 168, 1), ("c01ccb20", 2656, 1),
    ("c013ecec", 96, 1),  # Shots sent out in a turning pattern (Egg Lancer's, in the tunnel): how far it has turned.
    # Egg Beetle: how fast it gains and loses speed along the road, and slows down when it is hit.
    ("c0159d2c", 3196, 1), ("c015a19c", 3196, 4), ("c015bf80", 3196, 2), ("c015c3c0", 3196, 3),
    ("c015cadc", 3196, 1), ("c015cb98", 3196, 1), ("c015cd94", 3196, 1), ("c015d008", 3196, 1),
    ("c015abe8", 3196, 1), ("c015b07c", 3196, 1), ("c015b510", 3196, 1), ("c0136e24", 168, 1),
    # Its guided missiles: how they bob, line up with the road and dash at the player.
    ("c0162e60", 1444, 1), ("c0162e60", 2132, 1), ("c01633a8", 2128, 2),
    ("c0163568", 1440, 2), ("c0163568", 2128, 1),
    ("c015fa20", 1552, 1), ("c0160240", 1556, 1),  # The cubes it throws: how they roll and come down.
    # Egg Devil Ray (Egg Raybird, in the game): how it goes from side to side.
    ("c01ad2fc", 2848, 2), ("c01ad6c4", 2848, 3), ("c01adb08", 2848, 2), ("c01ae9d8", 2848, 2),
    # Gaia Colossus and the Dark Gaia it fights (Sonic Shrine Robo and Dark Gaia First, in the game): how
    # the Colossus eases as it dodges, how far each is in the grapple, and Dark Gaia's next blow, as it blends in.
    ("c022c8fc", 1396, 1), ("c023140c", 92, 1), ("c01a770c", 96, 1), ("c01a66f8", 3920, 1),
    # That fight's camera, on the way from one place to the next: one function, and its ways in by a jump table.
    *((name, 168, 1) for name in ("c0233294", "c0233318", "c0233384", "c02333dc", "c0233434", "c023348c", "c02334e4", "c023353c")),
    # The hands Dark Gaia throws on the way to its eye (Flying Hand, in the game): how they turn to the player
    # as they fall, and how the dome they burst into grows, on its three sides.
    ("c006a000", 2704, 1), ("c006a7c8", 1232, 1), ("c006a7c8", 1236, 1), ("c006a7c8", 1240, 1),
]
# Whole fields that lose or gain one a frame: they do it as often as at 30.
COUNTS = [
    ("c01d2948", 96, 1),  # Egg Lancer, before it takes off again.
    ("c01d8d78", 1308, 1),  # Its fire balls' trail.
    ("c018598c", 568, 1), ("c01897dc", 520, 1),  # Dark Moray's ice bombs and breath, as they go.
    # Egg Beetle: the time between its shots and moves, and how long it flashes when it is hit.
    ("c0159a9c", 3220, 1), ("c015c3c0", 3176, 1), ("c01581c0", 3188, 1), ("c0158da0", 2484, 1),
    ("c015a19c", 3176, 1), ("c015cf88", 3176, 1),
    ("c01630d8", 2144, 1), ("c01633a8", 2144, 1), ("c016052c", 1540, 1),  # Its missiles and its cubes.
    # Egg Devil Ray: how long it flashes, and stays still, when it is hit.
    ("c01ab188", 2588, 1), ("c01aa434", 2808, 1),
    # Gaia Colossus: how long it waits. Dark Gaia: from one blow to the next, and its effects.
    ("c022ce5c", 1540, 1), ("c01a7090", 116, 1), ("c01a3c78", 3848, 1),
]
LOAD = "single_to_double(rd32((cpu.r[{}] + {})))"


def eased_text(share):
    """For something that goes a share of what is left each frame: the share, and it for a step."""
    return share, f"(1.0 - pow(1.0 - {share}, {STEP}))"


def eased(register, field):
    return eased_text(LOAD.format(register, field))


# The same, for a share that is already in f1 as something of the game's is called.
EASED_F1 = f"cpu.f[1] = 1.0 - pow(1.0 - cpu.f[1], {STEP}); "
MOTION_SPEED = "single_to_double(rd32((cpu.r[31] + 204)))"
TEXTS = [
    # An object's own animation, and that of one with a single motion: their speed, a frame.
    ("c01e89c4", MOTION_SPEED, f"({MOTION_SPEED} * {STEP})", 2),
    ("c01dd0e8", MOTION_SPEED, f"({MOTION_SPEED} * {STEP})", 2),
    # Gaia Colossus has its own: the same speed, and how far it moves each frame as it lunges and goes back.
    # It counts the frames left, and may have none (its speed is then a division by zero): what is left is kept in parts of a frame.
    ("c022aa28", LOAD.format(4, 804), f"({LOAD.format(4, 804)} * {STEP})", 1),
    ("c022ce5c", "cpu.r[3] = rd32((cpu.r[31] + 1536));\ncpu.r[0] = cpu.r[3] + (uint32_t)(-1);",
     "static double lunge_left, lunge_step; static uint32_t lunge_kept;\ncpu.r[3] = rd32((cpu.r[31] + 1536));\n"
     "if (cpu.r[3] != lunge_kept || lunge_left > cpu.r[3]) lunge_left = (int32_t)cpu.r[3];\n"
     f"lunge_step = fmin({STEP}, lunge_left);\ncpu.r[0] = lunge_left > 0 ? (uint32_t)ceil(lunge_left - lunge_step) : (uint32_t)-1;\n"
     "lunge_left -= lunge_step; lunge_kept = cpu.r[0];", 1),
    ("c022ce5c", "f_c00025f4(); }", "f_c00025f4(); for (int i = 0; i < 12; i += 4) wr32(cpu.r[1] + 16 + i, double_to_single((double)(float)("
     "single_to_double(rd32(cpu.r[1] + 16 + i)) - single_to_double(rd32(cpu.r[31] + 1520 + i)) * (1.0 - lunge_step)))); }", 1),
    # Egg Dragoon: one chance in so many, each frame, of an attack and of another shot.
    ("c014a5e0", "cpu.r[4] = rd32((cpu.r[31] + 3040));", f"cpu.r[4] = (uint32_t)(rd32((cpu.r[31] + 3040)) / {STEP});", 1),
    ("c014afe4", "cpu.r[4] = rd32((cpu.r[30] + 3080));", f"cpu.r[4] = (uint32_t)(rd32((cpu.r[30] + 3080)) / {STEP});", 1),
    # Egg Lancer's opening: the modern Sonic is kept from running past it (runtime/boost_bar.h).
    ("c01d0564", "f_c01d0544(); }", "f_c01d0544(); }\nboss_opening();", 1),
    # The bosses that run along a path (Egg Lancer, Egg Beetle): how fast they gain or lose speed,
    # step back, tilt and straighten up. At 60 Egg Lancer was in place, and shot, in half the time.
    ("c013754c", "(cpu.f[0] + cpu.f[1])", f"(cpu.f[0] + cpu.f[1] * {STEP})", 2),
    # As Egg Lancer flies ahead, that starts from zero every frame, so all of it is what a frame adds
    # to its place. Only there: Egg Beetle adds the same field once, at the end of a move, and with
    # half of it (as c0137e60 had it for both) it jumped to another place.
    ("c01ce878", LOAD.format(31, 4), f"({LOAD.format(31, 4)} / {STEP})", 1),
    ("c01ce878", "f_c0137e60(); }", f"wr32(cpu.r[3] + 40, double_to_single((double)(float)({LOAD.format(3, 40)} * {STEP}))); f_c0137e60(); }}", 1),
    ("c0137a48", *eased(31, 28), 1), ("c0137d58", *eased(31, 60), 1), ("c0137600", *eased(31, 60), 4),
    ("c01d3b78", LOAD.format(31, 2608) + ";\n if (1) { cpu.lr", f"{LOAD.format(31, 2608)} * {STEP};\n if (1) {{ cpu.lr", 1),
    # A laser that sweeps from side to side and up and down: how far it turns each frame.
    ("c013b1c4", "(cpu.f[2] + cpu.f[0])", f"(cpu.f[2] + cpu.f[0] * {STEP})", 1),
    # The rocks it shakes loose move with it and drop back a set distance each frame: at 60 they were
    # left behind in half the time and none came down on it, so its shield stayed up.
    ("c02602e0", "cpu.f[1] = cpu.p[1] = (double)(float)cpu.f[0];\ncpu.r[3] = cpu.r[24] + (uint32_t)(608);",
     f"cpu.f[1] = cpu.p[1] = (double)(float)(cpu.f[0] * {STEP});\ncpu.r[3] = cpu.r[24] + (uint32_t)(608);", 1),
    # Dark Moray: how far it may turn its head and body, and its wait, which ends on one exact count.
    ("c0179158", LOAD.format(31, 2540), f"({LOAD.format(31, 2540)} * {STEP})", 2),
    ("c0183c54", "cpu.r[4] + (uint32_t)(-1)", "cpu.r[4] - frame_limit_ticks()", 1),
    ("c0183c54", "if (!cr_bit(2)) { goto L_c0183c88; }",
     "if (!cr_bit(2) || !frame_limit_ticks()) { goto L_c0183c88; }", 1),
    # Things thrown at the player, moved by a stored speed that changes a little each frame: Egg
    # Dragoon's homing shots, and two kinds of pieces that fly off in an arc.
    ("c014dc94", ADD, ADD_STEP, 1), ("c014ecb4", ADD, ADD_STEP, 2),
    ("c0160240", ADD, ADD_STEP, 2), ("c0160240", "dispatch(m0_import[762]); }", EASED_F1 + "dispatch(m0_import[762]); }", 1),
    ("c01d8648", ADD, ADD_STEP, 2),
    # Egg Beetle: how it goes back to its place on the road, sideways and along it.
    ("c0137c34", "(cpu.f[31] * cpu.f[30])", f"(cpu.f[31] * (1.0 - pow(1.0 - cpu.f[30], {STEP})))", 1),
    ("c015cc24", *eased_text("single_to_double(rd32((cpu.r[3] + (int32_t)(int16_t)((m0_section[4] + 0x218dcu) & 0xffffu))))"), 2),
    ("c015d008", "f_c013753c(); }", f"cpu.f[1] = (double)(float)(cpu.f[1] * {STEP}); f_c013753c(); }}", 1),
    ("c0136fb4", *eased(31, 44), 4), ("c0137188", *eased(31, 44), 3),
    ("c015ba80", "cpu.r[5] + (uint32_t)(-1)", "cpu.r[5] - frame_limit_ticks()", 1),
    # Away from a player who stands still, at a set speed.
    *((name, LOAD.format(29, 132), f"({LOAD.format(29, 132)} * {STEP})", 2) for name in ("c0136c64", "c0136d38")),
    # Its guided missiles: how they rise, how they turn, and one puff of smoke a frame at 30.
    ("c01630d8", ADD, ADD_STEP, 1), ("c0162a68", "dispatch(m0_import[265]); }", EASED_F1 + "dispatch(m0_import[265]); }", 2),
    *((name, "cpu.r[31] = (uint32_t)(0);", "cpu.r[31] = !frame_limit_ticks();", 1) for name in ("c01625d0", "c01626c0")),
    ("c01626c0", "if (!cr_bit(2)) { goto L_c01628e0; }", "if (!cr_bit(2) || !frame_limit_ticks()) { goto L_c01628e0; }", 1),
    # Egg Devil Ray: how long it takes to be hit, to get back in place and to blow up, which is as long
    # as its animation there but was worked out from the frame's own length, so at 60 it was half.
    *((name, f"cpu.f[0] = cpu.p[0] = {LOAD.format(31, 2584)};", f"cpu.f[0] = cpu.p[0] = {LOAD.format(31, 2584)} / {STEP};", times)
      for name, times in (("c01ae6ec", 1), ("c01ae9d8", 2), ("c01aedd8", 1), ("c01aef0c", 1), ("c01af220", 1))),
    # How far it is thrown along the road meanwhile, how it speeds up there, and how it takes its place.
    *((name, "(cpu.f[1] + cpu.f[0])", f"(cpu.f[1] + cpu.f[0] * {STEP})", 1) for name in ("c01ae9d8", "c01aef0c")),
    *((name, "f_c0137454(); }", f"cpu.f[1] = (double)(float)(cpu.f[1] * {STEP}); f_c0137454(); }}", 1) for name in ("c01ae9d8", "c01aef0c")),
    ("c01abd28", "cpu.f[30] = cpu.f[2];", f"cpu.f[30] = (double)(float)(cpu.f[2] * {STEP});", 1),
    # The shots of Egg Devil Ray and Egg Lancer: how far one goes each frame.
    ("c013e430", "f_c00025f4(); }", "f_c00025f4(); for (int i = 0; i < 12; i += 4) wr32(cpu.r[1] + 16 + i, double_to_single((double)(float)("
     f"single_to_double(rd32(cpu.r[1] + 32 + i)) + single_to_double(rd32(cpu.r[31] + 576 + i)) * {STEP}))); }}", 1),
    # The bosses that run along a path: how they lean into its curves.
    ("c013666c", "dispatch(m0_import[265]); }", EASED_F1 + "dispatch(m0_import[265]); }", 3),
    # Dark Gaia Phoenix, pushed back: how far it goes, and what is left of its speed after a frame.
    ("c016e290", ADD, ADD_STEP, 2), ("c016e590", ADD, ADD_STEP, 1),
    ("c016e290", "cpu.f[1] = (double)(float)(cpu.f[1] / cpu.f[0]);", f"cpu.f[1] = (double)(float)pow(cpu.f[1] / cpu.f[0], {STEP});", 1),
    # How anything with a face turns towards something (Dark Gaia Phoenix, Egg Dragoon, Dark Moray and
    # some enemies): it speeds up a little each frame, to so many degrees a frame. At 60 it was twice as fast.
    ("c01dd920", "(cpu.f[0] + cpu.f[3])", f"(cpu.f[0] + cpu.f[3] * {STEP})", 1),
    ("c01dd920", "(cpu.f[1] - cpu.f[3])", f"(cpu.f[1] - cpu.f[3] * {STEP})", 1),
    ("c01dd9d4", LOAD.format(29, 1280), f"({LOAD.format(29, 1280)} * {STEP})", 1),
    ("c01dd9d4", LOAD.format(29, 1284), f"({LOAD.format(29, 1284)} * {STEP})", 1),
    # The camera of Dark Gaia Phoenix, which goes a share of the way round each frame.
    *((name, "dispatch(m0_import[395]); }", f"cpu.f[1] = 1.0 - pow(1.0 - cpu.f[1], {STEP}); dispatch(m0_import[395]); }}", 1)
      for name in ("c016a46c", "c016aa70", "c016b794")),
    # And of one more explosion as it is beaten.
    ("c014c2fc", "cpu.r[4] = (uint32_t)(3);\n if (1) { cpu.lr", f"cpu.r[4] = (uint32_t)(3 / {STEP});\n if (1) {{ cpu.lr", 2),
    # And how far one of those hands falls each frame.
    ("c006a000", "f_c000d9c4();", "cpu.f[1] *= %s; f_c000d9c4();" % STEP, 1),
    # Super Sonic against Dark Gaia: how he gains and loses speed as he flies, across and up. His speed there is
    # how far he goes each frame, already by the frame's length; what changes it must be by its length again.
    ("8038acc0", "f_80393884();", "cpu.f[2] *= %s; cpu.f[3] *= %s; f_80393884();" % (STEP, STEP), 2),
] + [
    # The balls of darkness it throws at him: how much each turns towards him a frame, how much nearer that takes it at the
    # end, and the tail behind it, which is the last 16 places it was at, a frame of the Wii apart.
    ("c01c4a50", at + "f_c0002a30(); }", at + "{ uint32_t to = cpu.r[3]; double was[3], step = %s;\n"
     "  for (int i = 0; i < 3; i++) was[i] = single_to_double(rd32(to + i * 4));\n"
     "  f_c0002a30();\n"
     "  if (step != 1) for (int i = 0; i < 3; i++) wr32(to + i * 4, double_to_single((float)(was[i] + (single_to_double(rd32(to + i * 4)) - was[i]) * step))); } }" % STEP, 1)
    for at in ("cpu.lr = (m0_code + 0x1c4c90u); ", "cpu.lr = (m0_code + 0x1c4cc4u); ", "cpu.lr = (m0_code + 0x1c4d08u); ")
] + [
    ("c01c4a50", "f_c002d58c();", "cpu.f[1] /= %s; f_c002d58c();" % STEP, 1),
    ("c01c4a50", "cpu.r[27] = (uint32_t)(15);", "cpu.r[27] = frame_limit_ticks() ? 15 : 0;", 1),
]
# Dark Gaia Phoenix, as the Werehog throws it down after the timed buttons: one shot of 155 frames
# in which the camera and both of them are moved to the ground between one frame and the next. On the
# Wii they start late, by 5 frames and by some 8, and keep it: the camera cuts, and they fall through
# the new picture and are somewhere else a moment later. With the modern game they are moved with the
# camera, and give the time back once Phoenix lies there. Only the pose shown
# changes: each keeps his own time, which the fight goes by.
SHOT = """/* The camera's frame in the shot, as it last was, and whether the Werehog is in it. */
double phoenix_shot = -1;
int phoenix_shot_werehog = 0;
int video_settings_modern(void);
/* What Phoenix's or the Werehog's frame is to show, where `after` is the first one on the ground. */
double phoenix_shot_frame(double own, double after) {
  double at = phoenix_shot;
  if (!video_settings_modern() || at < 103 || at > 150 || own < at - 12 || own > at + 8) return own;
  return own + (at - 103 + after - own) * (at < 125 ? 1 : (150 - at) / 25);
}
double phoenix_shot_camera(double at, double first, double last) {
  if (first != 0 || last != 155 || !video_settings_modern()) return at;
  phoenix_shot = at;
  return phoenix_shot_werehog && at > 102 && at < 103 ? 102 : at;
}
"""
SHOT_SEEN = "extern double phoenix_shot_frame(double, double); extern double phoenix_shot_camera(double, double, double); extern int phoenix_shot_werehog;"
CAMERA_SAMPLED = " if (1) { cpu.lr = 0x801f1904u; f_802ad824(); }"
PHOENIX_SAMPLED = " if (1) { cpu.lr = 0x802e2490u; f_8065d43c(); }"
WEREHOG_SAMPLED = [" if (1) { cpu.lr = 0x801b288cu; dispatch(cpu.ctr); }", " if (1) { cpu.lr = 0x801b28b8u; dispatch(cpu.ctr); }"]
SHOTS = [
    ("801f1840", CAMERA_SAMPLED, "{ uint32_t frames = rd32(cpu.r[31] + 636);\n"
     "  cpu.f[1] = phoenix_shot_camera(cpu.f[1], single_to_double(rd32(frames + 4)), single_to_double(rd32(frames + 8))); }\n" + CAMERA_SAMPLED),
    # Its motion in the shot is the one whose last frame is 154.
    ("802e2270", PHOENIX_SAMPLED, "if (cpu.f[29] == 154) cpu.f[1] = phoenix_shot_frame(cpu.f[1], 103);\n" + PHOENIX_SAMPLED),
    # His motion 173 is a scene's own; its time is in seconds, at 60 frames each, and in this shot it has 164.
] + [
    ("801b2600", text,
     "{ uint32_t playing = rd32(cpu.r[30] + 72) == 173 ? rd32(rd32(cpu.r[30] + 64) + 173 * 4) : 0, own = playing ? rd32(playing + 8) : 0;\n"
     "  double length = playing ? single_to_double(rd32(rd32(rd32(playing + 28)) + 12)) * 60 : 0;\n"
     "  phoenix_shot_werehog = length > 163.5 && length < 164.5;\n"
     "  if (phoenix_shot_werehog) wr32(playing + 8, double_to_single(phoenix_shot_frame(single_to_double(own) * 60, 111) / 60));\n"
     + text + "\n  if (phoenix_shot_werehog) wr32(playing + 8, own); }")
    for text in WEREHOG_SAMPLED
]
SHOT_FUNCTIONS = ["801f1840", "802e2270", "801b2600"]  # The first has the shot's own functions in its file.

SUM = re.compile(r"(cpu\.f\[(\d+)\] = \(double\)\(float\)\(cpu\.f\[(\d+)\] )([-+*]) cpu\.f\[(\d+)\]\);")


def _scaled(body, field):
    """The body with each amount added to the field scaled, and how many there were."""
    lines, count = body.split("\n"), 0
    for at, line in enumerate(lines):
        store = re.match(r"\s*wr32\(\((cpu\.r\[\d+\]) \+ %d\), double_to_single\(cpu\.f\[(\d+)\]\)\);" % field, line)
        if not store:
            continue
        load = f"single_to_double(rd32(({store[1]} + {field})));"
        before = range(at - 1, max(-1, at - 40), -1)
        made = next((i for i in before if lines[i].startswith(f"cpu.f[{store[2]}] = ")), None)
        found = SUM.match(lines[made]) if made is not None else None
        if not found:
            continue
        amount = None
        for first, other in ((3, 5), (5, 3)):
            source = next((i for i in range(made - 1, max(-1, made - 40), -1) if lines[i].startswith(f"cpu.f[{found[first]}] = ")), None)
            if source is not None and lines[source].endswith(load) and not (found[4] == "-" and first == 5):
                amount = found[other]
                break
        if amount is None:
            continue
        kept, operator = found[3] if amount == found[5] else found[5], found[4]
        by = f"pow(cpu.f[{amount}], {STEP})" if operator == "*" else f"cpu.f[{amount}] * {STEP}"
        lines[made] = lines[made].replace(found[0], f"cpu.f[{found[2]}] = (double)(float)(cpu.f[{kept}] {operator} {by});", 1)
        count += 1
    return "\n".join(lines), count


def _counted(body, field):
    old = re.compile(r"(cpu\.r\[0\] = cpu\.r\[3\] )\+ \(uint32_t\)\((-?)1\);((?:\n.*){0,2}\nwr32\(\(cpu\.r\[\d+\] \+ %d\), cpu\.r\[0\]\);)" % field)
    return old.subn(lambda m: f"{m[1]}{m[2] or '+'} frame_limit_ticks();{m[3]}", body)


def scale_bosses(files):
    """Makes the changes above in the generated files. Returns a line for each function."""
    changes = {}
    for name, field, times in FIELDS:
        changes.setdefault(name, []).append((lambda body, field=field: _scaled(body, field), times))
    for name, field, times in COUNTS:
        changes.setdefault(name, []).append((lambda body, field=field: _counted(body, field), times))
    for name, old, new, times in TEXTS + [(*shot, 1) for shot in SHOTS]:
        changes.setdefault(name, []).append((lambda body, old=old, new=new: (body.replace(old, new), body.count(old)), times))
    texts, said = {path: path.read_text() for path in files}, []
    for name, steps in changes.items():
        function = f"void f_{name}(void) {{"
        path = next((p for p, text in texts.items() if function in text), None)
        if not path:
            said.append(f"f_{name}: not found")
            continue
        text = texts[path]
        start = text.index(function)
        end = text.index("\n}\n", start)
        body = text[start:end]
        if MARK in body:
            said.append(f"f_{name}: already changed")
            continue
        counts = []
        for change, times in steps:
            body, count = change(body)
            counts.append((count, times))
        if any(count != times for count, times in counts):
            said.append(f"f_{name}: not as expected, left alone")
            continue
        body = body.replace(function, function + " " + MARK, 1)
        text = text[:start] + body + text[end:]
        for line in ("#include <math.h>", DECLARED):
            if line not in text:
                text = line + "\n" + text
        texts[path] = text
        if name in SHOT_FUNCTIONS and SHOT_SEEN not in text:
            text = SHOT_SEEN + "\n" + (SHOT if name == SHOT_FUNCTIONS[0] else "") + text
            texts[path] = text
        path.write_text(text)
        said.append(f"{path.name}: f_{name} steps by the frame rate")
    return said
