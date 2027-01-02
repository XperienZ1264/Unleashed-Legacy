UNLEASHED LEGACY 1.6.1
Unofficial PC port of the Wii version of Sonic Unleashed

INSTALL
1. Extract the whole ZIP to a folder.
2. Open UnleashedLegacy.exe.
3. Pick a language, add your Wii disc image and choose where to install.

To keep using the computer meanwhile, turn on "Light mode" on the page of the folder: it uses about
half of the processor, and the installation may take longer.

You need a disc image dumped from your own copy of Sonic Unleashed for Wii, USA version (RSVE8P,
revision 0), as ISO, RVZ, WBFS, WIA, GCZ or CISO. Nothing else: the installer carries everything
it uses and downloads nothing.

This package doesn't include the game or any part of it. The installer reads your disc, translates
its code and compiles it on your computer. The result (the installed folder) does contain the game:
it is for your own use and can't be shared.

REQUIREMENTS
64-bit Windows 10 or 11. A processor with SSE4.2 (from about 2009 on); one with AVX2
(Intel from 2013, AMD from 2017) gets its own build. A graphics card with Vulkan and a
current driver. 8 GB of memory. 6.3 GB free while installing, about 4 GB after.
A current Microsoft Visual C++ (x64). If it is missing, the installer gets it from Microsoft:
https://aka.ms/vc14/vc_redist.x64.exe
If the installer can't read the disc, it says why and notes it in disc-error.txt, beside it.

PLAY
Opening UnleashedLegacy.exe in the installed folder starts the game straight away. The options are
in the game. It works with Xbox, PlayStation and Nintendo controllers, and with keyboard and mouse.
To use texture packs, put them in "Textures" (.zip, .rar or a folder) and turn them on in Options >
Video > Texture Pack. A guide to make them is in that folder.
Your saves are in "saves". To open the installer again:
UnleashedLegacy.exe --install

LICENCE
Free software, GNU GPL version 3 or later (LICENSE.txt). Its source code is published with this
download. It is based on Wii Recomp, by Zontex, and uses code from Dolphin: see CREDITS.md. The
licences of the programs included are in the "licenses" folder.

This project isn't affiliated with or endorsed by SEGA or Nintendo. Sonic and Sonic Unleashed are
trademarks of SEGA; Wii is a trademark of Nintendo.
