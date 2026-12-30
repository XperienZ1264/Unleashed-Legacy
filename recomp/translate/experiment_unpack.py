"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the disc's packed files unpacked without the Wii's registers.

Most of a stage's files are packed (the SDK's LZ, both of its forms), and the library unpacks them a byte
at a time (0x80660c04). Translated, each byte went through the Wii's registers in memory, which was the
longest single piece of work in loading a stage. This does the same steps on plain variables, whole
groups of eight at a time, and hands the registers back after each 32 KB, where the game can be
interrupted as before. What the library leaves in memory, and where it stops, are the same.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_unpack.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* unpack */"
START = "\nvoid f_80660c04(void) {"
GROUP = "L_80660c60:;\n"
# What makes it the library's: its two longer lengths, a short match's, and how far back one reaches.
SIGNS = ("cpu.r[11] = cpu.r[11] + (uint32_t)(273);", "cpu.r[11] = cpu.r[11] + (uint32_t)(17);", "cpu.r[11] = cpu.r[11] + (uint32_t)(3);",
         "cpu.r[3] = (rotl(cpu.r[5], 8) & 0xf00u) | (cpu.r[3] & 0xfffff0ffu);")
HOOK = f"{MARK} unpack_groups(); goto L_80660d38;\n"
CODE = """static void unpack_groups(void) {
  uint32_t from = cpu.r[8], to = cpu.r[4], left = cpu.r[9];
  const uint32_t longer = cpu.r[7], stop = to + 32768;
  while (left && (int32_t)(to - stop) < 0) {
    uint32_t kinds = rd8(from++);
    for (int i = 0; i < 8 && left; i++, kinds <<= 1) {
      if (!(kinds & 0x80)) { wr8(to, rd8(from)); to++, from++, left--; continue; }
      uint32_t first = rd8(from), count = first >> 4;
      if (!longer) count += 3;
      else if (count == 1) count = ((first & 15) << 12 | rd8(from + 1) << 4 | rd8(from + 2) >> 4) + 273, from += 2;
      else if (count == 0) count = ((first & 15) << 4 | rd8(from + 1) >> 4) + 17, from++;
      else count++;
      const uint32_t back = ((rd8(from) & 15) << 8 | rd8(from + 1)) + 1;
      from += 2;
      if (count > left) count = left;
      left -= count;
      for (; count; count--, to++) wr8(to, rd8(to - back));
    }
  }
  cpu.r[8] = from, cpu.r[4] = to, cpu.r[9] = left;
}
"""


def add_hooks(folder):
    """Adds the lines to a folder of generated code. Returns what it did, or None when the
    function isn't there (another game) or doesn't look as expected."""
    found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if START in (text := path.read_text())]
    if len(found) != 1:
        return None
    path, before = found[0]
    code = "".join(f"{MARK} {line}\n" for line in CODE.splitlines())
    text = "".join(line for line in before.splitlines(True) if not line.startswith(MARK))
    begin = text.index(START) + 1
    body = text[begin:text.index("\n}\n", begin)]
    if body.count(GROUP) != 1 or any(body.count(sign) != 1 for sign in SIGNS):
        return None
    text = text[:begin] + code + body.replace(GROUP, GROUP + HOOK) + text[begin + len(body):]
    if text != before:
        path.write_text(text)
    return f"{path.name}: packed files unpacked on plain variables"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the unpacking isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
