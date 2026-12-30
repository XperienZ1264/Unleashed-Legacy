# The release

`make_release.py` makes the download people install the port from. It holds no game data: the installer reads the player's own Wii disc, translates its code and compiles it on their computer, with a compiler, Python and disc reader it carries.

```
python release/make_release.py <output folder> --dolphin <DolphinTool.exe> --title-data <title-data/00010000-52535645>
```

It runs on Windows with MSYS2's CLANG64 packages (`docs/windows.md`). The console is built from the last commit, never from the working copy.

- `launcher/` is the installer and launcher, in C# for the .NET Framework that comes with Windows. It opens as a wizard, and once installed it starts the game. `--page <n> <picture.png> [language]` draws one page to a file, and `--silent <disc> <folder> [language]` installs without a window.
- `make_kit.py` gathers what an install uses: the console, the translator, the compiler's own files that a title needs, and licences.
- `title_build.py` is what the installer runs to turn a disc into `title.dll`.
- `make_art.c` draws the pictures beside the video options, ten icons for saved games and the modern boost's sound. A player can put their own in their place: `recomp/tools/save_icons.py`, `option_samples.py`, `x360_boost_sound.py`, `x360_kick.py`.
- `hints/` in the download lists, by address, which of the game's functions run in play, and the graphics settings it draws with, so the first run doesn't stutter.
