// The Xbox 360's boost sound for Sonic Unleashed's modern boost (boost_sound.h).
//
// The sound is the player's own: recomp/tools/x360_boost_sound.py takes it from their Xbox 360
// disc and writes boost-moderno-sonido.wav (16-bit stereo at 32 kHz) beside the game, or where
// BOOST_MODERNO_SONIDO says. The console mixes it over the game's sound when the game says a
// boost started, at the loudness boost-moderno.ini's "volumen_sonido" gives (0 to 100, 70 if
// unset). Without the file, nothing changes.
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "boost_sound.h"
#include "game_sound.h"

static int16_t *sound;   // Stereo samples.
static uint32_t length;  // In frames.
static int gain = 179;   // Of 256.
static int looked;
static atomic_uint_fast32_t playing = UINT32_MAX;  // The next frame to mix, or none.

static uint32_t le(const uint8_t *p, int bytes) {
  uint32_t v = 0;
  for (int i = bytes - 1; i >= 0; i--) v = v << 8 | p[i];
  return v;
}

static void load(void) {
  looked = 1;
  FILE *ini = fopen("boost-moderno.ini", "r");
  char line[256];
  int percent;
  while (ini && fgets(line, sizeof line, ini))
    if (sscanf(line, " volumen_sonido = %d", &percent) == 1) gain = (percent < 0 ? 0 : percent > 100 ? 100 : percent) * 256 / 100;
  if (ini) fclose(ini);
  const char *path = getenv("BOOST_MODERNO_SONIDO");
  FILE *file = fopen(path && *path ? path : "boost-moderno-sonido.wav", "rb");
  if (!file) {
    fprintf(stderr, "modern boost: no boost-moderno-sonido.wav, the game's own boost sound stays\n");
    return;
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t *data = size > 44 ? malloc((size_t)size) : 0;
  if (data && fread(data, 1, (size_t)size, file) != (size_t)size) free(data), data = 0;
  fclose(file);
  if (!data) return;
  // A plain WAV: its format chunk, then its data chunk, wherever they are.
  uint32_t channels = 0, rate = 0, bits = 0, at = 12;
  while (data && at + 8 <= (uint32_t)size) {
    uint32_t chunk = le(data + at + 4, 4);
    if (!memcmp(data + at, "fmt ", 4) && chunk >= 16) channels = le(data + at + 10, 2), rate = le(data + at + 12, 4), bits = le(data + at + 22, 2);
    if (!memcmp(data + at, "data", 4)) {
      if (channels == 2 && rate == 32000 && bits == 16 && at + 8 + chunk <= (uint32_t)size) {
        length = chunk / 4;
        sound = malloc((size_t)length * 4);
        for (uint32_t i = 0; i < length * 2; i++) sound[i] = (int16_t)le(data + at + 8 + i * 2, 2);
      }
      break;
    }
    at += 8 + chunk + (chunk & 1);
  }
  free(data);
  if (sound) fprintf(stderr, "modern boost: its sound, %.2f seconds, volume %d%%\n", length / 32000.0, gain * 100 / 256);
  else fprintf(stderr, "modern boost: boost-moderno-sonido.wav isn't 16-bit stereo at 32 kHz, the game's own boost sound stays\n");
}

int boost_sound_play(void) {
  if (!looked) load();
  if (!sound) return 0;
  atomic_store(&playing, 0);
  return 1;
}

void boost_sound_mix(int16_t *stereo, uint32_t frames) {
  uint_fast32_t from = atomic_load(&playing);
  uint32_t at = (uint32_t)from;
  if (!sound || at >= length) return;
  int loud = gain * game_sound_effects() / 256;
  for (uint32_t i = 0; i < frames && at < length; i++, at++)
    for (int c = 0; c < 2; c++) {
      int mixed = stereo[i * 2 + c] + sound[at * 2 + c] * loud / 256;
      stereo[i * 2 + c] = (int16_t)(mixed > 32767 ? 32767 : mixed < -32768 ? -32768 : mixed);
    }
  // A boost that started again meanwhile has set it back to the start: that wins.
  atomic_compare_exchange_strong(&playing, &from, at >= length ? UINT32_MAX : at);
}

static atomic_llong wave_started;  // Nanoseconds on the monotonic clock, 0 for none.

static long long now_ns(void) {
  struct timespec at;
  clock_gettime(CLOCK_MONOTONIC, &at);
  return (long long)at.tv_sec * 1000000000ll + at.tv_nsec;
}

void boost_wave_start(void) {
  static atomic_int told;
  if (!atomic_exchange(&told, 1)) fprintf(stderr, "modern boost: first shock wave\n");
  atomic_store(&wave_started, now_ns());
}

float boost_wave_age(void) {
  long long started = atomic_load(&wave_started);
  if (!started) return -1;
  float age = (float)((now_ns() - started) / 1e9);
  return age * 1000 < BOOST_WAVE_MILLISECONDS ? age : -1;
}
