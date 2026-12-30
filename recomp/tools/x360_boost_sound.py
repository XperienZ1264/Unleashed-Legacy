"""EXPERIMENT, Sonic Unleashed: takes the Xbox 360's boost sound from the player's own Xbox 360
disc, for the modern boost of the Wii version (recomp/runtime/boost_sound.c), and writes it as
boost-moderno-sonido.wav: 16-bit stereo at 32 kHz.

The sound is the player's; nothing of it is kept in the repository. On the disc it is in
SuperSonic.ar.00, an archive packed with XCompress (LZX), as se_player_sonic.csb, a CRI sound
bank whose sounds are CRI ADX. The cue sn_boost plays two of them together, 35_sn_boost_00 (the
boom) and 35_sn_boost_02 (the rush of air); they are mixed, cut to three seconds with a fade
and brought to 32 kHz.

Everything is read with the standard library: the disc's file system (XDVDFS), XCompress (LZX, written
from the format's description), the archive, the bank's @UTF tables and ADX.

python recomp/tools/x360_boost_sound.py <Xbox 360 disc image> <output .wav>
"""
import math
import os
import struct
import sys

# --- The disc's file system (XDVDFS).
MAGIC = b"MICROSOFT*XBOX*MEDIA"
def open_fs(path):
    f = open(path, "rb")
    for base in (0, 0xFD90000, 0x2080000, 0x18300000):
        f.seek(base + 32 * 2048)
        if f.read(20) == MAGIC:
            root_sector, root_size = struct.unpack("<II", f.read(8))
            return f, base, root_sector, root_size
    raise SystemExit("no XDVDFS found")
def walk(f, base, sector, size, prefix=""):
    f.seek(base + sector * 2048); data = f.read(size)
    seen = set(); stack = [0]
    while stack:
        off = stack.pop()
        if off in seen or off * 4 + 14 > len(data): continue
        seen.add(off)
        p = off * 4
        left, right, start, length, attr, nlen = struct.unpack("<HHIIBB", data[p:p + 14])
        if left == 0xFFFF: continue
        name = data[p + 14:p + 14 + nlen].decode("latin-1")
        if left: stack.append(left)
        if right: stack.append(right)
        full = prefix + name
        if attr & 0x10:
            if length: yield from walk(f, base, start, length, full + "/")
        else:
            yield full, start, length


# --- XCompress (LZX).
MIN_MATCH = 2
NUM_CHARS = 256
PRETREE_NUM = 20
ALIGNED_NUM = 8
NUM_PRIMARY_LENGTHS = 7
NUM_SECONDARY_LENGTHS = 249
POSITION_BASE = [0]
EXTRA_BITS = []
for i in range(51):
    e = 0 if i < 4 else min((i - 2) >> 1, 17)
    EXTRA_BITS.append(e)
for i in range(1, 51):
    POSITION_BASE.append(POSITION_BASE[-1] + (1 << EXTRA_BITS[i - 1]))


class Bits:
    def __init__(self, data):
        self.d = data; self.p = 0; self.buf = 0; self.left = 0

    def ensure(self, n):
        while self.left < n:
            if self.p + 1 < len(self.d):
                w = self.d[self.p] | self.d[self.p + 1] << 8
            elif self.p < len(self.d):
                w = self.d[self.p]
            else:
                w = 0
            self.p += 2
            self.buf = (self.buf << 16) | w
            self.left += 16

    def peek(self, n):
        self.ensure(n)
        return (self.buf >> (self.left - n)) & ((1 << n) - 1)

    def read(self, n):
        if n == 0:
            return 0
        v = self.peek(n)
        self.left -= n
        self.buf &= (1 << self.left) - 1
        return v

    def align(self):
        # Skips to the next 16-bit word.
        self.left -= self.left % 16
        self.buf &= (1 << self.left) - 1


def make_table(lengths):
    """A decoding dict: (length, code) -> symbol, as canonical Huffman."""
    table = {}
    code = 0
    maxlen = max(lengths) if lengths else 0
    for bitlen in range(1, maxlen + 1):
        for sym, l in enumerate(lengths):
            if l == bitlen:
                table[(bitlen, code)] = sym
                code += 1
        code <<= 1
    return table, maxlen


def decode(bits, tab):
    table, maxlen = tab
    code = 0
    for l in range(1, maxlen + 1):
        code = (code << 1) | bits.read(1)
        s = table.get((l, code))
        if s is not None:
            return s
    raise ValueError("bad huffman code")


