// What each video option does, in pictures (option_samples.h).
//
// The file: "OPTPICS1", how many there are, and for each its name (16 bytes, ended by a 0), its
// width, its height and its pixels, RGB from the top row. A setting with steps has a picture
// for each, named after the row and the step. What the picture filters do (gx_vulkan_post.c) is
// worked out here on one picture, with the same sums as there.
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "option_samples.h"

enum { MOST_SAMPLES = 96, MOST_SIDE = 4096, NAME = 16, FILM = 10 };
typedef struct { char name[NAME]; int width, height; uint8_t *rgba; } Sample;
static Sample samples[MOST_SAMPLES];
static int count;

static void load(void) {
  char path[1024], magic[8];
  pad_icons_file("muestras-opciones.bin", "MUESTRAS_OPCIONES", path, sizeof path);
  FILE *file = fopen(path, "rb");
  if (!file) { fprintf(stderr, "option samples: no %s, so the options have no pictures\n", path); return; }
  uint32_t many = 0, size[2];
  int whole = fread(magic, 1, 8, file) == 8 && !memcmp(magic, "OPTPICS1", 8) && fread(&many, 4, 1, file) == 1 && many <= MOST_SAMPLES;
  for (uint32_t i = 0; whole && i < many; i++) {
    Sample *s = &samples[count];
    whole = fread(s->name, 1, NAME, file) == NAME && fread(size, 4, 2, file) == 2 && size[0] && size[1] && size[0] <= MOST_SIDE && size[1] <= MOST_SIDE;
    if (!whole) break;
    s->name[NAME - 1] = 0;
    size_t pixels = (size_t)size[0] * size[1];
    s->rgba = malloc(pixels * 4);
    whole = s->rgba && fread(s->rgba + pixels, 3, pixels, file) == pixels;
    if (!whole) { free(s->rgba), s->rgba = 0; break; }
    // Read into the end of the room, and spread out from its start: a pixel is never written over before it is read.
    for (size_t p = 0; p < pixels; p++) {
      uint8_t rgb[3];
      memcpy(rgb, s->rgba + pixels + p * 3, 3);
      memcpy(s->rgba + p * 4, rgb, 3), s->rgba[p * 4 + 3] = 255;
    }
    s->width = (int)size[0], s->height = (int)size[1];
    count++;
  }
  fclose(file);
  fprintf(stderr, "option samples: %d pictures from %s%s\n", count, path, whole ? "" : ", which is cut short or isn't a file of them");
}

static const Sample *sample(const char *name, int step) {
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, load);
  char full[32];
  snprintf(full, sizeof full, step >= 0 ? "%s%d" : "%s", name, step);
  for (int i = 0; i < count; i++) if (!strcmp(samples[i].name, full)) return &samples[i];
  return 0;
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// The picture as the filters leave it, in new memory. Lines go by the place on the screen the picture was cut from.
static uint8_t *filtered(const Sample *s, OptionRow row) {
  const OptionsState *o = &options_state;
  float sharpness = row == ROW_SHARPNESS ? (float)o->sharpness / 10 : 0, brightness = row == ROW_BRIGHTNESS ? (float)o->brightness / 10 : 1;
  float contrast = row == ROW_CONTRAST ? (float)o->contrast / 10 : 1, saturation = row == ROW_SATURATION ? (float)o->saturation / 10 : 1;
  float lines = row == ROW_LINES ? (float)o->lines / 10 : 0;
  uint8_t *out = malloc((size_t)s->width * s->height * 4);
  if (!out) return 0;
  for (int y = 0; y < s->height; y++) {
    float dark = 1 - lines * 0.6f * (0.5f - 0.5f * cosf(((float)y + 0.5f) / 1080 * 240 * 6.2831853f));
    for (int x = 0; x < s->width; x++) {
      const uint8_t *at = s->rgba + ((size_t)y * s->width + x) * 4;
      const uint8_t *near[4] = {y ? at - s->width * 4 : at, x ? at - 4 : at, x + 1 < s->width ? at + 4 : at, y + 1 < s->height ? at + s->width * 4 : at};
      float c[3];
      for (int i = 0; i < 3; i++) {
        c[i] = (float)at[i] / 255;
        if (sharpness > 0) {
          float least = c[i], most = c[i], sum = 0;
          for (int n = 0; n < 4; n++) { float v = (float)near[n][i] / 255; sum += v, least = fminf(least, v), most = fmaxf(most, v); }
          float room = 0.25f * (most - least);
          c[i] = fmaxf(least - room, fminf(most + room, c[i] + sharpness * 1.5f * (c[i] - 0.25f * sum)));
        }
        c[i] = clamp01((c[i] - 0.5f) * contrast + 0.5f) * brightness;
      }
      float grey = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
      uint8_t *to = out + ((size_t)y * s->width + x) * 4;
      for (int i = 0; i < 3; i++) to[i] = (uint8_t)lrintf(255 * clamp01((grey + (c[i] - grey) * saturation) * dark));
      to[3] = 255;
    }
  }
  return out;
}

