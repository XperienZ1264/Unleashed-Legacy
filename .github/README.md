<p align="center"><img src="logo.png" alt="Unleashed Legacy" width="700"></p>

# Unleashed Legacy

An unofficial, native PC port of the Wii version of *Sonic Unleashed*, for Windows 10 and 11. There is also an [Android beta](#install-on-android-beta).

> **Made with AI.** This port was made with artificial intelligence: the code, the documentation and this page were written by AI (Claude, by Anthropic). [XperienZ1264](https://github.com/XperienZ1264) had the idea, directs the port, decides what goes in it and tests it.

> **The game is not included.** You need an image of your own Wii disc (USA, `RSVE8P`, revision 0). The installer translates and compiles the game on your computer. No game files are in this repository or in its downloads.

## What it does

- 30 to 60 fps, with the game's speeds corrected at 60, and a choice of internal resolution, antialiasing and shadows.
- Ready-made graphics: *Wii*, as close to the console as the port gets; *Ultra*, everything at its best; or your own choices.
- Two ways to play, chosen for each save: *Original*, as on the Wii, and *Modern*, with a ring-powered boost, a new control layout, new moves, a redrawn interface and Super Sonic.
- Xbox, PlayStation 4 and 5, Switch Pro and Wii Classic controllers, or keyboard and mouse, each with its own button pictures.
- Headphone surround, improved cutscenes, and the choice of keeping the stage's music during the modern Werehog's fights.

## Download

Windows and Android are on the same page: **[Unleashed Legacy 1.6.1](https://github.com/XperienZ1264/Unleashed-Legacy/releases/tag/v1.6.1)**.

## Requirements

### Windows

| | Minimum to run | Recommended for 60 fps at 1440p with high graphics |
|---|---|---|
| **System** | Windows 10 or 11 (64 bits) | The same |
| **Processor** | With SSE4.2 (from about 2009 on) | Ryzen 5 3600, Core i5-10400 or better |
| **Memory** | 8 GB | 16 GB |
| **Graphics card** | With Vulkan 1.1 and a current driver | RTX 2060, RTX 3060 or similar |
| **Video memory** | 1 GB, at the Wii's resolution | 4 GB or more |
| **Disk** | 6.3 GB free while installing, about 4 GB after | The same, on an SSD |

The recommended column and the video memory are **estimates** from measurements on one computer (Core i9-14900K, RTX 5080), not tests on those parts. The minimum is what the port needs to open: it doesn't promise full speed.

**AMD and Intel graphics are not confirmed.** One laptop with Intel UHD graphics crashed, and the cause is not known yet. If you try one, [please say how it went](https://github.com/XperienZ1264/Unleashed-Legacy/issues/new/choose).

### Android (beta)

| | Minimum | Recommended for 30 fps | For 60 fps |
|---|---|---|---|
| **System** | Android 12, 64-bit ARM | The same | The same |
| **Processor** | Helio G200 or similar | Snapdragon 695 or better* | A recent high-end one |
| **Graphics** | Vulkan 1.1 | Vulkan 1.1, Adreno 619 or better* | A recent high-end one |
| **Memory** | 6 GB* | 8 GB* | 8 GB or more* |
| **Storage** | 4.4 GB free, besides the disc image | The same | The same |
| **Graphics preset** | *Lowest* | *Wii* | *Balanced*, with original shadows |
| **What to expect** | Playable, with drops below 30 fps | 30 fps* | 60 fps, and some places may not hold it |

\* **Estimates**, not measurements. The system, Vulkan 1.1 and the storage are what the app needs to install.

Where this comes from: we only have a Galaxy S26 Ultra to measure with. The rest is what players told us. A Helio G200 phone with 8 GB is playable but doesn't hold 30 fps, and two phones with an Adreno 619 run the game, with no speed figures yet. A phone with a Snapdragon 680 and 4 GB installed the game, but it closed when loading the first stage, and we don't know yet whether that is fixed.

**En español: [Requisitos](../docs/requisitos.md)**, de Windows y Android.

## Install on Windows

1. Download `UnleashedLegacy-1.6.1-windows.zip` from the [releases](https://github.com/XperienZ1264/Unleashed-Legacy/releases) and extract all of it.
2. Open `UnleashedLegacy.exe` and choose your disc image.

To keep using the computer meanwhile, turn on **Light mode** on the page of the folder: it uses about half of the processor, and the installation may take longer.

It needs Windows 10 or 11 (64 bits), a Vulkan graphics card and 6.3 GB free while installing. Windows may warn that the program is not signed. If Microsoft Visual C++ is missing, the installer downloads it from Microsoft.

## Install on Android (beta)

One APK that asks for your disc image and builds the game on the phone. No computer is needed.

1. Download `UnleashedLegacy-1.6.0-android-beta5.1.apk` from the [same page](https://github.com/XperienZ1264/Unleashed-Legacy/releases/tag/v1.6.1) and install it. Android warns that it doesn't come from a store.
2. Open it and choose your disc image. Building the game took about 3 minutes on a Galaxy S26 Ultra; other phones will take longer.

It needs Android 12 or later, a 64-bit ARM phone with Vulkan 1.1 and about 4.4 GB free, besides the image. It has on-screen buttons, which you can move wherever you like (Options, Controls, *Move Buttons*), and takes Bluetooth controllers. It starts at 30 fps; 60 is an option, and some stages may not hold it.

**We have only tried it on a Galaxy S26 Ultra and a Galaxy S21 Ultra.** Reports from other phones are very welcome.

## Texture packs (Windows)

The Windows version can replace the game's textures with packs: put a `.zip`, a `.rar` or a folder in **Textures** and choose it in *Options, Video, Texture Pack*. Several can be used at once, in order of priority, and F9 turns them on and off as you play. It comes with a guide for modders and a tool that takes the original textures out of your own game. No packs are included.

**[How to use and make them](../docs/texture-packs.md)** · **En español: [Packs de texturas](../docs/packs-de-texturas.md)**

## Found a bug?

You may run into errors. If you do, documenting them would be greatly appreciated, so they can be fixed later: [open an issue](https://github.com/XperienZ1264/Unleashed-Legacy/issues/new/choose) with a photo, a video or a description of what went wrong.

It helps to say:

- Where it happened: the stage, boss or menu.
- What you were doing, and whether it happens every time.
- Whether the save is *Original* or *Modern*, and at how many fps you play.
- Your graphics card, and the newest file in the `logs` folder of the installed game.
- On Android: the error report the app makes (Options, System, *Error Report*), or your phone's model and its Android version.

**Step by step, for Android and Windows: [How to report a problem](../docs/reporting-problems.md).**

**En español: [Cómo reportar un problema](../docs/reportar-problemas.md)**, con los pasos para Android y Windows.

Please do not attach files from the game or its disc.

## Known limits

- Only the USA disc, revision 0.
- Version 1.6.1 has been tried on one computer, with an NVIDIA card. AMD cards are meant to work and have not been tried yet. Processors without AVX2 have their own build, which has had little testing.

## Source code

The port is built on [Wii Recomp](https://github.com/Zontex/wii-recomp) by Zontex, whose own guide is in [README.md](../README.md). `recomp/` holds the translator and the console, `release/` the installer and what builds a release, and [`android/`](../android/README.md) the Android version.

## Licence

GNU GPL 3 or later (see [LICENSE](../LICENSE)). It has code from Wii Recomp, Dolphin and others: see [CREDITS.md](../CREDITS.md).

*Sonic Unleashed* and its characters belong to SEGA. This project is not related to or endorsed by SEGA or Nintendo.
