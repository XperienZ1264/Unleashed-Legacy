# Junta lo que la app necesita para armar el juego (kit.zip). Nada del juego va adentro.
import shutil,sys,zipfile,re
from pathlib import Path
K=Path('D:/ul-apk/kit'); Z=Path('D:/ul-apk/app/kit'); A=Path('D:/ul-android'); N=A/'ndk/android-ndk-r28c/toolchains/llvm/prebuilt/windows-x86_64'
shutil.rmtree(Z,ignore_errors=True); Z.mkdir()
def put(a,b): b.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(a,b)
for p in (A/'src/recomp/translate').iterdir():
    if p.is_file(): put(p,Z/'engine/recomp/translate'/p.name)
for p in (A/'src/recomp/runtime').glob('*.h'): put(p,Z/'engine/recomp/runtime'/p.name)
H=Path('D:/ul-release-130/hints')
for n in ('profile.txt','discovered.txt'): put(H/n,Z/'hints'/n)
for p in (K/'py').iterdir(): put(p,Z/'py'/p.name)
put(K/'traduce.py',Z/'traduce.py'); put(K/'arma.py',Z/'arma.py')
for l in (K/'cab.txt').read_text().split():
    if 'sysroot/usr/include/' in l: put(N/'sysroot/usr/include'/l.split('usr/include/')[1],Z/'include'/l.split('usr/include/')[1])
R=Path('D:/ul-apk/bajadas/llvm/x/llvm-project-19.1.7.src/clang/lib/Headers')
for p in R.glob('__std*.h'): put(p,Z/'clang/include'/p.name)
for n in 'float.h limits.h stdarg.h stddef.h stdint.h stdbool.h'.split(): put(R/n,Z/'clang/include'/n)
L=N/'sysroot/usr/lib/aarch64-linux-android/30'
for n in 'crtbegin_so.o crtend_so.o libc.so libm.so libdl.so'.split(): put(L/n,Z/'lib'/n)
put(N/'lib/clang/19/lib/linux/libclang_rt.builtins-aarch64-android.a',Z/'lib/libbuiltins.a')
sys.path.insert(0,str(A/'src/recomp/translate')); import build_file
(Z/'banderas.txt').write_text('--target=aarch64-linux-android30 -w -fno-crash-diagnostics -fno-strict-aliasing -fwrapv -fsigned-char -ffp-contract=off -fPIC -march=armv8-a -fvisibility=hidden '+build_file.interface_check(A/'src/recomp/runtime'))
D=Path('D:/ul-release-150/salida/kit/defaults')
for n in 'boost-moderno-sonido.wav boost-moderno.ini controllers.ini iconos-partidas.bin muestras-opciones.bin'.split(): put(D/n,Z/'ajustes'/n)
(Z/'ajustes/opciones-video.ini').write_text((A/'opciones-video.ini').read_text().replace('contador_de_fps = 1','contador_de_fps = 0').rstrip()+'\nalto_rendimiento = 0\n')
put(H/'shaders.bin',Z/'ajustes/title-data/00010000-52535645/shaders.bin')
with zipfile.ZipFile('D:/ul-apk/app/kit.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for p in sorted(Z.rglob('*')):
        if p.is_file(): z.write(p,p.relative_to(Z).as_posix())
print(sum(p.stat().st_size for p in Z.rglob('*') if p.is_file())//1000,'kB,',Path('D:/ul-apk/app/kit.zip').stat().st_size//1000,'kB en zip')
