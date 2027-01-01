import subprocess,sys
from pathlib import Path
A=Path('D:/ul-apk/disco'); X=Path('D:/ul-apk/bajadas/dolphin/x'); C=X/'Source/Core'; E=X/'Externals'
N='D:/ul-android/ndk/android-ndk-r28c/toolchains/llvm/prebuilt/windows-x86_64/bin/'
T='--target=aarch64-linux-android30'
inc=[C,E/'fmt/fmt/include',E/'zstd/zstd/lib',E/'bzip2/bzip2',E/'xxhash/xxHash',E/'pugixml/pugixml/src',E/'mbedtls/include',E/'mbedtls/library',E/'liblzma/api',E/'LZO',A/'aparte',E/'picojson',E/'FatFs']
I=' '.join(f'-I{p.as_posix()}' for p in inc)
F='-O2 -fPIC -w -ffunction-sections -fdata-sections -fvisibility=hidden -DZSTD_DISABLE_ASM -DDATA_DIR=\\"/\\" -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_'
dis='Blob CISOBlob CompressedBlob DirectoryBlob DiscExtractor DiscUtils Enums FileBlob FileSystemGCWii Filesystem LaggedFibonacciGenerator NFSBlob ScrubbedBlob DiscScrubber SplitFileBlob TGCBlob Volume VolumeDisc VolumeFileBlobReader VolumeGC VolumeWad VolumeWii WbfsBlob WIABlob WIACompression WiiEncryptionCache WiiSaveBanner'.split()
com='DirectIOFile IOFile FileUtil FileSearch StringUtil NandPaths MsgHandler ColorUtil Hash CommonFuncs Crypto/AES Crypto/SHA1 DynamicLibrary'.split()
src=[C/f'DiscIO/{n}.cpp' for n in dis]+[C/f'Common/{n}.cpp' for n in com]+[C/'Core/IOS/ES/Formats.cpp',C/'Core/IOS/IOSC.cpp',C/'Common/Crypto/ec.cpp',C/'Common/Crypto/bn.cpp',C/'Common/ArmCPUDetect.cpp',E/'fmt/fmt/src/format.cc',A/'disco.cpp',A/'falta.cpp']
src+=sorted((E/'zstd/zstd/lib/common').glob('*.c'))+sorted((E/'zstd/zstd/lib/decompress').glob('*.c'))+sorted((E/'zstd/zstd/lib/compress').glob('*.c'))
src+=[E/f'bzip2/bzip2/{n}.c' for n in 'blocksort huffman crctable randtable compress decompress bzlib'.split()]
src+=sorted((E/'mbedtls/library').glob('*.c'))+sorted(E.glob('liblzma/**/*.c'))+[x for x in E.glob('LZO/*.c')]
L=['rule cc',f'  command = {N}clang.exe {T} {F} $x {I} -MMD -MF $out.d -c $in -o $out','  depfile = $out.d','  deps = gcc','rule cxx',f'  command = {N}clang++.exe {T} -std=c++23 {F} {I} $x -MMD -MF $out.d -c $in -o $out','  depfile = $out.d','  deps = gcc',
'rule link',f'  command = {N}clang++.exe {T} -shared -static-libstdc++ -Wl,--gc-sections -Wl,--no-undefined -Wl,-s -o $out @$out.rsp -lz -llog','  rspfile = $out.rsp','  rspfile_content = $in']
o=[]
lz=f'-I{(E/"liblzma").as_posix()} '+' '.join(f'-I{p.as_posix()}' for p in sorted((E/'liblzma').rglob('*')) if p.is_dir() and 'api/lzma' not in p.as_posix())
src=[s for s in src if 'tablegen' not in s.name and s.name!='testmini.c']
for s in src:
    if not s.exists(): print('no esta',s); continue
    b='obj/'+'_'.join(s.parts[-2:]).rsplit('.',1)[0]+'.o'
    if b in o: b=b[:-2]+f'{len(o)}.o'
    o.append(b); L.append(f"build {b}: {'cc' if s.suffix=='.c' else 'cxx'} {s.as_posix().replace(':','$:')}")
    if s.name=="VolumeWad.cpp": L.append("  x = -include DiscIO/Blob.h")
    if 'liblzma' in s.parts: L.append(f'  x = {lz}')
L.append('build libdisco.so: link '+' '.join(o))
(A/'build.ninja').write_text('\n'.join(L)+'\n')
