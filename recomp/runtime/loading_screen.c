// The port's own loading screen (loading_screen.h).
//
// Everything is placed in units of which the picture is 1024 high. The globe is a ball of dark
// glass drawn once, with its lines worked out each frame as it turns: what is behind it goes
// first and faint, then the ball, then what is in front.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "loading_screen.h"
#include "menu_frame.h"
#include "menu_sprites.h"
#include "options_menu.h"
#include "savestate.h"
#include "timeline.h"
#include "title_letters.h"
#include "video_menu.h"

static _Atomic uint64_t alive_at;
static atomic_int parts, dark, language;
static const uint64_t ALIVE_NS = 200000000ull;

static void lost(void) { atomic_store(&alive_at, 0); }
STATE_KEEP(loading_screen) { state_after_load(lost); }

int loading_screen_frame(int shown, int night) {
  if (!video_settings_modern()) return 0;
  atomic_store(&parts, shown), atomic_store(&dark, night), atomic_store(&language, options_menu_language());
  atomic_store(&alive_at, host_nanoseconds());
  return 1;
}

// ---- The drawing, on the picture's thread. ----

static const char *const said[6] = {"NOW LOADING", "LOADING", "CHARGEMENT", "LADEN", "CARICAMENTO", "CARGANDO"};
enum { MOST_LETTERS = 12, ABOVE = 0, BELOW, GLEAM, HALO, BALL, SPARK, LETTERS, SPRITES = LETTERS + MOST_LETTERS };
enum { RADIUS = 124, HALO_SIZE = 720, BALL_SIZE = 2 * RADIUS + 12, SPARK_SIZE = 72, LETTER_ROOM = 24 };
static const float PI = 3.14159265f, LETTER_SIZE = 1.25f;
static MenuSprite sprites[SPRITES];
static float scale, wide;
static int night;
static struct { uint64_t opened_at, last; float globe, word, arcs, turned; } move;
static struct { char text[8]; float at; } letters[MOST_LETTERS];
static int letter_count, letters_of = -1;
static float letters_wide;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }
static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }

// The same colors for both, turned to purple by night.
static uint32_t hue(uint32_t color) {
  if (!night) return color;
  const int r = (int)(color >> 24), g = (int)(color >> 16 & 255), b = (int)(color >> 8 & 255), more = b - r;
  const int red = r + more * 58 / 100, green = g - more * 38 / 100;
  return UI_RGBA(red > 255 ? 255 : red, green < 0 ? 0 : green, b, color & 255);
}
static uint32_t faint(uint32_t color, float much) { return (color & ~255u) | (uint32_t)((float)(color & 255) * clamp01(much) + 0.5f); }
#define HUE(r, g, b, a) hue(UI_RGBA(r, g, b, a))
#define LIGHT HUE(0xc4, 0xf4, 0xff, 0xff)
#define BLUE HUE(0x3c, 0xb4, 0xff, 0xff)

static UiCanvas *renew(int which, uint64_t key, float w, float h) { return menu_sprite_renew(&sprites[which], key * 2 + (uint64_t)night, w, h, scale); }
static void lay(UiCanvas *to, int which, float x, float y, float size, float alpha, float light) { menu_sprite_lay(to, &sprites[which], x, y, scale, size, alpha, light); }

static void dot(UiCanvas *c, int px, int py, uint32_t color, float much) {
  uint8_t *p = c->pixels + ((size_t)py * (size_t)c->width + (size_t)px) * 4;
  const float a = clamp01(much) * (float)(color & 255) / 255;
  for (int i = 0; i < 3; i++) p[i] = (uint8_t)((float)(color >> (24 - 8 * i) & 255) * a + (float)p[i] * (1 - a) + 0.5f);
  p[3] = (uint8_t)(255 * a + (float)p[3] * (1 - a) + 0.5f);
}

