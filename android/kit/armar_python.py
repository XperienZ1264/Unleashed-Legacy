# Arma la biblioteca de Python que necesita el traductor: un zip y las piezas compiladas.
import modulefinder,sys,zipfile,shutil
from pathlib import Path
P=Path('D:/ul-apk/bajadas/python/x/prefix/lib/python3.14'); T=Path('D:/ul-android/src/recomp/translate'); K=Path('D:/ul-apk/kit/py')
shutil.rmtree(K,ignore_errors=True); K.mkdir()
sin={'test','idlelib','tkinter','turtledemo','lib2to3','ensurepip','venv','pydoc_data','unittest','asyncio','sqlite3','email','http','xmlrpc','wsgiref','dbm','curses','_pyrepl','lib-dynload','site-packages','__pycache__','config-3.14-aarch64-linux-android'}
z=zipfile.ZipFile(K/'python314.zip','w',zipfile.ZIP_DEFLATED); n=0
for p in sorted(P.rglob('*.py')):
    r=p.relative_to(P)
    if r.parts[0] in sin or '__pycache__' in r.parts: continue
    z.write(p,r.as_posix()); n+=1
z.close(); print(n,'modulos',(K/'python314.zip').stat().st_size)
for m in '_struct math _json _blake2 _sha1 _sha2 _sha3 _md5 _hashlib _random _bisect _heapq select _posixsubprocess binascii _pickle array zlib fcntl _socket unicodedata _opcode _queue'.split():
    for p in (P/'lib-dynload').glob(m+'.cpython*.so'): shutil.copy(p,K)
