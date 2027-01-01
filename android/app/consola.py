# build.ninja de la consola de la beta: sin herramientas de desarrollo ni savestates.
import re
B='D:/ul-android/src/recomp/'
out=[]
blocks=re.split(r'\n(?=build |rule )',open(B+'build/build.ninja').read())
for b in blocks:
    if b.startswith('build obj/') and ' cc generated/' in b or b.startswith('build libtitle') or b.startswith('build juego'): continue
    if 'runtime/control_pipe.c' in b: continue
    if b.startswith('build obj/rt_'): b=b.replace('  cflags = ','  cflags = -DNO_SAVESTATES -DNO_DEVELOPER_TOOLS -Dgetenv=player_getenv -ffile-prefix-map=D:/ul-android=. ',1)
    if b.startswith('build libmain.so'): b=b.replace(' obj/rt_control_pipe.o','')
    out.append(b)
open(B+'beta/build.ninja','w').write('\n'.join(out)+'\n')