def read_lengths(bits, lens, first, last):
    pre = [bits.read(4) for _ in range(PRETREE_NUM)]
    pt = make_table(pre)
    x = first
    while x < last:
        z = decode(bits, pt)
        if z == 17:
            y = bits.read(4) + 4
            for _ in range(y): lens[x] = 0; x += 1
        elif z == 18:
            y = bits.read(5) + 20
            for _ in range(y): lens[x] = 0; x += 1
        elif z == 19:
            y = bits.read(1) + 4
            z = decode(bits, pt)
            z = (lens[x] - z) % 17
            for _ in range(y): lens[x] = z; x += 1
        else:
            lens[x] = (lens[x] - z) % 17; x += 1


class Lzx:
    def __init__(self, window_bits):
        self.wsize = 1 << window_bits
        posn = {15: 30, 16: 32, 17: 34, 18: 36, 19: 38, 20: 42, 21: 50}[window_bits]
        self.main_elements = NUM_CHARS + (posn << 3)
        self.reset()

    def reset(self):
        self.window = bytearray(self.wsize)
        self.wpos = 0
        self.r = [1, 1, 1]
        self.main_lens = [0] * self.main_elements
        self.len_lens = [0] * NUM_SECONDARY_LENGTHS
        self.header_read = False
        self.block_remaining = 0
        self.block_type = 0
        self.intel = False

    def run(self, bits, out_len):
        """Decodes out_len bytes (one frame), returns them."""
        if not self.header_read:
            if bits.read(1):
                bits.read(16); bits.read(16)
                self.intel = True
            self.header_read = True
        start = self.wpos
        todo = out_len
        while todo > 0:
            if self.block_remaining == 0:
                self.block_type = bits.read(3)
                hi = bits.read(16); lo = bits.read(8)
                self.block_remaining = (hi << 8) | lo
                if self.block_type == 2:
                    self.aligned = make_table([bits.read(3) for _ in range(ALIGNED_NUM)])
                if self.block_type in (1, 2):
                    read_lengths(bits, self.main_lens, 0, NUM_CHARS)
                    read_lengths(bits, self.main_lens, NUM_CHARS, self.main_elements)
                    self.main = make_table(self.main_lens)
                    read_lengths(bits, self.len_lens, 0, NUM_SECONDARY_LENGTHS)
                    self.lens = make_table(self.len_lens)
                elif self.block_type == 3:
                    # The R values are the next 12 bytes, read straight from the input.
                    bits.align()
                    p = bits.p - bits.left // 8
                    bits.buf = 0; bits.left = 0; bits.p = p
                    self.r = list(struct.unpack_from("<III", bits.d, bits.p)); bits.p += 12
                else:
                    raise ValueError("bad block type %d" % self.block_type)
            n = min(self.block_remaining, todo)
            self.block_remaining -= n
            todo -= n
            if self.block_type == 3:
                chunk = bits.d[bits.p:bits.p + n]; bits.p += n
                for b in chunk:
                    self.window[self.wpos] = b; self.wpos = (self.wpos + 1) % self.wsize
                if self.block_remaining == 0 and (bits.p & 1):
                    bits.p += 1
                continue
            end = n
            while end > 0:
                sym = decode(bits, self.main)
                if sym < NUM_CHARS:
                    self.window[self.wpos] = sym; self.wpos = (self.wpos + 1) % self.wsize
                    end -= 1
                    continue
                sym -= NUM_CHARS
                length = sym & 7
                if length == NUM_PRIMARY_LENGTHS:
                    length += decode(bits, self.lens)
                length += MIN_MATCH
                slot = sym >> 3
                if slot > 2:
                    if self.block_type == 2 and EXTRA_BITS[slot] >= 3:
                        extra = EXTRA_BITS[slot] - 3
                        off = POSITION_BASE[slot] - 2 + (bits.read(extra) << 3)
                        off += decode(bits, self.aligned)
                    elif self.block_type == 2 and EXTRA_BITS[slot] > 0:
                        off = POSITION_BASE[slot] - 2 + bits.read(EXTRA_BITS[slot])
                    elif self.block_type == 2:
                        off = POSITION_BASE[slot] - 2
                    else:
                        off = POSITION_BASE[slot] - 2 + bits.read(EXTRA_BITS[slot])
                    self.r = [off, self.r[0], self.r[1]]
                elif slot == 0:
                    off = self.r[0]
                elif slot == 1:
                    off = self.r[1]; self.r[1] = self.r[0]; self.r[0] = off
                else:
                    off = self.r[2]; self.r[2] = self.r[0]; self.r[0] = off
                src = (self.wpos - off) % self.wsize
                for _ in range(length):
                    self.window[self.wpos] = self.window[src]
                    self.wpos = (self.wpos + 1) % self.wsize
                    src = (src + 1) % self.wsize
                end -= length
            if end < 0:
                raise ValueError("match ran past the block")
        if start + out_len <= self.wsize:
            return bytes(self.window[start:start + out_len])
        return bytes(self.window[start:]) + bytes(self.window[:(start + out_len) % self.wsize])


