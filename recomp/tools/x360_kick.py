"""EXPERIMENT, Sonic Unleashed: takes the Xbox 360's low kick from the player's own Xbox 360 disc,
for the modern Sonic of the Wii version (recomp/runtime/modern_kick.c), and writes it as
patada-moderna.bin: how each of Sonic's bones is turned and moved at each 60th of a second, and the two
pictures its trail is made of.

The movement and the pictures are the player's; nothing of them is kept in the repository. On the
disc they are in Sonic.ar.00 and Sonic.ar.01, archives packed with XCompress: sonic_squat_kick.anm.hkx,
a Havok animation (splines, one track for each bone), SonicRoot.skl.hkx, the bones' names,
eff_sonic_sliding1_diff.dds, the trail, and eff_common_hitshock00.dds, the flash.

Both versions have the same skeleton to the millimetre: the Wii's bones have the same names and
places, and each is only turned a quarter around its own length. So the movement needs no fitting,
only that quarter turn. The eyes and the hands' shapes are left to the Wii game.

python recomp/tools/x360_kick.py <Xbox 360 disc image, or a folder with its files> <output .bin>
"""
import math
import struct
import sys
from pathlib import Path

from x360_boost_sound import archive_file, open_fs, unpack, walk

ARCHIVES = ("Sonic.ar.00", "Sonic.ar.01")
MOVEMENT, SKELETON = "sonic_squat_kick.anm.hkx", "SonicRoot.skl.hkx"
PICTURES = ("eff_sonic_sliding1_diff.dds", "eff_common_hitshock00.dds")
# The Wii skeleton's bones, in its order. None is a bone the Wii game keeps moving by itself.
WII_BONES = [None, None, "Hips", "Spine", "Spine1", "Neck", "Head", "Ear_L", "Ear_R", "Needle_B_C", "Needle1_B_C", "Needle_B_L",
             "Needle1_B_L", "Needle_B_R", "Needle1_B_R", "Needle_U_C", "Needle1_U_C", "Needle_U_L", "Needle1_U_L", "Needle_U_R",
             "Needle1_U_R", "Nose", None, None, "Shoulder_L", "UpperArm_L", "Elbow_L", "ForeArm_L", "Hand_L", None, "Wrist_L",
             "Shoulder_R", "UpperArm_R", "Elbow_R", "ForeArm_R", "Hand_R", None, "Wrist_R", "Wing_L", "Wing_R", "Tail", "Tail1",
             "Thigh_L", "Calf_L", "Foot_L", "Toe_L", "Socks_L", "Knee_L", "Thigh_R", "Calf_R", "Foot_R", "Toe_R", "Socks_R", "Knee_R", None]
# How far a Wii bone is turned around its own length from the Xbox 360's, in degrees.
STRETCH_KEPT = 0.4
TURNED, WRISTS_TURNED = -90, {"Wrist_L": -135, "Wrist_R": -45}