static void paint_lights(void) {
  UiCanvas *c = renew(HALO, 1, HALO_SIZE, HALO_SIZE);
  if (c) for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float d = hypotf(((float)px + 0.5f) / scale - HALO_SIZE / 2.0f, ((float)py + 0.5f) / scale - HALO_SIZE / 2.0f), out = fmaxf(d - RADIUS, 0), end = clamp01((HALO_SIZE / 2.0f - d) / 90);
    dot(c, px, py, HUE(0x0c, 0x5c, 0xf0, 0xff), end * 0.42f * expf(-out / 78)), dot(c, px, py, HUE(0x3c, 0xb4, 0xff, 0xff), end * 0.55f * expf(-out / 17));
  }
  c = renew(BALL, 1, BALL_SIZE, BALL_SIZE);
  if (c) for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / scale - BALL_SIZE / 2.0f) / RADIUS, y = (((float)py + 0.5f) / scale - BALL_SIZE / 2.0f) / RADIUS, d = hypotf(x, y), in = clamp01(0.5f + (1 - d) * RADIUS * scale);
    if (in <= 0) continue;
    const float edge = clamp01(d), up = clamp01(0.5f - 0.5f * (x * 0.5f + y));
    dot(c, px, py, HUE(0x02, 0x0c, 0x38, 0xff), in * 0.93f);
    dot(c, px, py, HUE(0x0c, 0x50, 0xd0, 0xff), in * (0.25f + 0.6f * up) * edge * edge);
    dot(c, px, py, HUE(0x34, 0xa8, 0xff, 0xff), in * 0.75f * powf(edge, 7));
    dot(c, px, py, HUE(0xe4, 0xfc, 0xff, 0xff), in * powf(edge, 26) * (0.35f + 0.65f * up));
    // The sun's shine by day; by night a crescent moon's, along one side.
    const float sx = x + 0.38f, sy = y + 0.46f;
    if (night) dot(c, px, py, HUE(0xd8, 0xf4, 0xff, 0xff), in * 0.8f * clamp01((d - 0.55f) / 0.45f) * clamp01((hypotf(x - 0.34f, y - 0.24f) - 0.98f) / 0.16f));
    else dot(c, px, py, HUE(0xf4, 0xff, 0xff, 0xff), in * 0.6f * expf(-(sx * sx * 1.4f + sy * sy * 3.6f) * 9));
  }
  c = renew(SPARK, 1, SPARK_SIZE, SPARK_SIZE);
  if (c) for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = ((float)px + 0.5f) / scale - SPARK_SIZE / 2.0f, y = ((float)py + 0.5f) / scale - SPARK_SIZE / 2.0f, d = hypotf(x, y), end = clamp01((SPARK_SIZE / 2.0f - d) / 8);
    dot(c, px, py, BLUE, end * 0.9f * expf(-d / 9)), dot(c, px, py, UI_RGBA(0xff, 0xff, 0xff, 0xff), end * (expf(-d * d / 36) + 0.7f * expf(-fabsf(x) / 9 - y * y / 2) + 0.7f * expf(-fabsf(y) / 9 - x * x / 2)));
  }
}

static float word_wide(const char *text) { MenuWord word; return title_letters_spell(text, &word) ? word.wide * LETTER_SIZE : 0; }
static void spell(int which) {
  const char *text = said[which];
  letters_of = which, letter_count = 0, letters_wide = word_wide(text);
  for (int i = 0; text[i] && letter_count < MOST_LETTERS; i++) {
    char upto[32], one[2] = {text[i], 0};
    if (text[i] == ' ') continue;
    snprintf(upto, sizeof upto, "%.*s", i + 1, text);
    letters[letter_count].at = word_wide(upto) - word_wide(one);
    snprintf(letters[letter_count++].text, sizeof letters->text, "%s", one);
  }
}
static void draw_word(UiCanvas *c, float clock, float shown) {
  const int which = atomic_load(&language) % 6;
  if (which != letters_of) spell(which);
  const float left = (wide - letters_wide) / 2, age = since(host_nanoseconds(), move.opened_at);
  for (int i = 0; i < letter_count; i++) {
    const float w = word_wide(letters[i].text) + 2 * LETTER_ROOM;
    UiCanvas *q = renew(LETTERS + i, (uint64_t)(which * 64 + i + 1), w, MENU_TITLE_HIGH);
    if (q) menu_title(q, letters[i].text, hue);
    const float wave = powf(0.5f + 0.5f * sinf(clock * 4.2f - (float)i * 0.62f), 6), come = ease((age - 0.05f * (float)i) / 0.3f);
    lay(c, LETTERS + i, left + letters[i].at - LETTER_ROOM, 8 - 9 * wave - (1 - come) * 70 - (1 - shown) * 140, 1, shown * come, 0.55f * wave);
  }
  // Arrows on both sides that light one after another, towards the word.
  for (int side = -1; side < 2; side += 2) for (int i = 0; i < 3; i++) {
    const float x = wide / 2 + (float)side * (letters_wide / 2 + 46 + (float)i * 26), y = 63 - (1 - shown) * 140, lit = powf(0.5f + 0.5f * sinf(clock * 5 + (float)i * 1.1f), 3);
    ui_line(c, x + (float)side * 9, y - 15, x - (float)side * 5, y, 6, faint(BLUE, shown * (0.35f + 0.65f * lit)));
    ui_line(c, x - (float)side * 5, y, x + (float)side * 9, y + 15, 6, faint(BLUE, shown * (0.35f + 0.65f * lit)));
    ui_line(c, x + (float)side * 9, y - 15, x - (float)side * 5, y, 2.6f, faint(LIGHT, shown * lit)), ui_line(c, x - (float)side * 5, y, x + (float)side * 9, y + 15, 2.6f, faint(LIGHT, shown * lit));
  }
}