def unpack(data):
    magic, version = struct.unpack_from(">II", data, 0)
    if magic != 0x0FF512EE:
        raise ValueError("not XCompress")
    window, chunk = struct.unpack_from(">II", data, 16)
    usize, csize = struct.unpack_from(">QQ", data, 24)
    p = 0x30
    out = bytearray()
    wbits = window.bit_length() - 1
    while len(out) < usize and p < len(data):
        (bsize,) = struct.unpack_from(">I", data, p); p += 4
        block = data[p:p + bsize]; p += bsize
        lzx = Lzx(wbits)
        q = 0
        produced = 0
        while q < len(block):
            frame_out = 0x8000
            if block[q] == 0xFF:
                frame_out = block[q + 1] << 8 | block[q + 2]; q += 3
            fsize = block[q] << 8 | block[q + 1]; q += 2
            if fsize == 0:
                break
            bits = Bits(block[q:q + fsize]); q += fsize
            out += lzx.run(bits, frame_out)
            produced += frame_out
    return bytes(out[:usize])


# --- CRI sound banks (@UTF tables) and ADX.
SIZES = {0: 1, 1: 1, 2: 2, 3: 2, 4: 4, 5: 4, 6: 8, 7: 8, 8: 4, 0xA: 4, 0xB: 8}
FMT = {0: ">B", 1: ">b", 2: ">H", 3: ">h", 4: ">I", 5: ">i", 6: ">Q", 7: ">q", 8: ">f"}


def utf(data):
    assert data[:4] == b"@UTF", data[:4]
    size, = struct.unpack_from(">I", data, 4)
    t = data[8:8 + size]
    _, rows_off, str_off, data_off, name_off, ncols, row_w, nrows = struct.unpack_from(">HHIIIHHI", t, 0)

    def string(o):
        e = t.index(b"\0", str_off + o)
        return t[str_off + o:e].decode("latin-1")

    def value(kind, p):
        if kind == 0xA:
            return string(struct.unpack_from(">I", t, p)[0])
        if kind == 0xB:
            o, n = struct.unpack_from(">II", t, p)
            return t[data_off + o:data_off + o + n]
        return struct.unpack_from(FMT[kind], t, p)[0]

    cols, p = [], 24
    for _ in range(ncols):
        flag = t[p]; nm, = struct.unpack_from(">I", t, p + 1); p += 5
        storage, kind = flag & 0xF0, flag & 0x0F
        const = None
        if storage == 0x30:
            const = value(kind, p); p += SIZES[kind]
        cols.append((string(nm), storage, kind, const))
    out = []
    for r in range(nrows):
        q = rows_off + r * row_w
        row = {}
        for name, storage, kind, const in cols:
            if storage == 0x50:
                row[name] = value(kind, q); q += SIZES[kind]
            else:
                row[name] = const
        out.append(row)
    return out