# --- Quaternions, as (x, y, z, w).
def times(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def around_length(degrees):
    half = math.radians(degrees) / 2
    return (math.sin(half), 0.0, 0.0, math.cos(half))


# --- Havok's packed files (big-endian, 4-byte pointers).
class Packfile:
    def __init__(self, data):
        self.data = data
        sections = {}
        for i in range(struct.unpack_from(">I", data, 20)[0]):
            at = 64 + 48 * i
            sections[data[at:at + 19].split(b"\0")[0]] = struct.unpack_from(">7I", data, at + 20)
        self.start, local, glob, virtual, exports, _, _ = sections[b"__data__"]
        names = sections[b"__classnames__"][0]
        self.points, self.objects = {}, {}
        for at in range(self.start + local, self.start + glob, 8):
            source, target = struct.unpack_from(">II", data, at)
            if source != 0xFFFFFFFF:
                self.points[source] = target
        for at in range(self.start + glob, self.start + virtual, 12):
            source, _, target = struct.unpack_from(">III", data, at)
            if source != 0xFFFFFFFF:
                self.points[source] = target
        for at in range(self.start + virtual, self.start + exports, 12):
            source, _, name = struct.unpack_from(">III", data, at)
            if source != 0xFFFFFFFF:
                self.objects.setdefault(self.text_at(names + name), source)

    def text_at(self, at):
        return self.data[at:self.data.index(b"\0", at)].decode("ascii")

    def word(self, at):
        return struct.unpack_from(">I", self.data, self.start + at)[0]


def read_bones(data):
    """The bones' names, and where each is from its parent when he is at rest."""
    pack = Packfile(data)
    skeleton = pack.objects["hkaSkeleton"]
    count, bones, rest = pack.word(skeleton + 8), pack.points[skeleton + 12], pack.start + pack.points[skeleton + 20]
    return [pack.text_at(pack.start + pack.points[pack.points[bones + 4 * i]]) for i in range(count)], [struct.unpack_from(">3f", data, rest + 48 * i) for i in range(count)]


# --- A Havok spline animation. Its curves are little-endian even on the Xbox 360.
class Reader:
    def __init__(self, data, at):
        self.data, self.start, self.at = data, at, at

    def take(self, form):
        values = struct.unpack_from("<" + form, self.data, self.at)
        self.at += struct.calcsize("<" + form)
        return values

    def align(self, to):
        self.at = self.start + -(-(self.at - self.start) // to) * to


def turn_of_40_bits(reader):
    """Three of a quaternion's parts, 12 bits each, which one is left out, and its sign."""
    bits = int.from_bytes(bytes(reader.take("5B")), "little")
    parts = [((bits >> 12 * i & 0xFFF) - 2047) * 0.000345436 for i in range(3)]
    left_out = math.sqrt(max(0.0, 1 - sum(x * x for x in parts)))
    parts.insert(bits >> 36 & 3, -left_out if bits >> 38 & 1 else left_out)
    return parts


def spline(points, degree, knots, time):
    """A point of a B-spline (Piegl and Tiller's algorithms A2.1 and A2.2)."""
    last = len(points) - 1
    span = last if time >= knots[last + 1] else next(i for i in range(degree, last + 1) if knots[i] <= time < knots[i + 1])
    weights, left, right = [1.0] + [0.0] * degree, [0.0] * (degree + 1), [0.0] * (degree + 1)
    for j in range(1, degree + 1):
        left[j], right[j], kept = time - knots[span + 1 - j], knots[span + j] - time, 0.0
        for k in range(j):
            width = right[k + 1] + left[j - k]
            part = weights[k] / width if width else 0.0
            weights[k], kept = kept + right[k + 1] * part, left[j - k] * part
        weights[j] = kept
    return [sum(weights[j] * points[span - degree + j][i] for j in range(degree + 1)) for i in range(len(points[0]))]


def curve_head(reader):
    last, degree = reader.take("H")[0], reader.take("B")[0]
    return last + 1, degree, reader.take("%dB" % (last + degree + 2))


def read_vector(reader, mask, wide, usual):
    if not mask:
        return lambda time: [usual] * 3
    count = 0
    if mask >> 4:
        count, degree, knots = curve_head(reader)
        reader.align(4)
    spans = [reader.take("2f") if mask >> (4 + i) & 1 else reader.take("f") if mask >> i & 1 else (usual,) for i in range(3)]
    if not count:
        return lambda time: [span[0] for span in spans]
    form, most = ("H", 65535) if wide else ("B", 255)
    points = []
    for _ in range(count):
        points.append([span[0] + (span[1] - span[0]) * reader.take(form)[0] / most if len(span) == 2 else span[0] for span in spans])
    reader.align(4)
    return lambda time: spline(points, degree, knots, time)


def read_movement(data):
    """(frames, for each bone its (place, turn, size) as functions of the frame)."""
    pack = Packfile(data)
    animation = pack.objects["hkaSplineSkeletalAnimation"]
    tracks, frames, blocks = pack.word(animation + 16), pack.word(animation + 36), pack.word(animation + 40)
    if blocks != 1:
        raise ValueError("the animation isn't in one piece")
    reader = Reader(data, pack.start + pack.points[animation + 112])
    masks = [reader.take("4B") for _ in range(tracks)]
    reader.align(4)
    bones = []
    for packing, place_mask, turn_mask, scale_mask in masks:
        place = read_vector(reader, place_mask, packing & 3, 0.0)
        if turn_mask and packing >> 2 & 15 != 1:
            raise ValueError("turns packed in a way this doesn't read")
        if turn_mask >> 4:
            count, degree, knots = curve_head(reader)
            turns = [turn_of_40_bits(reader) for _ in range(count)]
            turn = lambda time, turns=turns, degree=degree, knots=knots: spline(turns, degree, knots, time)
        elif turn_mask:
            turn = lambda time, still=turn_of_40_bits(reader): still
        else:
            turn = lambda time: (0.0, 0.0, 0.0, 1.0)
        reader.align(4)
        bones.append((place, turn, read_vector(reader, scale_mask, packing >> 6, 1.0)))
    return frames, bones


# --- A DDS picture, packed as DXT1 or DXT5, to rows of red, green, blue and alpha bytes.
def picture(data):
    height, width = struct.unpack_from("<II", data, 12)
    kind = data[84:88]
    if data[:4] != b"DDS " or kind not in (b"DXT1", b"DXT5"):
        raise ValueError("a picture isn't DXT1 or DXT5")
    out, at = bytearray(width * height * 4), 128
    for top in range(0, height, 4):
        for left in range(0, width, 4):
            alphas, alpha_bits = [255] * 8, 0
            if kind == b"DXT5":
                a0, a1 = data[at], data[at + 1]
                between = [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)] if a0 > a1 else [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255]
                alphas, alpha_bits = [a0, a1] + between, int.from_bytes(data[at + 2:at + 8], "little")
                at += 8
            ends = struct.unpack_from("<2H", data, at)
            (r0, g0, b0), (r1, g1, b1) = [((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31) for c in ends]
            colors = [(r0, g0, b0), (r1, g1, b1)]
            if kind == b"DXT5" or ends[0] > ends[1]:
                colors += [((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3), ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3)]
            else:
                colors += [((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2), (0, 0, 0)]
            bits = struct.unpack_from("<I", data, at + 4)[0]
            at += 8
            for i in range(16):
                x, y = left + i % 4, top + i // 4
                if x < width and y < height:
                    out[(y * width + x) * 4:(y * width + x) * 4 + 4] = bytes(colors[bits >> 2 * i & 3]) + bytes([alphas[alpha_bits >> 3 * i & 7]])
    return width, height, bytes(out)


def disc_files(source, wanted):
    """The wanted archives' files, from a folder or from a disc image."""
    source, archives = Path(source), []
    if source.is_dir():
        for name in wanted:
            found = sorted(source.rglob(name), key=lambda path: len(path.parts))
            if found:  # The languages' folders have others with the same names, further in.
                archives.append(found[0].read_bytes())
    else:
        image, base, root, size = open_fs(source)
        for name, sector, length in walk(image, base, root, size):
            if name in wanted:
                image.seek(base + sector * 2048)
                archives.append(image.read(length))
    if len(archives) != len(wanted):
        raise SystemExit("this isn't Sonic Unleashed's Xbox 360 disc: " + " and ".join(wanted) + " aren't there")
    archives = [unpack(data) if data[:4] == b"\x0f\xf5\x12\xee" else data for data in archives]
    return lambda name: next((found for found in (archive_file(data, name) for data in archives) if found), None)


def main():
    source, output = sys.argv[1], sys.argv[2]
    file = disc_files(source, ARCHIVES)
    files = {name: file(name) for name in (MOVEMENT, SKELETON) + PICTURES}
    missing = [name for name, data in files.items() if not data]
    if missing:
        raise SystemExit("not on this disc: " + ", ".join(missing))
    frames, bones = read_movement(files[MOVEMENT])
    names, rest = read_bones(files[SKELETON])
    out = bytearray(b"PATADA01" + struct.pack("<II", frames, len(WII_BONES)))
    for frame in range(frames):
        for name in WII_BONES:
            if not name:
                out += struct.pack("<7f", 0, 0, 0, 0, 0, 0, 0)  # The game's own.
                continue
            bone = names.index(name)
            place, turn = (curve(frame) for curve in bones[bone][:2])
            size = math.sqrt(sum(part * part for part in turn))
            # In its parent's turned axes: back by the parent's quarter, the Xbox 360's turn, and its own.
            turn = times(times(around_length(-TURNED), [part / size for part in turn]), around_length(WRISTS_TURNED.get(name, TURNED)))
            # How far the bone is from its place at rest. The kick stretches his leg by up to
            # 20 cm, too much for the Wii's model, whose foot comes off: it gets less of it.
            kept = 1 if name == "Hips" else STRETCH_KEPT
            x, y, z = ((now - still) * kept for now, still in zip(place, rest[bone]))
            out += struct.pack("<7f", x, -z, y, *turn)
    for name in PICTURES:
        width, height, pixels = picture(files[name])
        out += struct.pack("<II", width, height) + pixels
    Path(output).write_bytes(out)
    print("wrote", output, "%d frames" % frames)


if __name__ == "__main__":
    main()
