"""EXPERIMENT, Sonic Unleashed: takes the Xbox 360 Werehog's movements and combos from the player's own
Xbox 360 game, for the "360test" Werehog of the Wii version (recomp/runtime/werehog_360.c), and
writes them as werehog-360.bin.

Everything in that file is the player's; nothing of it is kept in the repository. On the Xbox 360
the movements are in EvilSonic.ar.*, evilsonic_*.anm.hkx, Havok animations (splines, a track for
each of 171 bones), and the combos in #Application.ar.*, EvilAttackAction1.xml: which blow follows
which with each button, when the button counts, when a blow lands and what leaves a trail. On the Wii his
skeleton is in cmn_sv_evil.onz, evil_skelton_wii.hkx.

The Wii's skeleton is the Xbox 360's with fewer bones: one hand without fingers, every other piece
of the arms, and no face. At rest they are in the same places to a centimetre or two, but their axes
point elsewhere. So each bone is taken where it is from his feet, not from its parent, and keeps
from the Xbox 360's bone the same distance and turn as when both are at rest.

python recomp/tools/x360_werehog.py <Xbox 360 disc image, or a folder with its files> <cmn_sv_evil.onz> <output .bin>
"""
import math
import struct
import sys
import xml.etree.ElementTree as ElementTree
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from x360_kick import Packfile, disc_files, picture, read_movement, times

ARCHIVES = ("EvilSonic.ar.00", "EvilSonic.ar.01", "EvilSonic.ar.02", "#Application.ar.00")
SKELETON, COMBOS, PICTURES = "EvilRoot.skl.hkx", "EvilAttackAction1.xml", ("eff_evil_punch1.dds",)
OTHER_NAMES = {"Head1": "Head", "Hand_L1": "Hand_L", "Hand_R1": "Hand_R"}
# The Wii's motions, by their number in its file, and the Xbox 360's for each: its name, and how its time goes. "=" is
# stretched to last what the Wii's does, "~" goes at its own speed over and over, and a "+" more moves
# him so that his hands are where the Wii's are, for what he hangs from. The others stay the Wii's.
MOTIONS = {
    0: "~idleA", 2: "=run", 3: "=dashS", 4: "~dash", 5: "~dashL", 6: "~dashR", 7: "=dash_break", 8: "~dash_jump",
    9: "=dash_jumpE", 10: "=dash_jumpS", 12: "~jumpD", 13: "~jumpF", 14: "=jumpVEL", 15: "=jumpVES", 16: "=jumpVS",
    17: "=jumpVS2", 18: "~+cliff_idle", 19: "=+cliff_moveR", 20: "=+cliff_moveL", 21: "=+cliff_climb", 25: "~+cliff_gripFAS_loop",
    31: "=damageMF", 32: "=damageMB", 33: "=damageLF", 34: "=damageLB", 35: "=standupF", 36: "=standupC",
    37: "~damageLFE_loop", 38: "~damageLBE_loop", 39: "=damageLFE", 40: "=damageLBE",
    45: "~+handle_idle", 52: "=+hbarBR", 53: "=+hbarFR", 57: "~+hbar_idleR", 60: "~+hbarBRloop", 61: "~+hbarFRloop", 62: "~+pillar_idle", 65: "=+pillar_turnL", 66: "=+pillar_turnR", 67: "=+pillar_up",
    69: "~guard_idle", 70: "=guardE", 71: "=guard_impactF", 72: "=guard_escapeB", 73: "=guard_escapeF", 74: "=guard_escapeL",
    75: "=guard_escapeR", 116: "~idleA", 117: "~idleA", 126: "~+hbar_idleR",
    165: "~dash", 166: "=standupF", 167: "=standupC",
}
KEYS = ("KEY__YDown", "KEY__XDown", "KEY__ADown", "KEY__Land", "KEY__AirCombo", "KEY__End")
LIMBS = {"R": 0, "L": 1, "RF": 2, "LF": 3}
MOST_TRAILS = 4


def unpack_lz11(data):
    size, at, out = int.from_bytes(data[1:4], "little"), 4, bytearray()
    if data[0] != 0x11:
        raise SystemExit("cmn_sv_evil.onz isn't packed as expected")
    if not size:
        size, at = int.from_bytes(data[4:8], "little"), 8
    while len(out) < size:
        flags, at = data[at], at + 1
        for bit in range(8):
            if len(out) >= size:
                break
            if not flags & 0x80 >> bit:
                out.append(data[at])
                at += 1
                continue
            kind = data[at] >> 4
            more = {0: 1, 1: 2}.get(kind, 0)
            head = int.from_bytes(data[at:at + 2 + more], "big")
            at += 2 + more
            length = ((head >> 12) & (0xFF if kind == 0 else 0xFFFF)) + (0x11 if kind == 0 else 0x111) if more else kind + 1
            back = (head & 0xFFF) + 1
            for _ in range(length):
                out.append(out[-back])
    return bytes(out)


