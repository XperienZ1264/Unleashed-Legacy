# Arma y firma la APK de la beta. bash arma.sh [identificador]
set -e; cd /d/ul-apk/app; ID=${1:-org.unleashed.legacy.beta}; U=D:/ul-android; BT=$U/sdk/android-16; [ -f $BT/aapt2.exe ] || BT=$(dirname $(find $U/sdk -name aapt2.exe | head -1)); J=$U/sdk/android-36/android.jar; S=$U/ndk/android-ndk-r28c/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-strip.exe
P=/d/ul-apk/bajadas/python/x/prefix/lib; rm -rf salida; mkdir -p salida/clases salida/lib
$S -o salida/lib/libmain.so $U/src/recomp/beta/libmain.so; $S -o salida/lib/libllvm.so /d/ul-apk/llvm-android/bin/llvm; cp $U/sdl/lib/libSDL3.so ../disco/libdisco.so $P/libpython3.14.so salida/lib/; $S -o salida/lib/libpython_exe.so ../kit/python_exe
javac --release 17 -nowarn -encoding UTF-8 -cp "$J;$U/sdl/aar/classes.jar" -d salida/clases $(find $U/java java -name '*.java') > salida/javac.txt 2>&1 || { cat salida/javac.txt | head -30; exit 1; }
java -cp $BT/lib/d8.jar com.android.tools.r8.D8 --release --min-api 31 --lib $J --output salida $(find salida/clases -name '*.class') $U/sdl/aar/classes.jar > salida/d8.txt 2>&1 || { cat salida/d8.txt | head -30; exit 1; }
$BT/aapt2.exe compile --dir res -o salida/res.zip
$BT/aapt2.exe link -o salida/base.apk --manifest AndroidManifest.xml -I $J --min-sdk-version 31 --target-sdk-version 34 --rename-manifest-package $ID salida/res.zip
python - <<'P'
import zipfile,hashlib
from pathlib import Path
z=zipfile.ZipFile('salida/base.apk','a',zipfile.ZIP_DEFLATED,compresslevel=6)
z.write('salida/classes.dex','classes.dex')
h=hashlib.sha256()
for p in sorted(Path('salida/lib').glob('*.so')): z.write(p,'lib/arm64-v8a/'+p.name)
for p in (Path('kit.zip'),): h.update(p.read_bytes()); z.write(p,'assets/kit.zip',zipfile.ZIP_STORED)
z.writestr('assets/version.txt','1.5.0-beta5.1 '+h.hexdigest()[:16])
for p in sorted(Path('licencias').iterdir()): z.write(p,'assets/licencias/'+p.name)
z.close()
P
$BT/zipalign.exe -f 4 salida/base.apk salida/alineado.apk
C=D:/ul-apk/app/clave; [ -f $C/beta.jks ] || { python -c "import secrets;print(secrets.token_urlsafe(24),end='')" > $C/clave.txt; keytool -genkeypair -keystore $C/beta.jks -storepass:file $C/clave.txt -keypass:file $C/clave.txt -alias beta -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=Unleashed Legacy"; }
java -jar $BT/lib/apksigner.jar sign --ks $C/beta.jks --ks-pass file:$C/clave.txt --out UnleashedLegacy-1.5.0-android-beta5.1.apk salida/alineado.apk
java -jar $BT/lib/apksigner.jar verify UnleashedLegacy-1.5.0-android-beta5.1.apk && ls -la *.apk salida/lib