typedef struct { float x, y, z; } Spot;
// Turns a point of the globe with it, and leans it as the Earth does.
static Spot turned(float x, float y, float z, float turn) {
  const float a = x * cosf(turn) + z * sinf(turn), b = z * cosf(turn) - x * sinf(turn);
  const float up = 0.42f, y1 = y * cosf(up) - b * sinf(up), z1 = b * cosf(up) + y * sinf(up);
  const float lean = 0.40f;
  return (Spot){a * cosf(lean) - y1 * sinf(lean), y1 * cosf(lean) + a * sinf(lean), z1};
}
static void globe_line(UiCanvas *c, Spot a, Spot b, float cx, float cy, float r, int front, float much) {
  const float z = (a.z + b.z) / 2;
  if ((z > 0) != front) return;
  const float near = clamp01(fabsf(z));
  if (front) ui_line(c, cx + a.x * r, cy + a.y * r, cx + b.x * r, cy + b.y * r, 6, faint(BLUE, much * 0.32f * near));
  ui_line(c, cx + a.x * r, cy + a.y * r, cx + b.x * r, cy + b.y * r, front ? 1.6f + 1.2f * near : 1.5f, faint(front ? LIGHT : BLUE, much * (front ? 0.35f + 0.6f * near : 0.30f)));
}
static void draw_lines(UiCanvas *c, float cx, float cy, float r, float turn, int front, float much) {
  enum { MERIDIANS = 6, STEPS = 40 };
  for (int m = 0; m < MERIDIANS; m++) {
    const float at = PI * (float)m / MERIDIANS;
    Spot last = {0};
    for (int i = 0; i <= STEPS; i++) {
      const float a = 2 * PI * (float)i / STEPS;
      const Spot p = turned(sinf(a) * cosf(at), cosf(a), sinf(a) * sinf(at), turn);
      if (i) globe_line(c, last, p, cx, cy, r, front, much);
      last = p;
    }
  }
  for (int l = -2; l <= 2; l++) {
    const float up = (float)l * 0.5f, across = cosf(up);
    Spot last = {0};
    for (int i = 0; i <= STEPS; i++) {
      const float a = 2 * PI * (float)i / STEPS;
      const Spot p = turned(across * cosf(a), sinf(up), across * sinf(a), turn);
      if (i) globe_line(c, last, p, cx, cy, r, front, much);
      last = p;
    }
  }
}
// Three lights go round it, each with a tail, now behind and now in front.
static Spot orbit(int which, float a) {
  static const float lean[3] = {0.45f, -0.62f, 1.45f}, flat[3] = {0.30f, 0.36f, 0.24f}, far[3] = {1.42f, 1.62f, 1.82f};
  const float x = cosf(a) * far[which], y = sinf(a) * far[which] * flat[which], z = sinf(a);
  return (Spot){x * cosf(lean[which]) - y * sinf(lean[which]), x * sinf(lean[which]) + y * cosf(lean[which]), z};
}
static void draw_orbits(UiCanvas *c, float cx, float cy, float r, float clock, int front, float much) {
  enum { ROUND = 60, TAIL = 22 };
  static const float speed[3] = {2.6f, -2.1f, 1.7f};
  for (int o = 0; o < 3; o++) {
    for (int i = 0; i < ROUND; i++) {
      const Spot a = orbit(o, 2 * PI * (float)i / ROUND), b = orbit(o, 2 * PI * (float)(i + 1) / ROUND);
      if ((a.z + b.z > 0) == front) ui_line(c, cx + a.x * r, cy + a.y * r, cx + b.x * r, cy + b.y * r, 1.5f, faint(BLUE, much * (front ? 0.45f : 0.22f)));
    }
    const float head = clock * speed[o] + (float)o * 2.1f, back = speed[o] < 0 ? 1 : -1;
    for (int i = TAIL - 1; i >= 0; i--) {
      const Spot a = orbit(o, head + back * (float)i * 0.06f), b = orbit(o, head + back * (float)(i + 1) * 0.06f);
      if ((a.z > 0) != front) continue;
      const float left = 1 - (float)i / TAIL;
      ui_line(c, cx + a.x * r, cy + a.y * r, cx + b.x * r, cy + b.y * r, 2 + 9 * left, faint(BLUE, much * 0.35f * left)), ui_line(c, cx + a.x * r, cy + a.y * r, cx + b.x * r, cy + b.y * r, 1 + 4 * left, faint(LIGHT, much * 0.9f * left * left));
    }
    const Spot p = orbit(o, head);
    if ((p.z > 0) == front) lay(c, SPARK, cx + p.x * r - SPARK_SIZE / 2.0f, cy + p.y * r - SPARK_SIZE / 2.0f, 1, much, 0);
  }
}
// Around it: rays that breathe by day, and by night flames that curl.
static void draw_rays(UiCanvas *c, float cx, float cy, float r, float clock, float much) {
  enum { RAYS = 36 };
  for (int i = 0; i < RAYS; i++) {
    const float a = 2 * PI * (float)i / RAYS + clock * (night ? -0.25f : 0.18f), long_ = 0.5f + 0.5f * sinf(clock * 2.3f + (float)(i * 7 % RAYS) * 1.7f);
    if (!night) {
      const float from = r * 1.10f, to = r * (1.16f + 0.26f * long_);
      ui_line(c, cx + cosf(a) * from, cy + sinf(a) * from, cx + cosf(a) * to, cy + sinf(a) * to, 3.4f, faint(BLUE, much * (0.2f + 0.5f * long_)));
      continue;
    }
    for (int k = 0; k < 6; k++) {
      const float t0 = (float)k / 6, t1 = (float)(k + 1) / 6, high = 0.10f + 0.30f * long_, r0 = r * (1.06f + high * t0), r1 = r * (1.06f + high * t1), a0 = a + 0.34f * t0 * t0, a1 = a + 0.34f * t1 * t1;
      ui_line(c, cx + cosf(a0) * r0, cy + sinf(a0) * r0, cx + cosf(a1) * r1, cy + sinf(a1) * r1, 7 * (1 - t0) + 1, faint(BLUE, much * 0.5f * (1 - t0)));
    }
  }
}
static void draw_ring(UiCanvas *c, float cx, float cy, float r, float thick, uint32_t color) {
  if (color & 255) ui_line_box(c, cx - r, cy - r, 2 * r, 2 * r, r, thick, color);
}
static void draw_globe(UiCanvas *c, float clock, float grown, float going) {
  const float cx = wide / 2, cy = 520, leaves = clamp01(going), size = (0.55f + 0.45f * ease(grown)) * (1 + 0.5f * leaves * leaves), r = RADIUS * size, much = clamp01(grown * 1.4f) * (1 - leaves);
  if (much <= 0) return;
  // Light that is drawn in along the middle of the screen, from both sides.
  for (int i = 0; i < 18; i++) {
    const float t = fmodf(clock * (0.55f + 0.05f * (float)(i * 5 % 7)) + (float)(i * 11 % 18) / 18, 1), side = i & 1 ? 1 : -1, far = (1 - t * t) * (wide / 2 + 120), y = cy + ((float)(i * 7 % 18) - 8.5f) * 26 * (0.22f + 0.78f * (1 - t)), long_ = 150 * (1 - t) + 20;
    if (far < r * 1.1f) continue;
    const uint32_t color = faint(BLUE, much * 0.75f * sinf(t * PI));
    ui_line(c, cx + side * far, y, cx + side * (far + long_), y + (y - cy) * 0.1f, 2.2f, faint(color, 0.45f)), ui_line(c, cx + side * far, y, cx + side * (far + long_ * 0.35f), y + (y - cy) * 0.035f, 3.4f, color);
  }
  const float beat = 0.5f + 0.5f * sinf(clock * 3);
  lay(c, HALO, cx - HALO_SIZE * size / 2, cy - HALO_SIZE * size / 2, size, much * (0.72f + 0.28f * beat), 0);
  for (int i = 0; i < 3; i++) {
    const float t = fmodf(clock * 0.42f + (float)i / 3, 1);
    draw_ring(c, cx, cy, r * (1.05f + 2.0f * t), 3.4f - 2 * t, faint(BLUE, much * 0.55f * (1 - t) * (1 - t) * clamp01(t * 8)));
  }
  draw_rays(c, cx, cy, r, clock, much);
  draw_orbits(c, cx, cy, r, clock, 0, much);
  lay(c, BALL, cx - BALL_SIZE * size / 2, cy - BALL_SIZE * size / 2, size, much, 0.10f * beat);
  draw_lines(c, cx, cy, r, move.turned, 0, much), draw_lines(c, cx, cy, r, move.turned, 1, much);
  draw_orbits(c, cx, cy, r, clock, 1, much);
}