def find_in(archive, wanted):
    """A file of a Wii archive, or of an archive in it."""
    for i in range(struct.unpack_from("<I", archive, 4)[0]):
        name, start, size = struct.unpack_from("<56sII", archive, 8 + i * 0x40)
        data = archive[start:start + size]
        if name.split(b"\0")[0].decode("latin-1").split("/")[-1].lower() == wanted:
            return data
        found = find_in(data, wanted) if data[:4] == b"one." else None
        if found:
            return found
    return None


# --- Bones. A place is (x, y, z) in metres, a turn a quaternion.
def back(turn):
    return -turn[0], -turn[1], -turn[2], turn[3]


def turned(turn, v):
    x, y, z = times(times(turn, (*v, 0.0)), back(turn))[:3]
    return x, y, z


def one_long(turn):
    size = math.sqrt(sum(part * part for part in turn)) or 1.0
    return tuple(part / size for part in turn)


def from_feet(bones, parents):
    """Where each bone is from his feet, from where each is from its parent."""
    out = []
    for (place, turn), parent in zip(bones, parents):
        if parent >= 0:
            start, around = out[parent]
            place, turn = tuple(a + b for a, b in zip(start, turned(around, place))), times(around, turn)
        out.append((tuple(place), one_long(turn)))
    return out


def read_skeleton(data, metre):
    data += b"\xff" * 64
    pack = Packfile(data)
    skeleton = pack.objects["hkaSkeleton"]
    count = pack.word(skeleton + 8)
    parents = struct.unpack_from(">%dh" % count, data, pack.start + pack.points[skeleton + 4])
    bones, rest = pack.points[skeleton + 12], pack.start + pack.points[skeleton + 20]
    names = [pack.text_at(pack.start + pack.points[pack.points[bones + 4 * i]]).split(".")[-1] for i in range(count)]
    places = []
    for i in range(count):
        values = struct.unpack_from(">8f", data, rest + 48 * i)
        places.append((tuple(value / metre for value in values[:3]), values[4:]))
    return names, parents, places


def pack_clip(job):
    name, data, (x_names, x_parents, x_rest), (w_names, w_parents, w_rest) = job
    frames, curves = read_movement(data + b"\xff" * 64)
    x_still, w_still = from_feet(x_rest, x_parents), from_feet(w_rest, w_parents)
    pairs = []
    for i, bone in enumerate(w_names):
        bone = OTHER_NAMES.get(bone, bone)
        if bone not in x_names:
            pairs.append(None)
            continue
        j = x_names.index(bone)
        away = turned(back(x_still[j][1]), [a - b for a, b in zip(w_still[i][0], x_still[j][0])])
        pairs.append((j, away, one_long(times(back(x_still[j][1]), w_still[i][1]))))
    out = bytearray()
    for frame in range(frames):
        now = from_feet([(place(frame), one_long(turn(frame))) for place, turn, _ in curves], x_parents)
        placed, record = [None] * len(w_names), [None] * len(w_names)
        for i, pair in enumerate(pairs):
            parent = w_parents[i]
            if not pair:
                placed[i] = (now[0][0], w_still[i][1]) if parent < 0 else None
                record[i] = struct.pack("<3h4h3Bx", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)  # The game's own.
                continue
            j, away, around = pair
            place = tuple(a + b for a, b in zip(now[j][0], turned(now[j][1], away)))
            turn = one_long(times(now[j][1], around))
            placed[i] = place, turn
            size = curves[j][2](frame)
            # A size along each of the Wii bone's axes, which are the Xbox 360's turned.
            sizes = [math.sqrt(sum((part * s) ** 2 for part, s in zip(turned(around, axis), size))) for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1))]
            if parent >= 0:
                start, facing = placed[parent]
                place, turn = turned(back(facing), [a - b for a, b in zip(place, start)]), one_long(times(back(facing), turn))
            record[i] = struct.pack("<3h4h3Bx", *(max(-32767, min(32767, round(value * 8192))) for value in place),
                                    *(round(value * 32767) for value in turn), *(max(1, min(255, round(value * 64))) for value in sizes))
        # The game keeps the three hair pieces' bones, which the file has after the first, at the end.
        for i in [0, *range(4, len(w_names)), 1, 2, 3]:
            out += record[i]
    return name, frames, bytes(out)


def values_of(element):
    return {child.tag: values_of(child) if len(child) else (child.text or "").strip().rstrip("f") for child in element}


