# Unleashed Legacy for Android

One APK with no game in it. It asks for the player's own Wii disc image, and the phone itself reads the disc, translates the game to C and compiles it. The comments and names here are in Spanish.

## What is here

| Folder | What it is |
|---|---|
| `console.patch` | What changes in `recomp/` for Android, and the count of sets of changes in `release/title_build.py`. It applies to this same commit's `recomp/`. |
| `port/` | The console's Android side: start-up, window, touch buttons, letters, asking Android for speed |
| `java/` | The app: the screen that asks for the image (`Inicio`), the install (`Armado`), the game (`Juego`), the error report (`Informe`) |
| `disc/` | The disc reader: Dolphin's, without the emulator. `dolphin.patch` is what changes in Dolphin. |
| `kit/` | Running the translator with Android's Python, and the list of system headers the game's C needs |
| `app/` | The manifest, the icon, and the scripts that put the APK together |

## What it is built from

- [Dolphin](https://github.com/dolphin-emu/dolphin) tag `2612` (commit `66e461847b41a53e2d8804d6672d61c356ea96af`) with its submodules fmt, zstd, bzip2, pugixml and xxHash, and `dolphin.patch`.
- [LLVM 19.1.7](https://github.com/llvm/llvm-project/releases/tag/llvmorg-19.1.7), unchanged. SHA-256 of the source: `82401fea7b79d0078043f7598b835284d6650a75b93e64b6f761ea7b63097501`.
- [Python 3.14.2 for Android](https://www.python.org/ftp/python/3.14.2/), unchanged. SHA-256: `d842ed92a662e41f8008ad2ec6b0cb36e5872c64f073f5abfce7f8279a1c761c`.
- [SDL 3.4.16](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.16), its Android package, unchanged.
- Android NDK r28c, with its shaderc built by `ndk-build`, and the Android SDK's build tools 36.
- From this port's own Windows release 1.5.0: `kit/hints` (which functions run in play, by address) and `kit/defaults` (the port's own pictures and sound).

## Building it

The scripts were written for one Windows computer and name its folders. `D:/ul-android` holds the NDK (`ndk`), the SDK (`sdk`), SDL (`sdl`), shaderc (`shaderc`), `port`, `java` and, in `src`, this repository's `recomp` with `console.patch` applied. `D:/ul-apk` holds `app`, `kit`, `disco` (here `disc`), the downloads in `bajadas`, and LLVM's two builds.

1. Apply `console.patch` from the repository's root (`patch -p1`) and `dolphin.patch` from Dolphin's.
2. **Disc reader:** `python arma.py`, then `ninja libdisco.so`, in `disco`.
3. **Compiler:** build LLVM's `llvm-tblgen`, `clang-tblgen` and `llvm-min-tblgen` for the computer. Then build the target `llvm-driver` with the NDK's CMake toolchain for `arm64-v8a`, `android-30` and `c++_static`, with `LLVM_ENABLE_PROJECTS=clang;lld`, `LLVM_TARGETS_TO_BUILD=AArch64`, `LLVM_TOOL_LLVM_DRIVER_BUILD=ON`, and the three programs given in `LLVM_TABLEGEN`, `CLANG_TABLEGEN` and `LLVM_HEADERS_TABLEGEN`.
4. **Console:** `python armar.py`, `python consola.py`, then `ninja libmain.so` in `src/recomp/beta`.
5. **Kit:** compile `python.c` against Python's `libpython3.14.so` as `python_exe`, then run `armar_python.py` and `kit.py`.
6. **APK:** `bash arma.sh`. It makes a signing key of your own the first time. An APK signed with another key can't update one that is installed.
