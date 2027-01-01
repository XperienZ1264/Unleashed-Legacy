// Saca de la imagen del disco que eligio el jugador los archivos del juego, con el lector de discos de Dolphin.
// Codigos: 0 bien, 1 no es un disco, 2 otro juego, 3 otra region, 4 otra revision, 5 no se pudo escribir o leer entero, 6 cancelado.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#ifdef __ANDROID__
#include <jni.h>
#endif
#include "DiscIO/Blob.h"
#include "DiscIO/DiscExtractor.h"
#include "DiscIO/DiscUtils.h"
#include "DiscIO/Filesystem.h"
#include "DiscIO/Volume.h"

static std::atomic<int> listos, total, cancela;

static int abre(const std::string &imagen, std::unique_ptr<DiscIO::Volume> *volumen, DiscIO::Partition *datos) {
  *volumen = DiscIO::CreateVolume(imagen);
  if (!*volumen || (*volumen)->GetVolumeType() != DiscIO::Platform::WiiDisc) return 1;
  const std::string id = (*volumen)->GetGameID();
  if (id != "RSVE8P") return id.starts_with("RSV") ? 3 : 2;
  if ((*volumen)->GetRevision().value_or(1) != 0) return 4;
  *datos = (*volumen)->GetGamePartition();
  return (*volumen)->GetFileSystem(*datos) ? 0 : 1;
}

static int extrae(const std::string &imagen, const std::string &destino) {
  std::unique_ptr<DiscIO::Volume> volumen;
  DiscIO::Partition datos;
  listos = total = cancela = 0;
  if (const int mal = abre(imagen, &volumen, &datos)) return mal;
  const DiscIO::FileSystem *archivos = volumen->GetFileSystem(datos);
  const auto raiz = archivos->FindFileInfo("");
  if (!raiz) return 1;
  total = int(raiz->GetTotalChildren());
  // Las mismas piezas que saca DolphinTool: sys, el ticket y los certificados, y despues los archivos.
  if (!DiscIO::ExportSystemData(*volumen, datos, destino)) return 5;
  DiscIO::ExportDirectory(*volumen, datos, *raiz, true, "", destino + "/files", [](const std::string &) { listos++; return cancela != 0; });
  return cancela ? 6 : 0;
}

#ifdef __ANDROID__
extern "C" JNIEXPORT jint JNICALL Java_org_unleashed_legacy_Disco_mira(JNIEnv *, jclass, jint fd) {
  std::unique_ptr<DiscIO::Volume> volumen;
  DiscIO::Partition datos;
  return abre("fd:" + std::to_string(fd), &volumen, &datos);
}
extern "C" JNIEXPORT jint JNICALL Java_org_unleashed_legacy_Disco_extrae(JNIEnv *env, jclass, jint fd, jstring destino) {
  const char *texto = env->GetStringUTFChars(destino, nullptr);
  const std::string donde = texto;
  env->ReleaseStringUTFChars(destino, texto);
  return extrae("fd:" + std::to_string(fd), donde);
}
extern "C" JNIEXPORT jint JNICALL Java_org_unleashed_legacy_Disco_avance(JNIEnv *, jclass) { return total ? int(1000ll * listos / total) : 0; }
extern "C" JNIEXPORT void JNICALL Java_org_unleashed_legacy_Disco_cancela(JNIEnv *, jclass) { cancela = 1; }
#endif
#ifdef DISCO_PROGRAMA
int main(int n, char **a) { const int r = n == 3 ? extrae(a[1], a[2]) : 9; printf("resultado %d, %d de %d\n", r, listos.load(), total.load()); return r; }
#endif