def frame_of(values, key):
    try:
        return float(values.get(key, -1))
    except ValueError:
        return -1.0


def read_combos(data):
    root = ElementTree.fromstring(data.decode("utf-8-sig"))
    motions = {values["MotionName"]: values for values in map(values_of, root.find("MotionList"))}
    actions = {}
    for action in map(values_of, root.find("ActionList")):
        actions[action["ActionName"]] = action  # The last of a name is the one for the highest level.
    return motions, [action for action in actions.values() if action.get("MotionName") in motions]


def main():
    source, wii, output = sys.argv[1], sys.argv[2], sys.argv[3]
    file = disc_files(source, ARCHIVES)
    skeleton = file(SKELETON)
    combos = file(COMBOS)
    if not skeleton or not combos:
        raise SystemExit("not on this disc: " + (COMBOS if skeleton else SKELETON))
    x_bones = read_skeleton(skeleton, 1)
    w_bones = read_skeleton(find_in(unpack_lz11(Path(wii).read_bytes()), "evil_skelton_wii.hkx"), 10)
    motions, actions = read_combos(combos)
    names = sorted({name.lstrip("~=+") for name in MOTIONS.values()} | {"attack" + motions[action["MotionName"]]["FileName"] for action in actions})
    jobs = []
    for name in names:
        data = file("evilsonic_%s.anm.hkx" % name)
        if data:
            jobs.append((name, data, x_bones, w_bones))
        else:
            print("no movement called", name)
    with ProcessPoolExecutor() as pool:
        clips = list(pool.map(pack_clip, jobs))
    number = {name: i for i, (name, _, _) in enumerate(clips)}
    actions = [action for action in actions if "attack" + motions[action["MotionName"]]["FileName"] in number]
    action_number = {action["ActionName"]: i for i, action in enumerate(actions)}

    out = bytearray(b"WERE3601" + struct.pack("<IIII", len(w_bones[0]), len(clips), len(actions), max(MOTIONS) + 1))
    start = 0
    for name, frames, data in clips:
        out += struct.pack("<24sII", name.encode(), frames, start)
        start += len(data)
    for i in range(max(MOTIONS) + 1):
        wanted = MOTIONS.get(i, "")
        clip = number.get(wanted.lstrip("~=+"), -1)
        out += struct.pack("<hBB", clip, wanted[:1] == "~", "+" in wanted[:2])
    for action in actions:
        motion = motions[action["MotionName"]]
        collision, effect = motion.get("Collision") or {}, motion.get("Effect") or {}
        lands = [frame_of(collision, key) for key in collision if "Start" in key and frame_of(collision, key) > 0]
        ends = [frame_of(collision, key) for key in collision if "End" in key and frame_of(collision, key) > 0]
        out += struct.pack("<24si", action["ActionName"].encode(), number["attack" + motion["FileName"]])
        out += struct.pack("<6i", *(action_number.get(action.get(key, ""), -1) for key in KEYS))
        out += struct.pack("<10f", frame_of(action, "KEY__StartFrame"), frame_of(action, "KEY__EndFrame"), frame_of(action, "WaitEndMotionEndFrame"),
                           min(lands, default=-1), min((end for end in ends if end > min(lands, default=-1)), default=-1), frame_of(motion, "MotionFirstSpeed"), frame_of(motion, "MiddleSpeed"),
                           frame_of(motion, "EndSpeed"), frame_of(motion, "MotionSpeed_FirstFrame"), frame_of(motion, "MotionSpeed_MiddleFrame"))
        trails = []
        for limb, code in LIMBS.items():
            for i in range(1, 4):
                first = frame_of(effect, "%sEffect_Start%d" % (limb, i))
                last = frame_of(effect, "%sEffect_End%d" % (limb, i))
                if first >= 0 and last > first:
                    trails.append((code, first, last, frame_of(effect, "%sEffect_Size%d" % (limb, i))))
                first = frame_of(effect, "%sClaw_Start%d" % (limb, i))
                if first >= 0:
                    trails.append((code + 4, first, first + 30 * max(0.0, frame_of(effect, "%sClaw_ContinueTime%d" % (limb, i))), 1.0))
        for i in range(MOST_TRAILS):
            out += struct.pack("<ifff", *(trails[i] if i < len(trails) else (-1, 0, 0, 0)))
    for name in PICTURES:
        data = file(name)
        width, height, pixels = picture(data) if data else (0, 0, b"")
        out += struct.pack("<II", width, height) + pixels
    for _, _, data in clips:
        out += data
    Path(output).write_bytes(out)
    print("wrote", output, "%d movements, %d blows, %.1f MB" % (len(clips), len(actions), len(out) / 1e6))


if __name__ == "__main__":
    main()
