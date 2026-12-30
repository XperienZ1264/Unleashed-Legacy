"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: the title screen's logo in the player's language.

The American disc holds three logos (one_wii/title): ui_title_jpn, "Sonic World Adventure";
ui_title_us, "Sonic Unleashed"; and ui_title_eu, the same with its French title, "La
malédiction du hérisson", under it. 0x802f5df0 says which one to read and to make, 0, 1 or 2,
but only looks at a byte (0x8086ef2e) that nothing on this disc sets, so the American one is
shown in every language. Here it goes by the language instead, which the game keeps in the
byte at 0x8086f108 (0 Japanese, 1 English, 3 French, 4 German, 5 Italian, 6 Spanish).
Everything after that is the game's own, the Japanese logo's movements included.

The words under the logo already come from each language's own files. Japanese has "GAME START"
and "OPTION", in Latin letters, as its own version does.

emit.py calls add_hooks on every title it writes. A game without this function, or where it
doesn't look as expected (another version), is left alone. It is per-game code, which the
project's rules keep out of the console: an experiment on its own branch.

By hand, on a build written before: python recomp/translate/experiment_title_logo.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* title_logo */"
START = "\nvoid f_802f5df0(void) {"
ASKS = "cpu.r[4] = rd8((cpu.r[13] + -5970));\n"
HOOK = f"{MARK} {{ uint32_t language = rd8(0x8086f108u); cpu.r[3] = language == 0 ? 0u : language == 3 ? 2u : 1u; return; }}\n"


def add_hooks(folder):
    """Changes the function in a folder of generated code. Returns what it did, or None when
    the function isn't there (another game) or doesn't look as expected."""
    found = [(path, text) for path in sorted(Path(folder).glob("*.c")) if START in (text := path.read_text())]
    if len(found) != 1:
        return None
    path, before = found[0]
    text = "".join(line for line in before.splitlines(True) if not line.startswith(MARK))
    begin = text.index(START)
    end = text.index("\n}\n", begin)
    body = text[begin:end]
    if body.count(ASKS) != 1:
        return None
    text = text[:begin] + body.replace(ASKS, HOOK + ASKS) + text[end:]
    if text != before:  # A file left as it was isn't built again.
        path.write_text(text)
    return f"{path.name}: the title's logo in the player's language"


def main():
    done = add_hooks(sys.argv[1])
    if not done:
        raise SystemExit("the title's function isn't there, or doesn't look as expected: not Sonic Unleashed's build?")
    print(done)


if __name__ == "__main__":
    main()