static const Sample *sample_of(OptionRow row, int percent) {
  const OptionsState *o = &options_state;
  switch (row) {
  case ROW_ASPECT: return sample("forma", o->format);
  case ROW_SCALE: percent = (percent + 12) / 25 * 25; return sample("escala", percent < 50 ? 50 : percent > 200 ? 200 : percent);
  case ROW_VSYNC: return sample("vsync", o->vsync != 0);
  case ROW_MSAA: return sample("msaa", o->samples);
  case ROW_ALPHA: return sample("alfa", o->samples && o->samples_alpha);
  case ROW_SMOOTH: return sample("fxaa", o->smooth != 0);
  case ROW_TEXTURES: return sample("texturas", o->textures);
  case ROW_SHADOWS: return sample("sombras", o->shadows);
  case ROW_GI: return sample("gi", o->light != 0);
  case ROW_BLUR: return sample("turbo", o->blur && o->modern_sonic);
  case ROW_FILMS: return sample("cine", o->films != 0);
  case ROW_COUNTER: return sample("contador", o->counter != 0);
  case ROW_BRIGHTNESS: case ROW_CONTRAST: case ROW_SATURATION: return sample("escena", -1);
  case ROW_SHARPNESS: case ROW_LINES: return sample("detalle", -1);
  default: return 0;
  }
}

int option_samples_draw(UiCanvas *c, OptionRow row, int percent, float x, float y, float width, float height) {
  if (row == ROW_FPS) {  // As many frames of the same moment as the rate shows, side by side.
    int shown = (options_state.frame_rate + 7) / 15;
    shown = shown < 1 ? 1 : shown > FILM ? FILM : shown;
    float gap = 3, w = (width - gap * (float)(shown - 1)) / (float)shown;
    for (int i = 0; i < shown; i++) {
      const Sample *s = sample("cuadro", shown > 1 ? i * (FILM - 1) / (shown - 1) : 0);
      if (!s) return 0;
      // The middle of it, as wide as its place in the row.
      int across = (int)lrintf((float)s->height * w / height), left;
      if (across > s->width) across = s->width;
      left = (s->width - across) / 2;
      uint8_t *part = malloc((size_t)across * s->height * 4);
      if (!part) return 0;
      for (int r = 0; r < s->height; r++) memcpy(part + (size_t)r * across * 4, s->rgba + ((size_t)r * s->width + left) * 4, (size_t)across * 4);
      ui_picture_fitted(c, part, across, s->height, x + (w + gap) * (float)i, y, w, height);
      free(part);
    }
    return 1;
  }
  const Sample *s = sample_of(row, percent);
  if (!s) return 0;
  int filters = row == ROW_BRIGHTNESS || row == ROW_CONTRAST || row == ROW_SATURATION || row == ROW_SHARPNESS || row == ROW_LINES;
  uint8_t *changed = filters ? filtered(s, row) : 0;
  const uint8_t *pixels = changed ? changed : s->rgba;
  // A small piece is there for its pixels to be seen: it is enlarged with them square.
  if (s->width < 420) {
    float size = fminf(width / (float)s->width, height / (float)s->height), w = (float)s->width * size, h = (float)s->height * size;
    ui_picture(c, pixels, s->width, s->height, x + (width - w) / 2, y + (height - h) / 2, w, h);
  } else ui_picture_fitted(c, pixels, s->width, s->height, x, y, width, height);
  free(changed);
  return 1;
}