static const float GOES = 0.3f;
int loading_screen_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  static unsigned serial;
  const uint64_t at = atomic_load(&alive_at);
  const int alive = at && now < at + ALIVE_NS;
  if (alive && !there_before && move.globe + move.word + move.arcs <= 0) memset(&move, 0, sizeof move), move.opened_at = move.last = now;
  there_before = alive;
  if (!alive) {
    atomic_store(&parts, 0);
    if (move.globe + move.word + move.arcs <= 0) return 0;
  }
  *number = ++serial;  // Something always moves on it.
  return 1;
}

static void towards(float *what, int there, float seconds, float takes) { *what = clamp01(*what + (there ? seconds : -seconds) / takes); }

void loading_screen_draw(UiCanvas *c, uint64_t now) {
  const int shown = atomic_load(&parts), open = (shown & LOADING_OPEN) != 0;
  if (open) night = atomic_load(&dark);
  scale = (float)c->height / 1024;
  const float scale_was = c->scale, seconds = fminf(since(now, move.last), 0.1f), clock = (float)(now % 628318530718ull) / 1e9f;
  const int globe = open && shown & LOADING_GLOBE;
  wide = (float)c->width / scale, c->scale = scale, move.last = now;
  towards(&move.globe, globe, seconds, globe ? 0.45f : GOES), towards(&move.arcs, open, seconds, 0.32f), towards(&move.word, open, seconds, 0.28f);
  move.turned = fmodf(move.turned + seconds * (1.3f + 5 * (globe ? 1 - move.globe : 0)), 2 * PI);
  UiCanvas *q;
  for (int i = 0; i < 2; i++) if ((q = renew(ABOVE + i, 1, wide, MENU_ARC_HIGH)) != 0) menu_arc(q, wide, i, hue);
  if ((q = renew(GLEAM, 1, MENU_GLEAM_WIDE, MENU_GLEAM_HIGH)) != 0) menu_gleam(q, hue);
  paint_lights();
  menu_shade(c, 0xff, move.arcs * (open ? 3 : 1.7f));  // It stays dark for a moment more, as what is behind takes a frame or two to be whole.
  if (globe) draw_globe(c, clock, move.globe, 0);
  else draw_globe(c, clock, 1, 1 - move.globe);
  const float in = ease(move.arcs);
  if (in > 0) {
    lay(c, ABOVE, 0, (in - 1) * 150, 1, in, 0), lay(c, BELOW, 0, 1024 - MENU_ARC_HIGH + (1 - in) * 120, 1, in, 0);
    for (int i = 0; i < 4; i++) {
      const int below = i & 1;
      const float at = fmodf(clock / (2 * PI) * 3 + (float)(i / 2) * 0.5f + (float)below * 0.25f, 1), x = (below ? 1 - at : at) * (wide + 260) - 130, edge = menu_arc_edge(x, wide, below) - 2;
      lay(c, GLEAM, x - 130, below ? 1024 - edge - 12 : edge - 12, 1, in * sinf(at * PI), 0);
    }
  }
  if (move.word > 0) draw_word(c, clock, ease(move.word));
  c->scale = scale_was;
}