def adx(data):
    """Decodes CRI ADX (standard, 4-bit) to 16-bit PCM. Returns (rate, channels, samples)."""
    assert data[0] == 0x80
    off, = struct.unpack_from(">H", data, 2)
    enc, bsize, bits, ch = data[4], data[5], data[6], data[7]
    rate, total = struct.unpack_from(">II", data, 8)
    cutoff, = struct.unpack_from(">H", data, 16)
    start = off + 4
    a = math.sqrt(2) - math.cos(2 * math.pi * cutoff / rate)
    b = math.sqrt(2) - 1
    c = (a - math.sqrt((a + b) * (a - b))) / b
    c1 = int(c * 8192); c2 = int(-(c * c) * 4096)
    per = (bsize - 2) * 8 // bits
    hist = [[0, 0] for _ in range(ch)]
    pcm = [[] for _ in range(ch)]
    p = start
    done = 0
    while done < total and p + bsize * ch <= len(data):
        for k in range(ch):
            blk = data[p:p + bsize]; p += bsize
            scale = (blk[0] << 8 | blk[1]) & 0x1FFF
            h1, h2 = hist[k]
            for i in range(per):
                byte = blk[2 + i // 2]
                n = (byte >> 4) if i % 2 == 0 else (byte & 15)
                if n >= 8: n -= 16
                s = n * scale + ((c1 * h1 + c2 * h2) >> 12)
                s = max(-32768, min(32767, s))
                pcm[k].append(s)
                h2, h1 = h1, s
            hist[k] = [h1, h2]
        done += per
    n = min(total, len(pcm[0]))
    inter = []
    for i in range(n):
        for k in range(ch):
            inter.append(pcm[k][i])
    return rate, ch, inter


def wav(path, rate, ch, samples):
    body = struct.pack("<%dh" % len(samples), *samples)
    h = b"RIFF" + struct.pack("<I", 36 + len(body)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, ch, rate, rate * 2 * ch, 2 * ch, 16)
    open(path, "wb").write(h + b"data" + struct.pack("<I", len(body)) + body)


# --- The archive (Hedgehog Engine .ar).
def archive_file(data, want):
    p = 16
    while p + 20 <= len(data):
        entry, size, offset = struct.unpack_from("<III", data, p)
        if entry == 0:
            break
        name = data[p + 20:data.index(b"\0", p + 20)].decode("latin-1")
        if name == want:
            return data[p + offset:p + offset + size]
        p += entry
    return None


def bank_sounds(bank, names):
    sounds = {}
    for table in utf(bank):
        if table["name"] != "SOUND_ELEMENT":
            continue
        for row in utf(table["utf"]):
            data = row.get("data")
            if isinstance(data, bytes) and data[:4] == b"@UTF":
                data = utf(data)[0]["data"]  # One row: the ADX and whether it loops.
            short = row["name"].rsplit("/", 1)[-1]
            if short in names and isinstance(data, bytes) and data[:1] == b"\x80":
                sounds[short] = adx(data)
    return sounds


def to_32k(rate, channels, samples):
    """Stereo floats at 32 kHz, by straight lines between samples."""
    frames = len(samples) // channels
    left = [samples[i * channels] / 32768 for i in range(frames)]
    right = [samples[i * channels + (1 if channels > 1 else 0)] / 32768 for i in range(frames)]
    out_frames = int(frames * 32000 / rate)
    out = []
    for i in range(out_frames):
        at = i * rate / 32000
        k = int(at); f = at - k; k2 = min(k + 1, frames - 1)
        out.append((left[k] * (1 - f) + left[k2] * f, right[k] * (1 - f) + right[k2] * f))
    return out


SECONDS, FADE = 3.0, 1.0


def main():
    image, output = sys.argv[1], sys.argv[2]
    f, base, root, size = open_fs(image)
    bank = None
    for name, sector, length in walk(f, base, root, size):
        if name == "SuperSonic.ar.00":
            f.seek(base + sector * 2048)
            data = f.read(length)
            if data[:4] == b"\x0f\xf5\x12\xee":
                data = unpack(data)
            bank = archive_file(data, "se_player_sonic.csb")
    if not bank:
        raise SystemExit("Sonic's sound bank isn't on this disc")
    parts = ["35_sn_boost_00_aif", "35_sn_boost_02_aif"]
    sounds = bank_sounds(bank, parts)
    if len(sounds) != len(parts):
        raise SystemExit("the boost's sounds aren't in the bank")
    tracks = [to_32k(*sounds[p]) for p in parts]
    frames = int(SECONDS * 32000)
    mixed = []
    for i in range(frames):
        l = sum(t[i][0] for t in tracks if i < len(t))
        r = sum(t[i][1] for t in tracks if i < len(t))
        fade = min(1.0, (frames - i) / (FADE * 32000))
        mixed.append((l * fade, r * fade))
    peak = max(max(abs(l), abs(r)) for l, r in mixed) or 1
    scale = 0.89 / peak  # About -1 dB at the loudest.
    samples = []
    for l, r in mixed:
        samples += [int(l * scale * 32767), int(r * scale * 32767)]
    wav(output, 32000, 2, samples)
    print("wrote", output, "%.1f seconds" % SECONDS)


if __name__ == "__main__":
    main()
