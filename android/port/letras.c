// Textos y letras dibujados por Android (java/.../Letras.java). La maquina de Java comprueba los limites
// de la pila, y el juego cambia de pila, asi que todo pasa por un hilo propio que espera pedidos.
#include <SDL3/SDL_system.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  int what;  // 1 ancho, 2 texto, 3 letra.
  const char *text;
  int a, b, c, width, height, result;
  float measures[3];
  uint8_t *ink;
} Pedido;

static pthread_mutex_t uno = PTHREAD_MUTEX_INITIALIZER, lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cambio = PTHREAD_COND_INITIALIZER;
static Pedido *pedido;
static int listo;
static JavaVM *vm;
static jclass clase;

// Desde el hilo de SDL, antes de que empiece el juego: ahi se ven las clases del programa.
void letras_start(void) {
  JNIEnv *env = SDL_GetAndroidJNIEnv();
  (*env)->GetJavaVM(env, &vm);
  jobject activity = SDL_GetAndroidActivity();
  jclass own = (*env)->GetObjectClass(env, activity);
  jmethodID loader = (*env)->GetMethodID(env, own, "getClassLoader", "()Ljava/lang/ClassLoader;");
  jobject from = (*env)->CallObjectMethod(env, activity, loader);
  jmethodID load = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, from), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  jobject found = (*env)->CallObjectMethod(env, from, load, (*env)->NewStringUTF(env, "org.unleashed.legacy.Letras"));
  if ((*env)->ExceptionCheck(env) || !found) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); fprintf(stderr, "letras: falta la clase\n"); return; }
  clase = (*env)->NewGlobalRef(env, found);
}

// NewStringUTF quiere el UTF-8 modificado de Java; por UTF-16 vale cualquier texto.
static jstring string_of(JNIEnv *env, const char *text) {
  size_t most = strlen(text) + 1, n = 0;
  jchar *out = malloc(most * 2 * sizeof *out);
  for (const uint8_t *p = (const uint8_t *)text; *p;) {
    uint32_t c = *p++;
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= 0x3fu >> more;
    while (more-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
    if (c >= 0x10000) out[n++] = (jchar)(0xd800 + ((c - 0x10000) >> 10)), c = 0xdc00 + ((c - 0x10000) & 0x3ff);
    out[n++] = (jchar)c;
  }
  jstring made = (*env)->NewString(env, out, (jsize)n);
  free(out);
  return made;
}

static void hacer(JNIEnv *env, Pedido *p) {
  static jmethodID width_id, text_id, glyph_id;
  if (!width_id) {
    width_id = (*env)->GetStaticMethodID(env, clase, "ancho", "(Ljava/lang/String;II)I");
    text_id = (*env)->GetStaticMethodID(env, clase, "texto", "(Ljava/lang/String;III[I)[B");
    glyph_id = (*env)->GetStaticMethodID(env, clase, "letra", "(III[F[I)[B");
  }
  if ((*env)->PushLocalFrame(env, 16)) return;
  jbyteArray ink = 0;
  jintArray size = (*env)->NewIntArray(env, 2);
  jfloatArray place = (*env)->NewFloatArray(env, 3);
  if (p->what == 1) p->result = (*env)->CallStaticIntMethod(env, clase, width_id, string_of(env, p->text), p->a, p->b);
  if (p->what == 2) ink = (*env)->CallStaticObjectMethod(env, clase, text_id, string_of(env, p->text), p->a, p->b, p->c, size);
  if (p->what == 3) ink = (*env)->CallStaticObjectMethod(env, clase, glyph_id, p->a, p->b, p->c, place, size);
  if ((*env)->ExceptionCheck(env)) {
    (*env)->ExceptionDescribe(env), (*env)->ExceptionClear(env);
    p->width = -1, ink = 0;
  } else if (p->what > 1) {
    jint two[2];
    (*env)->GetIntArrayRegion(env, size, 0, 2, two), (*env)->GetFloatArrayRegion(env, place, 0, 3, p->measures);
    p->width = two[0], p->height = two[1];
    if (ink) {
      jsize bytes = (*env)->GetArrayLength(env, ink);
      p->ink = malloc((size_t)bytes);
      (*env)->GetByteArrayRegion(env, ink, 0, bytes, (jbyte *)p->ink);
    }
  }
  (*env)->PopLocalFrame(env, 0);
}

static void *trabaja(void *unused) {
  JNIEnv *env;
  (*vm)->AttachCurrentThread(vm, &env, 0);
  pthread_mutex_lock(&lock);
  while (1) {
    while (!pedido) pthread_cond_wait(&cambio, &lock);
    hacer(env, pedido);
    pedido = 0, listo = 1;
    pthread_cond_broadcast(&cambio);
  }
  return 0;
}

static void pedir(Pedido *p) {
  static int started;
  if (!clase) { p->width = -1; return; }
  pthread_mutex_lock(&uno);
  pthread_mutex_lock(&lock);
  if (!started) { pthread_t thread; pthread_create(&thread, 0, trabaja, 0); started = 1; }
  pedido = p, listo = 0;
  pthread_cond_broadcast(&cambio);
  while (!listo) pthread_cond_wait(&cambio, &lock);
  pthread_mutex_unlock(&lock);
  pthread_mutex_unlock(&uno);
}

int letras_width(const char *text, int size, int kind) { Pedido p = {.what = 1, .text = text, .a = size, .b = kind}; pedir(&p); return p.result; }
uint8_t *letras_text(const char *text, int size, int kind, int pad, int *width, int *height) {
  Pedido p = {.what = 2, .text = text, .a = size, .b = kind, .c = pad};
  pedir(&p);
  *width = p.width, *height = p.height;
  return p.ink;
}
uint8_t *letras_glyph(int face, int code, int em, float measures[3], int *width, int *height) {
  Pedido p = {.what = 3, .a = face, .b = code, .c = em};
  pedir(&p);
  memcpy(measures, p.measures, sizeof p.measures), *width = p.width, *height = p.height;
  return p.ink;
}
