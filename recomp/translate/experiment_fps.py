"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: lets the game run at any rate from 1 to 60 frames
a second, changed while it plays, instead of its own 30 in stages. The rate is the console's
video setting (recomp/runtime/video_menu.c), which starts from WII_RECOMP_EXPERIMENT_FPS and
the settings file; above 60 the console draws pictures in between by itself.

The game has one function that picks its frame rate, at 0x80013a8c, called with 30 or 60 as
each scene starts. With 30 it stores half the display rate (60 / 2) at 0x80792460, the
object at 0x8079244c plus 20; later the current rate (plus 12, 0x80792458) is copied from
there, the main loop waits 60 / rate retraces a frame (0x80026838), and the time step,
1 / rate, is worked out from it (0x800138c4 stores it at r13 - 32488). Asking for 60 where
the game asks for 30 so changes the rate and the time step together, through the game's
own code. From there each frame's length and step are the limit's (LIMIT_DECLARATIONS below).

emit.py calls add_hook on every title it writes, and it adds a few lines at the start of
that one function and changes the ones in FRAME_FIXES; any other game has no such function
and is left alone, as is one whose function doesn't look as expected (another version). It is
per-game code, which the project's rules keep out of the console: this is an experiment, kept
on its own branch.

By hand, on a build written before: python recomp/translate/experiment_fps.py <build dir>/generated
Then rebuild with ninja.
"""
import sys
from pathlib import Path

from experiment_boss_steps import scale_bosses

FUNCTION = "void f_80013a8c(void) { POLL();"
EXPECTED = "cpu.cr[0] = cr_compare((int32_t)cpu.r[4], 30);"  # Its first test: was 30 asked for?
MARK = "/* experiment_fps */"
# Every scene is given 60, and the player's limit (recomp/runtime/video_menu.c), changed in the
# game's options screen while it runs, sets how many of the screen's fields each frame lasts and
# its time step (LIMIT_DECLARATIONS, recomp/runtime/frame_limit.c): at 30, two fields and a step of two,
# the game's own. Each call is logged with the address it was called from, which tells the
# scenes apart (a stage's setup from the world map's).
# WII_RECOMP_EXPERIMENT_FPS_ONLY, a comma-separated list of those addresses in hex, limits the
# change to them.
HOOK = (f"{MARK} {{ extern int video_settings_frame_rate(void); static char only[512]; static int checked; if (!checked) {{ checked = 1; "
        "const char *o = getenv(\"WII_RECOMP_EXPERIMENT_FPS_ONLY\"); if (o) snprintf(only, sizeof only, \",%s,\", o); } "
        "int wanted = video_settings_frame_rate(); int from_listed = 1; if (only[0]) { char at[16]; snprintf(at, sizeof at, \",%08x,\", (unsigned)cpu.lr - 4u); "
        "from_listed = strstr(only, at) != 0; } int given = (cpu.r[4] == 30 && from_listed) ? 60 : (int)cpu.r[4]; "
        "fprintf(stderr, \"experiment: rate %d asked from %08x, %d given, with a limit of %d\\n\", (int)cpu.r[4], (unsigned)cpu.lr - 4u, given, wanted); "
        "extern int experiment_fps_half; experiment_fps_half = cpu.r[4] == 60 && half_speed_scene((unsigned)cpu.lr - 4u); "
        "cpu.r[4] = (uint32_t)given; }")


# Code that moves things by a fixed amount each frame, written for 30 frames a second, so
# twice as fast at 60. Each change scales one amount by the game's own frame step: the word
# at r13 - 32496 holds 60 / rate (2 at 30, 1 at 60), so STEP is 1 at 30 and changes nothing
# there, and 1/2 at 60. Found by measuring each thing at 30 and 60 (Documentation,
# RSVE8P_60FPS_CORRECCIONES.md). Each entry: the function, then (text, replacement, times).
# Scenes the game asks 60 for that the Wii itself showed at about 30: the loading screen,
# drawn while the disc loads. A Dolphin recording repeats 81 of 180 frames there, so
# its animations, which move a fixed amount each frame, ran at half speed; at a true 60 they
# ran twice as fast. For these scenes the time steps the game recomputes every frame
# (r13 - 32496 to - 32484, the last the time in seconds) are halved, so they move as on the
# Wii while still drawn at 60. Halving only the three that change every frame was not enough
# (tested in play): the game copies r13 - 32488 back into them.
# The game only sets r13 - 32488 as a scene starts, and every frame copies it back into the
# other steps (0x800328c8 and others, below), so it has to stay halved for as long as the
# loading screen is up. The stage that follows asks for its rate while the loading screen is
# still showing, so it is put back once the stage's frame counter (0x80761844) moves.
# Coming into a temple of Gaia through a gate the game never starts that counter: there the one
# since the stage was loaded (0x8076184c) says so. A temple is a stage with two characters (0x807618b0).
# Listed by the call that asks for the rate, when it asks for 60.
# The world map asks as it closes, whatever comes next. Only a stage sets its rate afterwards:
# the title, the file and options screens and a town's map keep what they find, so they stayed
# at half speed when they were reached from the world map. The steps are halved only as a
# stage works them out (STAGE_SETUP, where 0x800138c4 returns to).
HALF_SPEED_SCENES = [
    0x802A1BA4,  # loading screen ("Cargando") going into a stage from the world map
    0x8002ABAC,  # the stage itself as it ends: the loading screen of a restart from the pause menu
]
STAGE_SETUP = 0x8002A7B4
DEFINITIONS = ("int experiment_fps_half;\nfloat experiment_fps_saved;\nunsigned experiment_fps_count, experiment_fps_loaded;\n"
               "static int half_speed_scene(unsigned at) { return " +
               " || ".join(f"at == 0x{a:08x}u" for a in HALF_SPEED_SCENES) + "; }\n")

# The frame step, 1 at 30 and 0.5 at 60. Read from r13 - 32496, which the game sets again every
# frame (0x80013a2c); r13 - 32488, set only as a scene starts, stays halved after the loading
# screen (above), and reading it there slowed the stage's opening camera to a quarter.
STEP = "(single_to_double(rd32((cpu.r[13] + -32496))) * 0.5)"
LOAD = "single_to_double(rd32((cpu.r[{}] + {})))"
SCALED = "(" + LOAD + " * " + STEP + ")"

HALVE = ("wr32((cpu.r[13] + -32484), double_to_single(cpu.f[0]));"
         "\n{ extern int experiment_fps_half; if (experiment_fps_half && rd32(cpu.r[1] + 36) == STAGE_SETUP) { extern float experiment_fps_saved; static const int at[] = {-32496, -32492, -32488, -32484}; "
         "extern unsigned experiment_fps_count, experiment_fps_loaded; experiment_fps_count = rd32(0x80761844u); experiment_fps_loaded = rd32(0x8076184cu); "
         "experiment_fps_saved = (float)single_to_double(rd32(cpu.r[13] + -32488)); "
         "for (int k = 0; k < 4; k++) wr32(cpu.r[13] + at[k], double_to_single(single_to_double(rd32(cpu.r[13] + at[k])) * 0.5)); } }").replace("STAGE_SETUP", f"0x{STAGE_SETUP:08x}u")

RESTORE = ("{ extern float experiment_fps_saved; extern unsigned experiment_fps_count, experiment_fps_loaded; "
           "if (experiment_fps_saved > 0 && (rd32(0x80761844u) != experiment_fps_count || "
           "(rd32(0x807618b0u) && rd32(0x8076184cu) && rd32(0x8076184cu) != experiment_fps_loaded))) { "
           "wr32(cpu.r[13] + -32488, double_to_single(experiment_fps_saved)); experiment_fps_saved = 0; } }")
# The functions that copy r13 - 32488 into the other steps: each puts it back first.
RESTORE_IN = ["f_80013a2c", "f_800328c8", "f_803368c0", "f_803370c4", "f_80397af0", "f_8039c088",
              "f_8015b26c", "f_803111c0"]

FRAME_FIXES = [
    # The world map's globe (map_xdir / map_ydir at r13 - 5064): the stick turns it 0.04 a
    # frame each way, it drifts 0.0005 a frame when left alone, a spin left after a flick
    # loses a share of its speed each frame, and +1160 counts frames the stick is held.
    ("void f_803d508c(void) {", [
        (LOAD.format(2, -19956), SCALED.format(2, -19956), 2),
        (LOAD.format(2, -19948), SCALED.format(2, -19948), 1),
        (LOAD.format(30, 1684), SCALED.format(30, 1684), 2),
        ("cpu.f[1] = cpu.p[1] = " + LOAD.format(30, 1288) + ";\ncpu.f[0] = cpu.p[0] = " + LOAD.format(2, -20088)
         + ";\ncpu.f[1] = (double)(float)(cpu.f[2] + cpu.f[1]);",
         "cpu.f[1] = cpu.p[1] = " + SCALED.format(30, 1288) + ";\ncpu.f[0] = cpu.p[0] = " + LOAD.format(2, -20088)
         + ";\ncpu.f[1] = (double)(float)(cpu.f[2] + cpu.f[1]);", 1),
        ("cpu.f[2] = cpu.p[2] = " + LOAD.format(30, 1292) + ";",
         "cpu.f[2] = cpu.p[2] = (1.0 - pow(1.0 - " + LOAD.format(30, 1292) + ", " + STEP + "));", 1),
    ]),
    # The time steps, worked out from the rate: halved in the scenes in HALF_SPEED_SCENES.
    ("void f_800138c4(void) {", [("wr32((cpu.r[13] + -32484), double_to_single(cpu.f[0]));", HALVE, 1)]),
    # Puts r13 - 32488 back once the stage after a halved loading screen starts counting frames.
] + [
    (f"void {name}(void) {{", [(f"void {name}(void) {{", f"void {name}(void) {{ " + RESTORE, 1)])
    for name in RESTORE_IN
] + [
    # A camera event, such as the shot that shows Sonic dropping in at the start of a day stage
    # (sonic_start_cameramotion): its player (0x801f1840) adds its speed (+820) times the frame
    # step to its time (+816) each frame, and the speed was itself multiplied by the step of the
    # frame that started it. At 60 both were halved, so the shot ran at a quarter speed a frame
    # instead of half, twice as long as on the Wii, and Sonic had landed before the camera got
    # there. Measured: +1.0 a frame at 30, +0.25 at 60. The event is started with its speed at
    # 30, whatever that one frame lasts: at 45 they take turns of one field and two.
    ("void f_802d4d54(void) {", [
        ("cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[1] = cpu.f[1];",
         "cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1] / " + STEP + "); cpu.p[1] = cpu.f[1];", 1),
    ]),
    # The two-armed robot (Egg Fighter type) in its charge (state 4 at +2324): as the charge
    # starts it works out a speed (+3168) from how far it has to go, and each frame it moves
    # its position (+3104) by that much along its heading, with no frame step. At 60 it went
    # twice as far: measured from +3080, 16 units at 30 and 34 at 60, so it ran past Sonic and
    # out of the camera, and touched him while it can't be hurt, which took his boost away.
    ("void f_c007b6ac(void) {", [
        ("cpu.f[1] = cpu.p[1] = single_to_double(rd32((cpu.r[31] + 3168)));",
         "cpu.f[1] = cpu.p[1] = (single_to_double(rd32((cpu.r[31] + 3168))) * " + STEP + ");", 1),
    ]),
    # The same robot turning to face where it should (Sonic, mostly): the most it may turn in
    # one frame is the rate it is given, with no frame step, so at 60 it turned twice as fast,
    # swung round onto Sonic before he could get at it, and the camera that frames it swung
    # with it.
    # The same robot recoiling after a hit (state 8): it eases back over a time given in
    # seconds, turned into a count of 60ths (0x80126d50), adding each frame the share of the
    # distance for the 60th it is at. At 30 the 60ths go up two a frame and it only adds every
    # other share, about half the distance; at 60 it adds them all and went twice as far, out
    # of the camera. Each share times the frame step keeps the distance of 30.
    ("void f_c00828e0(void) {", [
        ("cpu.f[0] = (double)(float)(cpu.f[0] + cpu.f[1]); cpu.p[0] = cpu.f[0];\nwr32((cpu.r[31] + 3080), double_to_single(cpu.f[0]));",
         "cpu.f[0] = (double)(float)(cpu.f[0] + cpu.f[1] * " + STEP + "); cpu.p[0] = cpu.f[0];\nwr32((cpu.r[31] + 3080), double_to_single(cpu.f[0]));", 1),
        # and the camera move it starts while its core is open (see the camera, below).
        ("cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[1] = cpu.f[1];\n if (1) { cpu.lr = (m0_code + 0x82e38u)",
         "cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1] / " + STEP + "); cpu.p[1] = cpu.f[1];\n if (1) { cpu.lr = (m0_code + 0x82e38u)", 1),
    ]),
    # The camera that frames the robot: each move it starts (0xc007eff8) is given a time of so
    # many frames times the frame step, frames counted at 30. At 60 the step is half, so every
    # move took half as long: the camera swung onto the robot at the start of the fight so fast
    # that it popped in. The time divided by the frame step is the time of 30.
    ("void f_c007d848(void) {", [
        ("cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[1] = cpu.f[1];\ncpu.r[5] = cpu.r[1] + (uint32_t)(48);\ncpu.r[6] = (uint32_t)(-1820);",
         "cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1] / " + STEP + "); cpu.p[1] = cpu.f[1];\ncpu.r[5] = cpu.r[1] + (uint32_t)(48);\ncpu.r[6] = (uint32_t)(-1820);", 1),
    ]),
    ("void f_c00813f8(void) {", [
        ("cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[1] = cpu.f[1];\ncpu.r[6] = (uint32_t)(2184);\ncpu.r[7] = (uint32_t)(30947);",
         "cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1] / " + STEP + "); cpu.p[1] = cpu.f[1];\ncpu.r[6] = (uint32_t)(2184);\ncpu.r[7] = (uint32_t)(30947);", 1),
    ]),
    ("void f_c008345c(void) {", [
        ("cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[1] = cpu.f[1];\ncpu.r[5] = cpu.r[1] + (uint32_t)(16);\ncpu.r[6] = (uint32_t)(0);\ncpu.r[7] = (uint32_t)(0);\n if (1) { cpu.lr = (m0_code + 0x83520u)",
         "cpu.f[1] = (double)(float)(cpu.f[0] * cpu.f[1] / " + STEP + "); cpu.p[1] = cpu.f[1];\ncpu.r[5] = cpu.r[1] + (uint32_t)(16);\ncpu.r[6] = (uint32_t)(0);\ncpu.r[7] = (uint32_t)(0);\n if (1) { cpu.lr = (m0_code + 0x83520u)", 1),
    ]),
    # Sonic's turn toward a new stick direction (0x8009875c): a 0.1 s timer at +128 counts down by
    # the frame time and, while above zero, the direction is blended with a weight from
    # 0.1 / timer. At 30 the third step lands just below zero and is skipped; at 60 the sixth
    # leaves 0.0000000037 in float, the weight blows up and the direction swings round for one
    # frame, which reads as stick pulled back: Sonic brakes for a frame (the "cut" step). A
    # remainder that small is taken as finished.
    ("void f_8009875c(void) {", [
        ("cpu.f[1] = (double)(float)(cpu.f[1] - cpu.f[2]); cpu.p[1] = cpu.f[1];",
         "cpu.f[1] = (double)(float)(cpu.f[1] - cpu.f[2]); if (cpu.f[1] < 1e-5) cpu.f[1] = 0.0; cpu.p[1] = cpu.f[1];", 1),
    ]),
    # The stage's environment blend (0x80051d0c, run by the manager at 0x8004f74c): three
    # values at +1604..1612 move a fifth of the way to their target each frame (0.2 at
    # 0x8086ff00), no frame step, so at 60 they arrived twice as fast. 1 - (1 - 0.2)^step keeps
    # the rate of 30.
    ("void f_80051d0c(void) {", [
        ("cpu.f[1] = cpu.p[1] = single_to_double(rd32((cpu.r[2] + -32128)));", "cpu.f[1] = cpu.p[1] = (1.0 - pow(1.0 - single_to_double(rd32((cpu.r[2] + -32128))), " + STEP + "));", 2),
        ("cpu.f[4] = cpu.p[4] = single_to_double(rd32((cpu.r[2] + -32128)));", "cpu.f[4] = cpu.p[4] = (1.0 - pow(1.0 - single_to_double(rd32((cpu.r[2] + -32128))), " + STEP + "));", 1),
    ]),
    # Where the robot stands on the track is set from where Sonic is (0xc007a9b4, through import
    # 236), but the robot runs before Sonic moves, so it goes by Sonic a frame late: 1/30 s at 30,
    # only 1/60 s at 60. That frame is ground the game counts on: at 30 Sonic closes it when he
    # boosts, and at 60 the robot stayed about 7 units ahead and its core could not be hit. At 60
    # the place is given a frame later, so it lags Sonic by 1/30 s as at 30. Only while its core
    # can be hit (state 8 at +2324): on the way in (state 2) the place jumps from the arena to the
    # track, and a frame of the old place there threw the robot back to the arena and the camera
    # with it.
    ("void f_c007a874(void) {", [
        (" if (1) { cpu.lr = (m0_code + 0x7a9b4u); dispatch(m0_import[236]); }",
         "{ static double robot_place_before; static int robot_place_had;\n"
         "  if (" + STEP + " == 0.5 && rd32(cpu.r[31] + 2324) == 8) { double now = cpu.f[1]; if (robot_place_had) cpu.f[1] = cpu.p[1] = robot_place_before; robot_place_before = now; robot_place_had = 1; } else robot_place_had = 0; }\n"
         " if (1) { cpu.lr = (m0_code + 0x7a9b4u); dispatch(m0_import[236]); }", 1),
    ]),
    # The orbs a capsule lets out (0x803c3f58, blue and red ones and rings alike, 48 at most, 464
    # bytes each): most of their motion goes by the time of the frame, but not three things. Gravity
    # (0x807ad5f0, -0.3) was added whole to their speed each frame, or a quarter of it once they
    # are two seconds old: at 60 they fell under twice the weight, so they rose about half as
    # high. The pull that carries them to the Werehog once they touched the ground moved them one
    # length each frame, twice as fast at 60. And their trail keeps where they were in the last 15
    # frames, half as long at 60: it is kept every thirtieth of a second, its head every frame.
    ("void f_803c3f58(void) {", [
        ("L_803c4338:;",
         "L_803c4338:;\n{ double less = (" + STEP + " - 1.0) * (!(rd8(cpu.r[29] + 456) & 0x10u) && single_to_double(rd32(cpu.r[29] + 448)) >= 2.0 ? 0.25 : 1.0); "
         "for (uint32_t k = 0; k < 12; k += 4) wr32(cpu.r[29] + 368 + k, double_to_single(single_to_double(rd32(cpu.r[29] + 368 + k)) + less * single_to_double(rd32(cpu.r[31] + 112 + k)))); }", 1),
        ("cpu.f[1] = (double)(float)(cpu.f[1] * cpu.f[0]); cpu.p[1] = cpu.f[1];\n if (1) { cpu.lr = 0x803c43d0u;",
         "cpu.f[1] = (double)(float)(cpu.f[1] * cpu.f[0] / " + STEP + "); cpu.p[1] = cpu.f[1];\n if (1) { cpu.lr = 0x803c43d0u;", 1),
        ("cpu.r[27] = (uint32_t)(15);",
         "{ double age = single_to_double(rd32(cpu.r[29] + 448)) * 30.0 + 0.25; "
         "cpu.r[27] = floor(age) != floor(age - cpu.f[31] * 30.0) ? 15u : 0u; }", 1),
    ]),
    ("void f_c007d078(void) {", [
        ("cpu.f[31] = cpu.f[1];", "cpu.f[31] = (cpu.f[1] * " + STEP + ");", 1),
    ]),
    # A barrel or a crate standing on something (gm_GimEvilBox.cpp, state 1 at +453): each frame it
    # falls by its weight, is pushed out of what it stands on and looks for the ground under it.
    # Half a frame's fall at 60 isn't enough for that search: one frame it found the ground and
    # the next it didn't, changed its shape each time (+504) and shook between two places. While
    # it stands (speed at +464: none sideways, no more than a frame's fall at 30) it now moves
    # every thirtieth of a second, by a step of 30. Falling faster, or moving, it is left alone.
    ("void f_c0253ff0(void) {", [
        ("cpu.r[11] = rotl(cpu.r[1], 0) & 0xfu;",
         "if (" + STEP + " < 1.0) { double down = single_to_double(rd32(cpu.r[3] + 468)); "
         "if (single_to_double(rd32(cpu.r[3] + 464)) == 0 && single_to_double(rd32(cpu.r[3] + 472)) == 0 && down <= 0 && down > -1.7) { "
         "extern uint32_t frame_limit_ticks(void); uint32_t ticks = frame_limit_ticks(); if (!ticks) return; cpu.f[1] = cpu.p[1] = ticks / 30.0; } }\n"
         "cpu.r[11] = rotl(cpu.r[1], 0) & 0xfu;", 1),
    ]),
    # The story's dialogue windows (talk.nut asks for these waits by name, 0x80345f9c): a letter
    # comes out once the time since the last one passes its wait, in 60ths of a second, which
    # go up two a frame at 30 and one at 60. The usual wait is 0, so a letter a frame: twice as
    # fast at 60. The others (10 and 20 for the slower texts, 20 before a page can be turned)
    # end a 60th early at 60. One more 60th gives the time of 30 at 60 and changes nothing at
    # 30, where the count only lands on even numbers. The typing sound of the usual text waits
    # 5, which at 30 ends on the third frame, the sixth 60th, so it gets the same.
    ("void f_80345f9c(void) {", [
        (LOAD.format(13, offset), "(" + LOAD.format(13, offset) + " + 1.0)", 1)
        for offset in (-5640, -13136, -13132, -13104, -13092)
    ]),
]
FIX_MARK = "/* experiment_fps frame step */"


# The player's limit: the frame that ends waits for its fields, and the steps the game keeps
# (r13 - 32496 to - 32484, the last in seconds) are set for the one that begins, with r13 - 32488
# still halved while the loading screen is up (above). The game's own count of time played (0x80008f48) adds the fields a frame lasts.
LIMIT_DECLARATIONS = ("extern uint32_t frame_limit_fields(void); extern int frame_limit_waited(void); "
                      "extern double frame_limit_next(int loading); extern float experiment_fps_saved;")
LIMIT_FIELDS = "cpu.r[30] = divide_signed(cpu.r[0], cpu.r[3]);"
LIMIT_WAIT = "L_80026924:;"
LIMIT_NEXT = "L_80026950:;"
LIMIT_COUNT = "cpu.r[31] = divide_signed(cpu.r[0], cpu.r[31]);"
FRAME_FIXES += [
    ("void f_80026838(void) {", [
        (LIMIT_FIELDS, "cpu.r[30] = frame_limit_fields();", 2),
        (LIMIT_WAIT, LIMIT_WAIT + "\nif (frame_limit_waited()) goto L_80026950;", 1),
        (LIMIT_NEXT, LIMIT_NEXT + "\n{ double step = frame_limit_next(experiment_fps_saved > 0); "
         "for (int at = -32496; at < -32484; at += 4) wr32(cpu.r[13] + at, double_to_single(step)); "
         "if (experiment_fps_saved > 0) experiment_fps_saved = (float)step, wr32(cpu.r[13] + -32488, double_to_single(step * 0.5)); "
         "wr32(cpu.r[13] + -32484, double_to_single(step / 60)); }", 1),
    ]),
    ("void f_80008f48(void) {", [(LIMIT_COUNT, "cpu.r[31] = frame_limit_fields();", 2)]),
    # A stage works out a frame, playing or paused.
    ("void f_8002b4e8(void) {", [("void f_8002b4e8(void) {", "void f_8002b4e8(void) { { extern void frame_limit_stage(void); frame_limit_stage(); }", 1)]),
    ("void f_8002b610(void) {", [("void f_8002b610(void) {", "void f_8002b610(void) { { extern void frame_limit_stage(void); frame_limit_stage(); }", 1)]),
]


# The Werehog's stick (0x801bc5a4) is kept as a history with one entry a call: how long ago it was
# last tilted (+16), eight angles (+140), 32 turns (+176) and 32 bits of tilted or not (+412).
# At 60 it held half the time. His dash, which two quick tilts start (+48), needed them twice as
# quick, and looking back 0.2 s for a turn right around took 12 of the eight angles: the last
# four were turns, near 0, so heading some ways looked like turning back and he braked. An
# entry now lasts a frame at 30: a call before that is over works the last entry out again. The
# buttons (+52 to +62) still go by the frame, as each press is seen in only one.
WEREHOG_STICK = "void f_801bc5a4(void) {"
WEREHOG_STICK_KEPT = """int werehog_stick_moved = 1;
static uint32_t werehog_stick_at(uint32_t stick, int i) { return stick + (i == 0 ? 16u : i == 1 ? 412u : 140u + 4u * (uint32_t)(i - 2)); }
static void f_801bc5a4_frame(void);
void f_801bc5a4(void) {
  enum { WORDS = 2 + 8 + 1 + 32 };
  static uint32_t whose, before[WORDS], after[WORDS], twice; static double owed;
  uint32_t stick = cpu.r[3]; int same = stick == whose;
  for (int i = 0; i < WORDS; i++) same &= rd32(werehog_stick_at(stick, i)) == after[i];
  owed += single_to_double(rd32(cpu.r[13] + -32496));
  werehog_stick_moved = !same || owed > 1.999;
  if (werehog_stick_moved) { owed = same && owed < 4 ? owed - 2 : 0; if (owed < 0) owed = 0; twice = 0; }
  for (int i = 0; i < WORDS; i++) { if (werehog_stick_moved) before[i] = rd32(werehog_stick_at(stick, i)); else wr32(werehog_stick_at(stick, i), before[i]); }
  f_801bc5a4_frame();
  if (twice) wr32(stick + 48, 0);
  twice |= rd32(stick + 48);
  for (int i = 0; i < WORDS; i++) after[i] = rd32(werehog_stick_at(stick, i));
  whose = stick;
}
static void f_801bc5a4_frame(void) {"""
WEREHOG_COUNT = "{{ extern int werehog_stick_moved; cpu.r[0] = cpu.r[3] + (uint32_t)werehog_stick_moved; }}\nwr32((cpu.r[{}] + {}), cpu.r[0]);"
WEREHOG_COUNTED = "cpu.r[0] = cpu.r[3] + (uint32_t)(1);\nwr32((cpu.r[{}] + {}), cpu.r[0]);"
# A low edge in the ground (the rim round the floor of the temple of Gaia, 0.1 high). The game
# moves a character raised off the ground, then lowers him onto it (0x800b0378). Lowered onto
# the very rim of a step the slope there is steep, so he is taken for up against a wall and
# pushed back. At 30 a frame carries him far enough in to come down on the step itself; at 60,
# walking slowly, each one only reached the rim, and he was pushed back for good. So there, if he
# goes towards it, he is lowered again a little further in, by no more than a frame at 30 would have
# taken him; and where that isn't onto ground he can stand on, it is a wall, as before.
GROUND = "void f_800b0378(void) {"
GROUND_EDGE = """static float ground_edge_at(uint32_t at) { return (float)single_to_double(rd32(at)); }
static int ground_edge(uint32_t who, uint32_t place, uint32_t up, uint32_t slope, double seconds) {
  static int trying;
  if (trying || single_to_double(rd32(cpu.r[13] + -32496)) > 1.999) return 0;
  uint32_t word[3]; float was[3], up_is[3], in[3], along = 0, length = 0, speed = 0, lowered = ground_edge_at(who + 1192);
  for (uint32_t k = 0; k < 3; k++) { word[k] = rd32(place + 4 * k); was[k] = ground_edge_at(place + 4 * k); up_is[k] = ground_edge_at(up + 4 * k); in[k] = -ground_edge_at(slope + 4 * k); along += in[k] * up_is[k]; }
  for (int k = 0; k < 3; k++) { in[k] -= along * up_is[k]; length += in[k] * in[k]; }
  length = sqrtf(length);
  if (!(length > 0.01f)) return 0;
  for (uint32_t k = 0; k < 3; k++) { in[k] /= length; speed += in[k] * ground_edge_at(who + 368 + 4 * k); }
  if (!(speed > 0)) return 0;
  int stands = 0;
  trying = 1;
  for (int tries = 1; tries <= 2 && !stands; tries++) {
    for (uint32_t k = 0; k < 3; k++) wr32(place + 4 * k, double_to_single(was[k] + up_is[k] * lowered + in[k] * 0.02f * tries));
    cpu.r[3] = who; cpu.r[4] = place; cpu.r[5] = up; cpu.f[1] = seconds;
    f_800b0378();
    stands = cpu.r[3] != 0;
  }
  trying = 0;
  if (!stands) { for (uint32_t k = 0; k < 3; k++) wr32(place + 4 * k, word[k]); wr32(who + 1192, double_to_single(lowered)); }
  return stands;
}
void f_800b0378(void) {"""
# Sonic by day walks up to a speed of 15 and then runs, and goes back to walking when a frame of
# running (0x8009e0a8) ends below it. Turning as he speeds up holds the walk a little under 15: at
# 30 one frame of running took him over, at 60 half as much didn't, so he went back and forth and
# never ran. Above 30 he now has a tenth of a second to get there, for as long as he speeds up.
RUN = "void f_8009e0a8(void) {"
RUN_STARTS = """static int run_starts(double speed) {
  static uint32_t last; static double before, ran;
  uint32_t now = rd32(0x8076184cu);
  double fields = single_to_double(rd32(cpu.r[13] + -32496));
  if (now - last > 3) { before = 0; ran = 0; }
  last = now; ran += fields / 60;
  int faster = speed > before; before = speed;
  return fields < 1.999 && faster && ran < 0.1;
}
void f_8009e0a8(void) {"""
FRAME_FIXES += [
    (RUN, [
        (RUN, RUN_STARTS, 1),
        ("if (!cr_bit(0)) { goto L_8009e178; }", "{ int starts = run_starts(cpu.f[1]); if (!cr_bit(0) || starts) { goto L_8009e178; } }", 1),
    ]),
    (GROUND, [
        (GROUND, GROUND_EDGE, 1),
        ("if (cr_bit(2)) { goto L_800b07e4; }\ncpu.f[1] = cpu.f[26];",
         "if (cr_bit(2)) { if (ground_edge(cpu.r[28], cpu.r[29], cpu.r[30], cpu.r[1] + 336, cpu.f[26])) goto L_ground_edge; goto L_800b07e4; }\ncpu.f[1] = cpu.f[26];", 1),
        ("if (cr_bit(2)) { goto L_800b07e4; }\ncpu.r[4] = (uint32_t)(-1);", "if (cr_bit(2)) { goto L_800b07e4; }\nL_ground_edge:;\ncpu.r[4] = (uint32_t)(-1);", 1),
    ]),
    (WEREHOG_STICK, [(WEREHOG_STICK, WEREHOG_STICK_KEPT, 1)]),
    # Running: he stops once the stick is let go for more than five entries, and can turn back
    # (skidding) after more than eight frames of it. The 0.2 s are looked for in entries.
    ("void f_801bd8e0(void) {", [
        (WEREHOG_COUNTED.format(26, 20), WEREHOG_COUNT.format(26, 20), 1),
        ("cpu.r[0] = rd32((cpu.r[26] + 12));", "cpu.r[0] = (uint32_t)((int32_t)rd32((cpu.r[26] + 12)) * fmin(1.0, " + STEP + "));", 1),
        ("cpu.f[0] = (double)(float)(cpu.f[0] / cpu.f[31]);", "cpu.f[0] = (double)(float)(cpu.f[0] / fmax(2.0, cpu.f[31]));", 1),
        # He gained 1.5 (or 1.0) a frame, and kept 0.9 (or 0.4) of his speed each frame of a stop.
        (LOAD.format(3, 84), SCALED.format(3, 84), 1),
        (LOAD.format(3, 104), SCALED.format(3, 104), 1),
        (LOAD.format(2, -28320), "pow(" + LOAD.format(2, -28320) + ", " + STEP + ")", 2),
        (LOAD.format(2, -28316), "pow(" + LOAD.format(2, -28316) + ", " + STEP + ")", 2),
    ]),
    # Walking and standing: three and five entries.
    ("void f_801bd4f0(void) {", [(WEREHOG_COUNTED.format(30, 8), WEREHOG_COUNT.format(30, 8), 1)]),
    ("void f_801bd24c(void) {", [(WEREHOG_COUNTED.format(30, 8), WEREHOG_COUNT.format(30, 8), 1)]),
]

# What the Werehog kept of his speed each frame, in the actions that slow him down: in the air with
# the stick let go (0.85), as a hit ends, landing and so on. At 60 he stopped in half the time.
def kept(function, base, offset, times=2):
    return ("void f_" + function + "(void) {", [(LOAD.format(base, offset), "pow(" + LOAD.format(base, offset) + ", " + STEP + ")", times)])


# A share of what is left, taken each frame.
SHARE = "(1.0 - pow(fmax(0.0, 1.0 - cpu.f[{}]), " + STEP + "))"


# Two counts of 60 "frames" are started as 60 times the step and lose a step a frame, so they
# always lasted 60 of the game's frames: two seconds at 30 and one at 60. They start from the step at 30.
STEPS_WAIT = ("cpu.f[0] = (double)(float)(cpu.f[0] * cpu.f[1]); cpu.p[0] = cpu.f[0];\nwr32((cpu.r[31] + {}), double_to_single(cpu.f[0]));",
              "cpu.f[0] = (double)(float)(cpu.f[0] * 2.0); cpu.p[0] = cpu.f[0];\nwr32((cpu.r[31] + {}), double_to_single(cpu.f[0]));")
FRAME_FIXES += [
    # The bar that sticks out of a wall (0x801c278c): its angle went on by 1/30 of a swing's time
    # a frame, and he took five frames to settle on it.
    ("void f_801c278c(void) {", [
        ("cpu.f[0] = (double)(float)(cpu.f[0] / cpu.f[1]); cpu.p[0] = cpu.f[0];\ncpu.f[0] = float_to_int(cpu.f[0], ROUND_TOWARD_ZERO);",
         "cpu.f[0] = (double)(float)(cpu.f[0] / cpu.f[1] * " + STEP + "); cpu.p[0] = cpu.f[0];\ncpu.f[0] = float_to_int(cpu.f[0], ROUND_TOWARD_ZERO);", 1),
        (LOAD.format(2, -28140), "(" + LOAD.format(2, -28140) + " / " + STEP + ")", 1),
        (LOAD.format(2, -28132), "pow(" + LOAD.format(2, -28132) + ", " + STEP + ")", 2),
    ]),
    kept("801be158", 2, -28308, 3),
    kept("801c543c", 2, -28308, 1),
    kept("801c78cc", 2, -28316),
    kept("801c816c", 2, -28276),
    kept("801c5974", 13, -20940),
    ("void f_801c661c(void) {", [
        ("cpu.f[2] = cpu.p[2] = " + LOAD.format(2, -28276) + ";\ncpu.f[1] = cpu.p[1] = " + LOAD.format(28, 328) + ";\ncpu.f[0] = cpu.p[0] = " + LOAD.format(2, -28276) + ";",
         "cpu.f[2] = cpu.p[2] = pow(" + LOAD.format(2, -28276) + ", " + STEP + ");\ncpu.f[1] = cpu.p[1] = " + LOAD.format(28, 328) + ";\ncpu.f[0] = cpu.p[0] = cpu.f[2];", 1),
    ]),
    # Thrown at what he grabs: each frame he kept 0.7 of his speed, gained the rest towards it
    # and some upwards.
    ("void f_801bea54(void) {", [
        (LOAD.format(2, -28264), "pow(" + LOAD.format(2, -28264) + ", " + STEP + ")", 2),
        (LOAD.format(3, 120), SCALED.format(3, 120), 1),
        (LOAD.format(2, -28272) + ";\ncpu.r[3] = cpu.r[1] + (uint32_t)(128);", "pow(" + LOAD.format(2, -28272) + ", " + STEP + ");\ncpu.r[3] = cpu.r[1] + (uint32_t)(128);", 1),
        ("cpu.f[1] = cpu.f[30];\ncpu.r[3] = cpu.r[1] + (uint32_t)(112);", "cpu.f[1] = cpu.f[30] * (1.0 - pow(0.7, " + STEP + ")) / 0.3;\ncpu.r[3] = cpu.r[1] + (uint32_t)(112);", 1),
    ]),
    # The results of an act: the wait before them, the count of the points and the one of the
    # time (0x8029975c), which kept the step it first saw for good.
    ("void f_8029c474(void) {", [(STEPS_WAIT[0].format(132), STEPS_WAIT[1].format(132), 1)]),
    ("void f_8029bfd0(void) {", [(STEPS_WAIT[0].format(132), STEPS_WAIT[1].format(132), 1)]),
    ("void f_802996a8(void) {", [(LOAD.format(13, -16296), SCALED.format(13, -16296), 1)]),
    ("void f_8029975c(void) {", [(LOAD.format(13, -6104), "(" + LOAD.format(2, -25572) + " * " + LOAD.format(13, -32488) + ")", 1)]),
    ("void f_8035f8c0(void) {", [
        ("cpu.f[0] = (double)(float)(cpu.f[0] * cpu.f[1]);", "cpu.f[0] = (double)(float)(cpu.f[0] * 2.0);", 1)]),
    # The Werehog turned up to 40 degrees a frame towards the stick (0x801998a8), and in his
    # actions a share of what was left to turn a frame (0x8019885c): twice as quick at 60.
    ("void f_801991a0(void) {", [
        ("L_801998a8:;", "L_801998a8:;\ncpu.r[3] = (uint32_t)(int32_t)((int32_t)cpu.r[3] * " + STEP + ");", 1)]),
    ("void f_8019885c(void) {", [
        ("cpu.f[0] = (double)(float)(cpu.f[0] * cpu.f[31]);",
         "cpu.f[0] = (double)(float)(cpu.f[0] * (1.0 - pow(fmax(0.0, 1.0 - cpu.f[31]), " + STEP + ")));", 1)]),
    # Which way a character's body faces (0x800992cc, for Sonic by day and by night): each frame
    # it turns a share of what is left towards where he goes, 0.2 at speed, and tilts a share
    # towards the ground, 0.5 on it. At 60 it did so twice as quick, and moving from side to
    # side his body snapped round.
    ("void f_800992cc(void) {", [
        ("cpu.f[1] = cpu.f[31];", "cpu.f[1] = " + SHARE.format(31) + ";", 1),
        ("cpu.f[1] = cpu.f[30];", "cpu.f[1] = " + SHARE.format(30) + ";", 2),
    ]),
    # The sparks that fall from the counter of Dark Gaia's force after a night act: their push,
    # pull and fall (0x803719ec) were by the frame, one came out every 12, and each frame they
    # lost a share of what was left of them (0x80371ed8).
    ("void f_803719ec(void) {", [
        (LOAD.format(2, -22428), SCALED.format(2, -22428), 2),
        (LOAD.format(2, -22416), SCALED.format(2, -22416), 1),
        (LOAD.format(2, -22412), SCALED.format(2, -22412), 1),
        ("cpu.r[29] = (uint32_t)(12);", "cpu.r[29] = (uint32_t)(int32_t)(12 / " + STEP + " + 0.5);", 1),
    ]),
    ("void f_80371ed8(void) {", [(LOAD.format(2, -22396), "(1.0 - pow(1.0 - " + LOAD.format(2, -22396) + ", " + STEP + "))", 1)]),
]

# A spring or a jump board (0x800a4a84) sets Sonic on it and gives him its speed, and he moves in
# the same frame (0x8009b71c). The one after Eggmanland's rainbow ring stands in a wall, and sets
# him so deep into it that the wall, if he hadn't touched it before, takes him to be on its other
# side and holds him back as he leaves. His speed went along the wall, and he missed the next
# spring and fell. If the wall had stopped him first, the game still knew which side he came from
# and let him out. That depends on where each frame leaves him: at 30 he often touches the wall
# first, at 60 almost never. So when a spring sets him into a wall, and the way out ends on his
# side of it, the first move goes out as it does after touching the wall, and as far as a frame
# at 30 takes him.
LAUNCH = "void f_800a4a84(void) {"
LAUNCH_PLACED = " if (1) { cpu.lr = 0x800a4ac8u; f_80096b6c(); }\n"
LAUNCH_MOVE = "void f_8009b71c(void) {"
LAUNCH_SOLVED = " if (1) { cpu.lr = 0x8009bb18u; f_80152948(); }\n"
LAUNCH_OUT = """uint32_t launched_who, launched_at; float launched_from[3];
static int launch_wall(uint32_t who, const float *from, const float *to) {
  struct { uint32_t r[32]; double f[32], p[32]; uint8_t cr[8]; uint32_t lr, ctr, ca, so; } kept;
  memcpy(kept.r, cpu.r, sizeof kept.r); memcpy(kept.f, cpu.f, sizeof kept.f); memcpy(kept.p, cpu.p, sizeof kept.p); memcpy(kept.cr, cpu.cr, sizeof kept.cr);
  kept.lr = cpu.lr; kept.ctr = cpu.ctr; kept.ca = cpu.ca; kept.so = cpu.so;
  uint32_t frame = (cpu.r[1] - 256) & ~15u;
  wr32(frame, cpu.r[1]); cpu.r[1] = frame;
  for (uint32_t k = 0; k < 3; k++) { wr32(frame + 32 + 4 * k, double_to_single(from[k])); wr32(frame + 48 + 4 * k, double_to_single(to[k])); }
  wr32(frame + 44, 0x80704e64u); wr32(frame + 60, 0x80704e64u);
  cpu.r[3] = frame + 64; f_8004fc04();
  cpu.r[3] = who; cpu.r[4] = frame + 64; cpu.r[5] = frame + 32; cpu.r[6] = frame + 48; cpu.r[7] = rd32(cpu.r[13] + -7080);
  f_800af868();
  int wall = cpu.r[3] != 0;
  memcpy(cpu.r, kept.r, sizeof kept.r); memcpy(cpu.f, kept.f, sizeof kept.f); memcpy(cpu.p, kept.p, sizeof kept.p); memcpy(cpu.cr, kept.cr, sizeof kept.cr);
  cpu.lr = kept.lr; cpu.ctr = kept.ctr; cpu.ca = kept.ca; cpu.so = kept.so;
  return wall;
}
static int launch_out(uint32_t who, uint32_t body, double seconds) {
  if (!launched_who || launched_who != who) return 0;
  launched_who = 0;
  if (rd32(0x8076184cu) != launched_at) return 0;
  float at[3], out[3], in[3], far = 0;
  if (seconds < 1.0 / 30) seconds = 1.0 / 30;
  for (uint32_t k = 0; k < 3; k++) {
    at[k] = (float)single_to_double(rd32(body + 256 + 4 * k));
    out[k] = at[k] + (float)(single_to_double(rd32(body + 272 + 4 * k)) * seconds);
  }
  for (int k = 0; k < 3; k++) far += (at[k] - launched_from[k]) * (at[k] - launched_from[k]);
  if (!(far > 0.01f)) return 0;
  for (int k = 0; k < 3; k++) in[k] = at[k] + (at[k] - launched_from[k]) * 0.4f / sqrtf(far);
  if (!launch_wall(who, launched_from, in) || launch_wall(who, launched_from, out)) return 0;
  for (uint32_t k = 0; k < 3; k++) wr32(body + 256 + 4 * k, double_to_single(out[k]));
  return 1;
}
void f_8009b71c(void) {"""
FRAME_FIXES += [
    (LAUNCH, [
        (LAUNCH, "extern uint32_t launched_who, launched_at; extern float launched_from[3];\n" + LAUNCH, 1),
        (LAUNCH_PLACED, "{ uint32_t from = rd32(cpu.r[3] + 176) + 80; launched_who = cpu.r[3]; launched_at = rd32(0x8076184cu);\n"
         "  for (uint32_t k = 0; k < 3; k++) launched_from[k] = (float)single_to_double(rd32(from + 4 * k)); }\n" + LAUNCH_PLACED, 1),
    ]),
    (LAUNCH_MOVE, [
        (LAUNCH_MOVE, LAUNCH_OUT, 1),
        (LAUNCH_SOLVED, "if (!launch_out(cpu.r[31], cpu.r[3], cpu.f[1]))\n" + LAUNCH_SOLVED, 1),
    ]),
]


# A rainbow ring (GimSonicDashCircle, 0xc0215ae4) asks each frame whether Sonic touches it. The
# game takes the point of his way in that frame nearest the ring's middle, and looks whether it is
# inside a thin box, so he can go through the ring near its rim without touching it. Shamar's ring
# after the three springs is met that way: at 30 that point fell 0.40 from the ring's plane, at 60,
# where he flies a quarter of a unit higher, 0.57, and the box ends at 0.55. He fell under it. So
# above 30 a frame's way that goes through the ring, inside that same box's width and height,
# touches it too.
RING_TOUCHED = " if (1) { cpu.lr = (m0_code + 0x215b48u); dispatch(m0_import[785]); }\n"
RING_CROSSED = """if (!cpu.r[3] && %s < 0.99) {
  uint32_t player = rd32(cpu.r[13] + -7192); float from[3], to[3];
  for (uint32_t k = 0; k < 3; k++) {
    uint32_t axis = cpu.r[30] + 192 + 4 * k; from[k] = to[k] = 0;
    for (uint32_t row = 0; row < 3; row++) {
      float turn = (float)single_to_double(rd32(axis + 16 * row)), middle = (float)single_to_double(rd32(cpu.r[30] + 204 + 16 * row));
      from[k] += turn * ((float)single_to_double(rd32(player + 240 + 4 * row)) - middle);
      to[k] += turn * ((float)single_to_double(rd32(player + 224 + 4 * row)) - middle);
    }
  }
  if (from[2] * to[2] < 0) {
    float part = from[2] / (from[2] - to[2]), round = (float)single_to_double(rd32(player + 320));
    if (fabsf(from[0] + part * (to[0] - from[0])) <= (float)single_to_double(rd32(cpu.r[30] + 512)) + round
        && fabsf(from[1] + part * (to[1] - from[1])) <= (float)single_to_double(rd32(cpu.r[30] + 516)) + round) cpu.r[3] = 1;
  }
}
""" % STEP
FRAME_FIXES += [("void f_c0215ae4(void) {", [(RING_TOUCHED, RING_TOUCHED + RING_CROSSED, 1)])]


# Things that are only seen: signs, trails, gauges and flashes that moved by a fixed amount a
# frame, or were made again every frame. FRAMES_AT_30 lets a line run as often as it did at 30.
FRAMES_AT_30 = "{ static double due = 0.5; due = fmin(due + " + STEP + ", 2.0); if (due < 1.0) { %s } due -= 1.0; }"
FADE_COUNT = ("cpu.r[0] = cpu.r[3] + (uint32_t)(1);\nwr32((cpu.r[31] + 6272), cpu.r[0]);",
              "{ static double due; due = fmin(due + " + STEP + ", 1.0); cpu.r[0] = cpu.r[3] + (uint32_t)(due >= 1.0); if (due >= 1.0) due -= 1.0; }\n"
              "wr32((cpu.r[31] + 6272), cpu.r[0]);", 2)
FIFTH = "(1.0 - pow(1.0 - " + LOAD.format(2, -23856) + ", " + STEP + "))"
BARRIER = " if (1) { cpu.lr = (m0_code + 0x242d94u); dispatch(m0_import[642]); }"
FRAME_FIXES += [
    # The sign of a collectable (get_item): it stays for 30 times the step, and loses a step a
    # frame. A second at 30, half a one at 60. Started from the step at 30.
    ("void f_802e9410(void) {", [
        ("cpu.lr = 0x802e9688u; f_80013ee8(); }", "cpu.lr = 0x802e9688u; f_80013ee8(); cpu.f[1] = cpu.p[1] = 2.0; }", 1)]),
    # The purple wall around a fight (GimEvilFieldWall): each frame he pushes against it, it makes
    # a flash where he touches it. At 60 twice as many lay over each other, and it looked white.
    ("void f_c024299c(void) {", [
        (BARRIER, "{ static double due = 0.5; due = fmin(due + " + STEP + ", 2.0); if (due >= 1.0) { due -= 1.0;\n" + BARRIER + "\n} }", 1)]),
    # Sonic's way onto the rocket: a twentieth of it a frame.
    ("void f_c020bf7c(void) {", [(LOAD.format(31, 612), SCALED.format(31, 612), 1)]),
    # The trail of the Werehog's claws (CScratchedAfterImage2): it lost 25 of its 255 a frame.
    ("void f_8032e8f4(void) {", [
        ("cpu.r[0] = rd32((cpu.r[13] + -13524));", "cpu.r[0] = (uint32_t)(int32_t)lrint((int32_t)rd32((cpu.r[13] + -13524)) * " + STEP + ");", 1),
        (LOAD.format(13, -13528), SCALED.format(13, -13528), 1)]),
    # The Werehog's life and shield gauges: a fifth of what is left, each frame.
    ("void f_80316284(void) {", [(LOAD.format(2, -23856), FIFTH, 1)]),
    ("void f_803163e0(void) {", [(LOAD.format(2, -23856), FIFTH, 1)]),
    # The gauges of a boss and of the robot: a hundredth a frame.
    ("void f_8030beb0(void) {", [(LOAD.format(13, -14312), SCALED.format(13, -14312), 2)]),
    ("void f_8030d6f8(void) {", [
        ("as_double(rd64((cpu.r[2] + -24216)))", "as_double(rd64((cpu.r[2] + -24216))) * " + STEP, 1),
        (LOAD.format(2, -24208), SCALED.format(2, -24208), 1)]),
    # The two QTE panels fading in and out (cp_qte_qs, cp_qte_slide): a count of frames.
    ("void f_802fe9fc(void) {", [FADE_COUNT]),
    ("void f_802feef0(void) {", [FADE_COUNT]),
    # The screen where the Werehog's experience is shared out: the wheels, the bars that come in,
    # and the experience that goes from one to the other.
    ("void f_803599c8(void) {", [
        ("cpu.r[0] = rd32((cpu.r[13] + -5576));\ncpu.cr[0] = cr_compare((int32_t)cpu.r[0], 0);",
         FRAMES_AT_30 % "return;" + "\ncpu.r[0] = rd32((cpu.r[13] + -5576));\ncpu.cr[0] = cr_compare((int32_t)cpu.r[0], 0);", 1)]),
    ("void f_8035d52c(void) {", [(LOAD.format(13, -12560), SCALED.format(13, -12560), 1)]),
    ("void f_8035ec14(void) {", [(LOAD.format(13, -12484), SCALED.format(13, -12484), 1)]),
    ("void f_8035c2e0(void) {", [
        (LOAD.format(13, -12584), SCALED.format(13, -12584), 1),
        ("cpu.f[0] = (double)(float)(cpu.f[0] + cpu.f[2]); cpu.p[0] = cpu.f[0];",
         "cpu.f[0] = (double)(float)(cpu.f[0] + cpu.f[2] * " + STEP + "); cpu.p[0] = cpu.f[0];", 1)]),
    ("void f_8035c5e8(void) {", [
        (LOAD.format(13, -12584), SCALED.format(13, -12584), 1),
        ("cpu.f[1] = (double)(float)(cpu.f[1] - cpu.f[2]); cpu.p[1] = cpu.f[1];",
         "cpu.f[1] = (double)(float)(cpu.f[1] - cpu.f[2] * " + STEP + "); cpu.p[1] = cpu.f[1];", 1)]),
]


# A camera that follows Sonic by day (0x80240f9c, in Egg Beetle's fight) goes a fifth (r13 - 18652) of the way to its tilt
# each frame, while his running pulls it down level. At 60 it did so twice for the same run, so it
# looked 2.4 degrees further down, and Egg Beetle's defeat happened above the picture. This share of
# the way trails something that moves by as much at any rate, and is the game's own at 30.
CAMERA_TILT = "single_to_double(rd32((cpu.r[13] + -18652)))"
CAMERA_STEP = "(single_to_double(rd32((cpu.r[13] + -32496))) * 0.5)"
FRAME_FIXES += [
    ("void f_80240f9c(void) {", [
        (CAMERA_TILT, f"({CAMERA_TILT} * {CAMERA_STEP} / (1.0 - {CAMERA_TILT} * (1.0 - {CAMERA_STEP})))", 1)]),
]


# Scenery whose picture slides (0x800531d4), like Shamar's falling sand, moves its animation on by
# two (r2 - 32120) a frame, so at 60 the sand fell twice as fast. And the particles (0x80191230):
# the game takes one of their steps for each frame's worth of time, but a step counts the frames of
# their life and shape, not the time. At 60 dust, smoke and sand lived half as long and moved twice
# as fast. Now they take their steps 30 times a second, each as long as at 30.
FRAME_FIXES += [
    ("void f_800531d4(void) {", [(LOAD.format(2, -32120), SCALED.format(2, -32120), 1)]),
    ("void f_80191230(void) {", [
        ("cpu.lr = 0x801912f8u; f_80013ee8(); }", "cpu.lr = 0x801912f8u; f_80013ee8(); cpu.f[1] = cpu.p[1] = 2.0; }", 1)]),
]

# Running fast, Sonic is carried along the ground in short steps, looking for it under each one
# (0x800bb56c), and a face at another angle is taken for ground if the way there curves up to it
# (0x800bc0e4). That is tried at a few points before it, never on the face itself. Boosting over a
# seam in the snow of Holoska, a step at 60 ended right above the upright side of it: he stood on
# it as on ground, and went through the floor and fell. At 30 the steps ended elsewhere. Above 30
# a face over 70 degrees from the ground he is on isn't ground, and he goes on as off any low edge.
CURVE = "void f_800bc0e4(void) {"
CURVE_NOT_A_WALL = """static int ground_is_a_wall(uint32_t up, uint32_t face) {
  double same = 0;
  if (single_to_double(rd32(cpu.r[13] + -32496)) > 1.999) return 0;
  for (uint32_t k = 0; k < 12; k += 4) same += single_to_double(rd32(up + k)) * single_to_double(rd32(face + k));
  return same < 0.34;
}
void f_800bc0e4(void) {
if (ground_is_a_wall(cpu.r[7], cpu.r[8])) { cpu.r[3] = 0; return; }"""
FRAME_FIXES += [(CURVE, [(CURVE, CURVE_NOT_A_WALL, 1)])]

# Landing on a rail, Sonic turns to ride it forwards or backwards (0x8015022c) by the side of it he
# faces. Out of a dash ring in Holoska he falls head down, facing neither side, and which one it was
# came down to the frame he landed in: at 30 forwards, at 60 backwards. Above 30, facing within 20
# degrees of straight across, he rides the way he moves. The modern boost starts to where he faces
# (0x8011b7c0): backwards on a rail, that threw him against the way the rail goes and he slowed
# down instead. Above 30 it starts the way he moves.
RAIL_FACING = """{ double way = single_to_double(rd32(cpu.r[1] + 576));
if (single_to_double(rd32(cpu.r[13] + -32496)) < 1.999 && fabs(cpu.f[1]) < 0.35 && fabs(way) > 1) cpu.f[1] = cpu.p[1] = way > 0 ? 1.0 : -1.0; }
"""
RAIL_BOOST = "void f_8011b7c0(void) {"
RAIL_BOOST_FORWARD = """#include <string.h>
int modern_boost_on(void);
static void rail_boost_forward(uint32_t way, uint32_t sonic) {
  if (single_to_double(rd32(cpu.r[13] + -32496)) > 1.999 || !modern_boost_on()) return;
  Cpu before = cpu;
  char name[24] = {0};
  cpu.r[3] = sonic; f_800976b8();
  if (cpu.r[3]) f_8000aed8();
  uint32_t text = cpu.r[3];
  for (uint32_t i = 0; text && i < 23 && (name[i] = (char)rd8(text + i)); i++) {}
  cpu = before;
  if (strncmp(name, "LandGrind", 9) && (strncmp(name, "Grind", 5) || strstr(name, "Jump"))) return;
  double along = 0;
  for (uint32_t k = 0; k < 12; k += 4) along += single_to_double(rd32(way + k)) * single_to_double(rd32(sonic + 368 + k));
  if (along < 0) for (uint32_t k = 0; k < 12; k += 4) wr32(way + k, rd32(way + k) ^ 0x80000000u);
}
void f_8011b7c0(void) {"""
FRAME_FIXES += [
    ("void f_8015022c(void) {", [("if (1) { cpu.lr = 0x80150900u; f_8009a0d8(); }", RAIL_FACING + "if (1) { cpu.lr = 0x80150900u; f_8009a0d8(); }", 1)]),
    (RAIL_BOOST, [(RAIL_BOOST, RAIL_BOOST_FORWARD, 1), ("L_8011b8ec:;", "L_8011b8ec:;\nrail_boost_forward(cpu.r[30], cpu.r[31]);", 1)]),
]

# The camera behind Sonic by day (CPlayer3DNormalCamera3, 0x80210468) goes shares of the way to its
# place each frame, 0.83 for most, times the frame step. Half the share twice a frame leaves it half a
# frame of 30 further behind something that moves: boosting, Sonic was seen almost twice as far away
# as at 30. This share leaves it as far behind as at 30, whatever the speed.
# On the sled Sonic is drawn a frame behind the place the camera is given, so at 30 it runs a longer
# way ahead of him, and closer. Above 30 the place is moved on by what is missing of a frame of 30.
FOLLOW = "void f_80210468(void) {"
FOLLOW_SHARE = """static double follow_share(double share) {
  double step = single_to_double(rd32(cpu.r[13] + -32496)) * 0.5;
  if (step > 0.999 || step < 0.01 || share <= 0) return share;
  double whole = fmin(1.0, share / step);
  return (double)(float)(whole * step / (1.0 - whole * (1.0 - step)));
}
extern uint32_t follow_sled_frame;
static void follow_sled(uint32_t place, uint32_t speed) {
  double step = single_to_double(rd32(cpu.r[13] + -32496)) * 0.5;
  if (step > 0.999 || rd32(0x8076184cu) - follow_sled_frame > 2) return;
  for (uint32_t k = 0; k < 12; k += 4)
    wr32(place + k, double_to_single(single_to_double(rd32(place + k)) + single_to_double(rd32(speed + k)) * (1.0 - step) / 30.0));
}
void f_80210468(void) {"""
FRAME_FIXES += [(FOLLOW, [(FOLLOW, FOLLOW_SHARE, 1), ("f_80099b00(); }", "f_80099b00(); }\ncpu.f[1] = cpu.p[1] = follow_share(cpu.f[1]);", 11),
    ("L_80210640:;", "L_80210640:;\nfollow_sled(cpu.r[1] + 2032, cpu.r[1] + 2016);", 1)])]

# Sonic's sled in Holoska (0x80305d24) turns to where the stick points a share of the way each
# frame (BobsleighTurnAngleRate, and another for a drift), and back a share (0.08) when it is let
# go, or in the air (0.05). At 60 it turned twice as quick and took another line down the slope.
FRAME_FIXES += [
    ("void f_80305d24(void) {", [
        ("void f_80305d24(void) {", "uint32_t follow_sled_frame = 0xffff0000u;\nvoid f_80305d24(void) {\nfollow_sled_frame = rd32(0x8076184cu);", 1),
        ("cpu.f[1] = cpu.f[28];\ncpu.r[3] = cpu.r[1] + (uint32_t)(96);", "cpu.f[1] = " + SHARE.format(28) + ";\ncpu.r[3] = cpu.r[1] + (uint32_t)(96);", 1),
        ("cpu.f[1] = cpu.f[27];\n", "cpu.f[1] = " + SHARE.format(27) + ";\n", 2),
        (LOAD.format(2, -24336), "(1.0 - pow(1.0 - " + LOAD.format(2, -24336) + ", " + STEP + "))", 1),
    ]),
]


def fix_frame_steps(folder):
    """Makes the changes in FRAME_FIXES. Returns a line for each function changed, or why one
    wasn't (not found, or not as expected: then it is left alone)."""
    said = []
    files = sorted(Path(folder).glob("*.c"))
    for function, changes in FRAME_FIXES:
        name = function.split("(")[0].split()[-1]
        found = [path for path in files if function in path.read_text()]
        if len(found) != 1:
            said.append(f"{name}: not found")
            continue
        text = found[0].read_text()
        start = text.index(function)
        end = text.index("\n}\n", start)
        body = text[start:end]
        if FIX_MARK in body:
            said.append(f"{name}: already changed")
            continue
        if any(body.count(old) != times for old, _, times in changes):
            said.append(f"{name}: not as expected, left alone")
            continue
        for old, new, _ in changes:
            body = body.replace(old, new)
        body = body.replace(function, function + " " + FIX_MARK, 1)
        text = text[:start] + body + text[end:]
        if "#include <math.h>" not in text:
            text = "#include <math.h>\n" + text
        if "frame_limit_" in body and LIMIT_DECLARATIONS not in text:
            text = text.replace(function + " " + FIX_MARK, LIMIT_DECLARATIONS + "\n" + function + " " + FIX_MARK, 1)
        found[0].write_text(text)
        said.append(f"{found[0].name}: {name} steps by the frame rate")
    return said + half_rate_robot(folder) + scale_bosses(files)


# The two-armed robot at 60, all of it at 30 steps a second (0xc007a874 is its step). Slowing
# its parts to the frame step one by one (above) left it out of step with itself: it shook,
# looked to be in two places, and Sonic went through its core. Its step now runs every other
# frame with a frame step of two, as on the Wii at 30, so everything in it agrees. On the frames
# between, what is seen is put half a step further: its place on the track (import 236), what
# it tells the camera (import 396, from 0xc007f2fc), its model's place and turn (+1248, +1264,
# its matrix at +1184), the seven points its parts hang from (+2672, handed on through import
# 373) and the frame of its two animation players (+8 in those at +1584 and +1588). Each is put
# back exactly before the next step, so the robot's own logic never sees it. Its camera's own
# update (0xc0083db8) follows the robot's steps the same way.
ROBOT_MARK = "/* experiment_fps robot at half rate */"
ROBOT_STEP = "void f_c007a874(void) {"
ROBOT_PLACE = " if (1) { cpu.lr = (m0_code + 0x7a9b4u); dispatch(m0_import[236]); }"
ROBOT_PLACE_SEEN = ("if (robot_half_inside) { robot_half_place[0] = robot_half_place[1]; robot_half_place[1] = cpu.f[1]; "
                    "if (robot_half_places < 2) robot_half_places++; robot_half_placed = 1; }\n")
ROBOT_CODE = ROBOT_MARK + "\n" + r"""/* experiment: the robot boss at 30 steps a second. At 60 its update runs every other frame with
   a step of two (the game's frame step reads two meanwhile), as on the Wii at 30. On the frames
   between, it is set half a step further on its track, so it and the camera move every frame. */
int robot_half_inside, robot_half_skip;
static double robot_half_place[2]; static int robot_half_places, robot_half_placed;
/* What the robot last told the camera (its eye, target and up, at 0xc007ff38), on its last two
   steps. On the frames between, the camera is told the same half a step further, so it moves every
   frame and Sonic does not look to be in two places. */
int robot_cam_sent, robot_cam_have; uint32_t robot_cam_reg[2]; double robot_cam_f1; float robot_cam_v[2][9];
/* Where the robot's model is drawn (its place at robot+1248 and its turn at robot+1264), on its last
   two steps. On the frames between, the model is put half a step further, the same as the camera,
   and put back exactly before the robot's next step, so its own logic never sees it. */
static float robot_body_p[2][3], robot_body_q[2][4], robot_body_m[2][16]; static int robot_body_have, robot_body_moved;
static void robot_body_read(uint32_t robot) {
  memcpy(robot_body_p[0], robot_body_p[1], sizeof robot_body_p[1]); memcpy(robot_body_q[0], robot_body_q[1], sizeof robot_body_q[1]);
  for (int i = 0; i < 3; i++) { uint32_t b = rd32(robot + 1248 + 4 * i); memcpy(&robot_body_p[1][i], &b, 4); }
  for (int i = 0; i < 4; i++) { uint32_t b = rd32(robot + 1264 + 4 * i); memcpy(&robot_body_q[1][i], &b, 4); }
  memcpy(robot_body_m[0], robot_body_m[1], sizeof robot_body_m[1]);
  for (int i = 0; i < 16; i++) { uint32_t b = rd32(robot + 1184 + 4 * i); memcpy(&robot_body_m[1][i], &b, 4); }
  if (robot_body_have < 2) robot_body_have++;
}
static void robot_body_write(uint32_t robot, const float *p, const float *q, const float *m) {
  for (int i = 0; i < 16; i++) { uint32_t b; memcpy(&b, &m[i], 4); wr32(robot + 1184 + 4 * i, b); }
  for (int i = 0; i < 3; i++) { uint32_t b; memcpy(&b, &p[i], 4); wr32(robot + 1248 + 4 * i, b); }
  for (int i = 0; i < 4; i++) { uint32_t b; memcpy(&b, &q[i], 4); wr32(robot + 1264 + 4 * i, b); }
}
static void robot_body_between(uint32_t robot) {
  float p[3], q[4], d = 0, n = 0;
  for (int i = 0; i < 4; i++) d += robot_body_q[0][i] * robot_body_q[1][i];
  for (int i = 0; i < 3; i++) p[i] = robot_body_p[1][i] + (robot_body_p[1][i] - robot_body_p[0][i]) * 0.5f;
  for (int i = 0; i < 4; i++) { float q0 = d < 0 ? -robot_body_q[0][i] : robot_body_q[0][i]; q[i] = robot_body_q[1][i] + (robot_body_q[1][i] - q0) * 0.5f; n += q[i] * q[i]; }
  if (n <= 0) return;
  n = 1.0f / sqrtf(n); for (int i = 0; i < 4; i++) q[i] *= n;
  float m[16]; for (int i = 0; i < 16; i++) m[i] = robot_body_m[1][i] + (robot_body_m[1][i] - robot_body_m[0][i]) * 0.5f;
  robot_body_write(robot, p, q, m); robot_body_moved = 1;
}
/* The robot's parts (its arms and the like) hang from seven points whose places, 48 bytes each
   from robot+2672, f_c007a4e4 works out from its model and hands to each part (0x8013d028), only
   when the robot takes a step. On the frames between, each part is handed its place half a step
   further. */
static float robot_part_m[2][84]; static int robot_part_have;
static void robot_parts_between(uint32_t robot) {
  memcpy(robot_part_m[0], robot_part_m[1], sizeof robot_part_m[1]);
  for (int i = 0; i < 84; i++) { uint32_t b = rd32(robot + 2672 + 4 * i); memcpy(&robot_part_m[1][i], &b, 4); }
  if (robot_part_have < 2) { robot_part_have++; return; }
  uint32_t lr = cpu.lr, r3 = cpu.r[3], r4 = cpu.r[4], r5 = cpu.r[5];
  for (int k = 0; k < 7; k++) {
    uint32_t part = rd32(robot + 2632 + 4 * k); if ((int32_t)part < 0) continue;
    for (int i = 12 * k; i < 12 * k + 12; i++) { float v = robot_part_m[1][i] + (robot_part_m[1][i] - robot_part_m[0][i]) * 0.5f; uint32_t b; memcpy(&b, &v, 4); wr32(robot + 2672 + 4 * i, b); }
    cpu.r[3] = robot; cpu.r[4] = part; cpu.r[5] = robot + 2672 + 48 * k; dispatch(m0_import[373]);
  }
  for (int i = 0; i < 84; i++) { uint32_t b; memcpy(&b, &robot_part_m[1][i], 4); wr32(robot + 2672 + 4 * i, b); }
  cpu.lr = lr; cpu.r[3] = r3; cpu.r[4] = r4; cpu.r[5] = r5;
}
/* The robot's two animation players (robot+1584 and +1588) keep their frame at +8, which its step
   moves on by two. The pose is worked out from it, so on the frames between, each player is put
   half a step further and put back before the next step. */
static uint32_t robot_anim_player[2]; static float robot_anim_frame[2][2]; static int robot_anim_have[2], robot_anim_moved;
static int robot_anim_ok(uint32_t p) { return p >= 0x80000000u && p < 0x94000000u; }
static void robot_anim_read(uint32_t robot) {
  for (int k = 0; k < 2; k++) {
    uint32_t p = rd32(robot + 1584 + 4 * k);
    if (p != robot_anim_player[k] || !robot_anim_ok(p)) { robot_anim_player[k] = p; robot_anim_have[k] = 0; }
    if (!robot_anim_ok(p)) continue;
    uint32_t b = rd32(p + 8); robot_anim_frame[k][0] = robot_anim_frame[k][1]; memcpy(&robot_anim_frame[k][1], &b, 4);
    if (robot_anim_have[k] < 2) robot_anim_have[k]++;
  }
}
static void robot_anim_between(uint32_t robot) {
  for (int k = 0; k < 2; k++) {
    uint32_t p = robot_anim_player[k];
    if (robot_anim_have[k] < 2 || p != rd32(robot + 1584 + 4 * k)) continue;
    float d = robot_anim_frame[k][1] - robot_anim_frame[k][0];
    if (d <= 0 || d > 8) continue;  // Looped round or jumped: left where the step put it.
    float v = robot_anim_frame[k][1] + d * 0.5f; uint32_t b; memcpy(&b, &v, 4); wr32(p + 8, b); robot_anim_moved = 1;
  }
}
static void robot_anim_back(uint32_t robot) {
  if (!robot_anim_moved) return;
  robot_anim_moved = 0;
  for (int k = 0; k < 2; k++) { uint32_t p = robot_anim_player[k]; if (robot_anim_have[k] < 1 || p != rd32(robot + 1584 + 4 * k)) continue;
    uint32_t b; memcpy(&b, &robot_anim_frame[k][1], 4); wr32(p + 8, b); }
}
static void robot_cam_between(void) {
  static const int at[3] = {40, 28, 16};
  uint32_t lr = cpu.lr, sp = cpu.r[1]; cpu.r[1] = sp - 128;
  for (int i = 0; i < 9; i++) { float v = robot_cam_v[1][i] + (robot_cam_v[1][i] - robot_cam_v[0][i]) * 0.5f; uint32_t b; memcpy(&b, &v, 4); wr32(cpu.r[1] + at[i / 3] + 4 * (i % 3), b); }
  cpu.r[3] = robot_cam_reg[0]; cpu.r[4] = robot_cam_reg[1]; cpu.f[1] = cpu.p[1] = robot_cam_f1;
  cpu.r[5] = cpu.r[1] + 40; cpu.r[6] = cpu.r[1] + 28; cpu.r[7] = cpu.r[1] + 16;
  dispatch(m0_import[396]);
  cpu.r[1] = sp; cpu.lr = lr;
}
static void f_c007a874_body(void);
static void robot_half_set(uint32_t robot, double place) {
  uint32_t lr = cpu.lr; cpu.r[3] = rd32(robot + 2560); cpu.f[1] = cpu.p[1] = place;
  dispatch(m0_import[236]); cpu.lr = lr; cpu.r[3] = robot;
}
void f_c007a874(void) {
  uint32_t a = cpu.r[13] - 32496u, s = rd32(a), robot = cpu.r[3];
  if (s != 0x3f800000u) { robot_half_places = 0; robot_cam_have = 0; robot_body_have = 0; robot_body_moved = 0; robot_part_have = 0; robot_anim_have[0] = robot_anim_have[1] = 0; robot_anim_moved = 0; f_c007a874_body(); return; }
  static unsigned tick; robot_half_skip = tick++ & 1;
  uint32_t st = rd32(robot + 2324);
  int smooth = robot_half_places >= 2 && (st == 3 || st == 4 || st == 8);
  if (robot_half_skip) {
    if (smooth) robot_half_set(robot, robot_half_place[1] + (robot_half_place[1] - robot_half_place[0]) * 0.5);
    if (robot_cam_have >= 2) robot_cam_between();
    if (robot_body_have >= 2) robot_body_between(robot);
    robot_parts_between(robot);
    robot_anim_between(robot);
    return;
  }
  if (smooth) robot_half_set(robot, robot_half_place[1]);
  robot_anim_back(robot);
  if (robot_body_moved) { robot_body_write(robot, robot_body_p[1], robot_body_q[1], robot_body_m[1]); robot_body_moved = 0; }
  wr32(a, 0x40000000u); cpu.f[1] = cpu.p[1] = 2.0; robot_half_inside = 1; robot_half_placed = 0; robot_cam_sent = 0;
  f_c007a874_body();
  robot_half_inside = 0; wr32(a, s);
  if (!robot_half_placed) robot_half_places = 0;
  if (!robot_cam_sent) robot_cam_have = 0;
  robot_body_read(robot); robot_anim_read(robot);
}
"""
ROBOT_CAMERA_FUNCTION = "void f_c007f2fc(void) {"
ROBOT_CAMERA = " if (1) { cpu.lr = (m0_code + 0x7ff38u); dispatch(m0_import[396]); }"
ROBOT_CAMERA_SEEN = (
    "{ extern int robot_cam_sent, robot_cam_have; extern uint32_t robot_cam_reg[2]; extern double robot_cam_f1; extern float robot_cam_v[2][9];\n"
    "  static const int at[3] = {40, 28, 16}; memcpy(robot_cam_v[0], robot_cam_v[1], sizeof robot_cam_v[1]);\n"
    "  for (int i = 0; i < 9; i++) { uint32_t b = rd32(cpu.r[1] + at[i / 3] + 4 * (i % 3)); memcpy(&robot_cam_v[1][i], &b, 4); }\n"
    "  robot_cam_reg[0] = cpu.r[3]; robot_cam_reg[1] = cpu.r[4]; robot_cam_f1 = cpu.f[1]; if (robot_cam_have < 2) robot_cam_have++; robot_cam_sent = 1; }\n")
ROBOT_CAMERA_STEP = "void f_c0083db8(void) {"
ROBOT_CAMERA_WRAP = (
    "extern int robot_half_inside, robot_half_skip;\n"
    "static void f_c0083db8_body(void);\n"
    "void f_c0083db8(void) {\n"
    "  uint32_t a = cpu.r[13] - 32496u, s = rd32(a);\n"
    "  if (s != 0x3f800000u || robot_half_inside) { f_c0083db8_body(); return; }\n"
    "  if (robot_half_skip) return;\n"
    "  wr32(a, 0x40000000u); f_c0083db8_body(); wr32(a, s);\n"
    "}\n")


def _one_function(files, function):
    found = [path for path in files if function in path.read_text()]
    return found[0] if len(found) == 1 else None


def half_rate_robot(folder):
    """Makes the robot's step run at 30 steps a second at 60 (see ROBOT_CODE). Returns a line for
    what it did, or why it didn't."""
    files = sorted(Path(folder).glob("*.c"))
    step, camera, camera_step = (_one_function(files, f) for f in (ROBOT_STEP, ROBOT_CAMERA_FUNCTION, ROBOT_CAMERA_STEP))
    if not (step and camera and camera_step):
        return ["robot at half rate: not found"]
    if ROBOT_MARK in step.read_text():
        return ["robot at half rate: already changed"]
    text = step.read_text()
    start = text.index(ROBOT_STEP)
    end = text.index("\n}\n", start)
    body = text[start:end]
    if body.count(ROBOT_PLACE) != 1 or camera.read_text().count(ROBOT_CAMERA) != 1 or camera_step.read_text().count(ROBOT_CAMERA_STEP) != 1:
        return ["robot at half rate: not as expected, left alone"]
    body = body.replace(ROBOT_PLACE, ROBOT_PLACE_SEEN + ROBOT_PLACE, 1)
    body = body.replace(ROBOT_STEP, "static void f_c007a874_body(void) {", 1)
    text = text[:start] + ROBOT_CODE + body + text[end:]
    if "#include <string.h>" not in text:
        text = "#include <string.h>\n" + text
    step.write_text(text)
    text = camera.read_text()
    text = text.replace(ROBOT_CAMERA, ROBOT_CAMERA_SEEN + ROBOT_CAMERA, 1)
    if "#include <string.h>" not in text:
        text = "#include <string.h>\n" + text
    camera.write_text(text)
    text = camera_step.read_text()
    text = text.replace(ROBOT_CAMERA_STEP, ROBOT_CAMERA_WRAP + "static void f_c0083db8_body(void) {", 1)
    camera_step.write_text(text)
    return [f"{step.name}: the robot steps at 30 a second at 60, and is drawn between its steps"]


def add_hook(folder):
    """Adds the hook to a folder of generated code. Returns what it did, or None when the
    function isn't there (another game) or doesn't look as expected."""
    found = [path for path in sorted(Path(folder).glob("*.c")) if FUNCTION in path.read_text()]
    if len(found) != 1:
        return None
    path = found[0]
    text = path.read_text()
    if MARK in text:
        lines = text.split("\n")
        old = next(i for i, line in enumerate(lines) if line.startswith(MARK))
        scene_line = DEFINITIONS.split("\n")[3]
        if lines[old] == HOOK and scene_line in lines:
            return f"{path.name}: already changed"
        # An earlier version's list of half speed scenes: this one in its place.
        lines = [scene_line if line.startswith("static int half_speed_scene") else line for line in lines]
        lines[old] = HOOK  # An earlier version's hook: put this one in its place.
        text = "\n".join(lines)
        if "static int half_speed_scene" not in text:
            text = DEFINITIONS + text
        if "#include <string.h>" not in text:
            text = "#include <string.h>\n" + text
        path.write_text(text)
        return f"{path.name}: f_80013a8c's hook brought up to date"
    start = text.index(FUNCTION)
    body = text[start:text.index("\n}\n", start)]
    if EXPECTED not in body:
        return None
    text = text.replace(FUNCTION, FUNCTION + "\n" + HOOK, 1)
    text = "#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n" + DEFINITIONS + text
    path.write_text(text)
    return f"{path.name}: f_80013a8c changed; set WII_RECOMP_EXPERIMENT_FPS=60, or 60 in the video menu, to use it"


def main():
    done = add_hook(sys.argv[1])
    if not done:
        raise SystemExit("f_80013a8c isn't there, or doesn't test for 30 as expected: not Sonic Unleashed's build?")
    print(done)
    for line in fix_frame_steps(sys.argv[1]):
        print(line)


if __name__ == "__main__":
    main()
