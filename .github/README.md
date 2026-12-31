<p align="center"><img src="logo.png" alt="Unleashed Legacy" width="700"></p>

# Unleashed Legacy

An unofficial, native PC port of the Wii version of *Sonic Unleashed*, for Windows 10 and 11.

> **Made with AI.** This port was made with artificial intelligence: the code, the documentation and this page were written by AI (Claude, by Anthropic). [XperienZ1264](https://github.com/XperienZ1264) had the idea, directs the port, decides what goes in it and tests it.

> **The game is not included.** You need an image of your own Wii disc (USA, `RSVE8P`, revision 0). The installer translates and compiles the game on your computer. No game files are in this repository or in its downloads.

## What it does

- 30 to 60 fps, with the game's speeds corrected at 60, and a choice of internal resolution, antialiasing and shadows.
- Ready-made graphics: *Wii*, as close to the console as the port gets; *Ultra*, everything at its best; or your own choices.
- Two ways to play, chosen for each save: *Original*, as on the Wii, and *Modern*, with a ring-powered boost, a new control layout, new moves, a redrawn interface and Super Sonic.
- Xbox, PlayStation 4 and 5, Switch Pro and Wii Classic controllers, or keyboard and mouse, each with its own button pictures.
- Headphone surround, improved cutscenes, and the choice of keeping the stage's music during the modern Werehog's fights.

## Install

1. Download `UnleashedLegacy-1.4.0-windows.zip` from the [releases](https://github.com/XperienZ1264/Unleashed-Legacy/releases) and extract all of it.
2. Open `UnleashedLegacy.exe` and choose your disc image.

It needs Windows 10 or 11 (64 bits), a Vulkan graphics card and 6.3 GB free while installing. Windows may warn that the program is not signed. If Microsoft Visual C++ is missing, the installer downloads it from Microsoft.

## Found a bug?

You may run into errors. If you do, documenting them would be greatly appreciated, so they can be fixed later: [open an issue](https://github.com/XperienZ1264/Unleashed-Legacy/issues/new) with a photo, a video or a description of what went wrong.

It helps to say:

- Where it happened: the stage, boss or menu.
- What you were doing, and whether it happens every time.
- Whether the save is *Original* or *Modern*, and at how many fps you play.
- Your graphics card, and the newest file in the `logs` folder of the installed game.

Please do not attach files from the game or its disc.

## Known limits

- Only the USA disc, revision 0.
- Version 1.4.0 has been tried on one computer, with an NVIDIA card. AMD cards are meant to work and have not been tried yet. Processors without AVX2 have their own build, which has had little testing.

## Source code

The port is built on [Wii Recomp](https://github.com/Zontex/wii-recomp) by Zontex, whose own guide is in [README.md](../README.md). `recomp/` holds the translator and the console, and `release/` the installer and what builds a release.

## Licence

GNU GPL 3 or later (see [LICENSE](../LICENSE)). It has code from Wii Recomp, Dolphin and others: see [CREDITS.md](../CREDITS.md).

*Sonic Unleashed* and its characters belong to SEGA. This project is not related to or endorsed by SEGA or Nintendo.
