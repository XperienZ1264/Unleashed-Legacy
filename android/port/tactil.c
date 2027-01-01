#include "tactil.h"
#include "../src/recomp/runtime/options_state.h"
#include <SDL3/SDL.h>
#include <jni.h>
#include <stdatomic.h>

static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static TouchState touched;
static Uint64 released_at[32];
static atomic_int shown, start_down;

TouchState touch_state(void) {
  pthread_mutex_lock(&state_lock);
  TouchState now = touched;
  // Un toque dura unos cuatro cuadros del juego a 30, o los mas cortos se perderian.
  const Uint64 time = SDL_GetTicks();
  for (int i = 0; i < 32; i++) if (released_at[i] > time) now.buttons |= 1u << i;
  pthread_mutex_unlock(&state_lock);
  if (atomic_load(&start_down)) now.buttons |= 1u << 6;
  return now;
}
void touch_show(int on) { atomic_store(&shown, on); }
void touch_start_pressed(int down) { atomic_store(&start_down, down); }

JNIEXPORT void JNICALL Java_org_unleashed_legacy_Juego_toca(JNIEnv *env, jclass type, jint buttons, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jboolean lt, jboolean rt) {
  pthread_mutex_lock(&state_lock);
  for (int i = 0; i < 32; i++) if ((uint32_t)buttons & ~touched.buttons & 1u << i) released_at[i] = SDL_GetTicks() + 130;
  touched = (TouchState){(uint32_t)buttons, {lx, ly}, {rx, ry}, {lt, rt}};
  pthread_mutex_unlock(&state_lock);
}

JNIEXPORT jint JNICALL Java_org_unleashed_legacy_Juego_estado(JNIEnv *env, jclass type) {
  const int style = options_state.icons == PAD_ICONS_PLAYSTATION ? 1 : options_state.icons == PAD_ICONS_SWITCH ? 2 : 0;
  return atomic_load(&shown) | options_state.touch << 1 | style << 3;
}
