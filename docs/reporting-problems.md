# How to report a problem

[Español](reportar-problemas.md)

If something fails, your report is what lets us fix it. You need a free GitHub account, and you can write in English or Spanish.

1. Get the logs: see [Android](#android) or [Windows](#windows).
2. Open a [new issue](https://github.com/XperienZ1264/Unleashed-Legacy/issues/new/choose). Use one issue for each problem.
3. Choose the form in your language, fill it in and drag the files onto it. If you prefer a blank issue, copy [this text](#what-to-write).

Check the [requirements](../.github/README.md#requirements) too: below the minimum, the game may not open or may run slowly. Reports from those devices still help.

**Issues are public.** Nothing is sent by itself: you choose what to attach. Look at the files first, and do not attach the game, its disc image, your installed game or your saves.

## Android

Beta 3 or later makes the report for you. If you have an older one, install the [newest](https://github.com/XperienZ1264/Unleashed-Legacy/releases) over it, **without uninstalling it**, because uninstalling deletes your saves.

**If the game opens:**

1. After the problem happens, go to *Options → System → Error Report*.
2. The report is saved as a `.zip` in **Download/Unleashed Legacy** on your phone.
3. Tap *Open the issues page (GitHub)* and attach that `.zip`. You can also send it to your computer with *Share the report*.

**If the game closes by itself:** open the app again. The report appears before the game starts.

**If the game doesn't open:** press and hold the app's icon and choose *Error report*.

**If building the game fails:** tap *Error report* on that same screen.

Make the report soon: it only has your last five sessions. It holds the logs of the game and of the install, your options, the phone's model, its Android version, its memory and free space, and the latest times the app closed. It has no saves or game files.

## Windows

The logs are in the `logs` folder, inside the folder where you installed the game. If you did not change it, that is `Games\Unleashed Legacy` in your user folder. You can also right-click the desktop shortcut and choose *Open file location*.

| What failed | What to attach |
|---|---|
| The game closes, looks wrong or runs slowly | The newest `partida-….log`, from the session where it happened |
| The install does not finish | The newest `instalacion-….log`. The *OPEN LOG* button on that screen opens it |
| The installer does not accept your disc image | `disc-error.txt`, beside the installer you opened |

- Close the game before copying the log. The last ten sessions are kept.
- **The install log and `disc-error.txt` show folder names, which often include your Windows user name.** You can open them with Notepad and replace it before sending them.
- If the game closes or looks wrong, add your graphics card and the version of its driver. Both are in Task Manager (Ctrl + Shift + Esc), *Performance*, *GPU*.

## What to write

```text
Version: (for example, 1.6.1 for Windows, or Android beta 5.1)
Device: (phone model, or processor, memory, graphics card and driver version)
Where it happens: (stage, boss, town or menu)
What I was doing:
What happened:
Does it happen every time?
Save: (Original or Modern)
FPS and graphics preset:
Controller: (touch, keyboard, or which controller)
```

Something else that helps:

- **It looks wrong:** a screenshot or a short video.
- **It runs slowly:** the stage, the FPS you chose, and a report made right after playing there.
- **It closes:** what you pressed just before, and whether it also happens with another graphics preset.

If a file is too big for GitHub, put it in a `.zip`.
