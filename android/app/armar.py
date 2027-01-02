# Escribe build.ninja para Android (arm64): el juego (libtitle.so) y la consola (libmain.so).
import re,sys
from pathlib import Path
A=Path('D:/ul-android'); R=A/'src/recomp'; B=R/'build'; N=A/'ndk/android-ndk-r28c/toolchains/llvm/prebuilt/windows-x86_64'
sys.path.insert(0,str(R/'translate')); import build_file as f
API=30; CC=f"{(N/'bin/clang.exe').as_posix()} --target=aarch64-linux-android{API}"
base="-w -fno-strict-aliasing -fwrapv -fsigned-char -ffp-contract=off -fPIC -march=armv8-a"
inter=f.interface_check(R/'runtime')
omit={'gx_gl.c','audio_output_mac.c','audio_output_linux.c','remote_link_mac.c','remote_link_linux.c','remote_link_hidraw.c','net_win.c','win_compat.c'}
omit|=set((A/'port/omitir.txt').read_text().split()) if (A/'port/omitir.txt').exists() else set()
L=["rule cc",f"  command = {CC} $cflags -MMD -MF $out.d -c $in -o $out","  description = $in","  depfile = $out.d","  deps = gcc",
"rule embed",f"  command = {Path(sys.executable).as_posix()} {(R/'translate/embed.py').as_posix()} $in $out $symbol",
"rule cxx",f"  command = {CC.replace('clang.exe','clang++.exe')} $cflags -c $in -o $out","  description = $in",
"rule link",f"  command = {CC} @$out.rsp -shared -o $out $l","  rspfile = $out.rsp","  rspfile_content = $in"]
t=[]
for s in sorted((B/'generated').glob('*.c')):
    o=f'obj/{s.stem}.o'; t.append(o); L+=[f'build {o}: cc generated/{s.name}',f'  cflags = -O2 {base} -fvisibility=hidden {inter}']
o=[]
inc=f"-I{(A/'port').as_posix()} -I../runtime -I{(A/'sdl/include').as_posix()} -I{(A/'ndk/android-ndk-r28c/sources/third_party/shaderc/libshaderc/include').as_posix()}"
for s in sorted((R/'runtime').glob('*.c'))+sorted((A/'port').glob('*.c')):
    if s.name in omit: continue
    x=f'obj/rt_{s.stem}.o'; o.append(x); m=' -Dmain=console_main' if s.name=='main.c' else ''
    L+=[f'build {x}: cc {s.as_posix().replace(":","$:")}',f'  cflags = -O3 -fno-math-errno {base} {inc} -DGLFW_INCLUDE_NONE -DGX_WITH_VULKAN -DGX_FIRST_VULKAN -include {(A/"port/android_compat.h").as_posix()} {inter}{m}']
for d in sorted((R/'runtime/data').glob('*.bin')):
    y=f'data_{d.stem}'; L+=[f'build obj/{y}.c: embed ../runtime/data/{d.name}',f'  symbol = {y}',f'build obj/{y}.o: cc obj/{y}.c',f'  cflags = {base}']; o.append(f'obj/{y}.o')
ord_=[A/'shaderc/obj/local/arm64-v8a'/f'lib{n}.a' for n in 'shaderc shaderc_util glslang HLSL OGLCompiler OSDependent SPIRV SPIRV-Tools-opt SPIRV-Tools'.split()]
L+=['build libmain.so: link '+' '.join(o),f"  l = -L{(A/'sdl/lib').as_posix()} -lSDL3 {' '.join(x.as_posix() for x in ord_)} -lvulkan -landroid -llog -lz -lm -ldl -Wl,-soname,libmain.so -Wl,--no-undefined -Wl,--start-group -lc++_static -lc++abi -Wl,--end-group"]
L+=['build libtitle.so: link '+' '.join(t),'  l = ../consola/libmain.so -Wl,-soname,libtitle.so -lm']
L+=['build consola: phony libmain.so','build juego: phony libtitle.so']
(B/'build.ninja').write_text('\n'.join(L)+'\n'); print(len(o),'consola',len(t),'juego')
