// The title screen's words (title_menu.h).
//
// The game has two, to start and the options, and goes on doing both: here is only written which is
// chosen. The third, that closes the port, is known to it as neither, which it takes for the mouse
// being on nothing. Everything is placed in units of which the picture is 1024 high.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#include "cpu.h"
#include "guest_memory.h"
#include "menu_sprites.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "savestate.h"
#include "timeline.h"
#include "title_letters.h"
#include "title_menu.h"

enum { AT_CHOSEN = 3980, AT_FLAGS = 3988, STARTS = 0x20, OPTIONS = 0x10, GONE = 0x40 };
enum { PAD_PRESSED = 8, PRESSED_A = 1, PRESSED_START = 4, PRESSED_UP = 0x10, PRESSED_DOWN = 0x20 };
enum { WORDS = 3, QUIT = 2 };

// In the options' order: Japanese, English, French, German, Italian and Spanish. The first two are the game's own words.
static const char *const said[WORDS][6] = {
  {"GAME START", "START GAME", "COMMENCER LA PARTIE", "SPIEL STARTEN", "INIZIA PARTITA", "EMPEZAR PARTIDA"},
  {"OPTION", "OPTIONS", "OPTIONS", "OPTIONEN", "OPZIONI", "OPCIONES"},
  {"EXIT", "EXIT GAME", "QUITTER LE JEU", "SPIEL BEENDEN", "ESCI DAL GIOCO", "SALIR DEL JUEGO"},
};

typedef struct { int language, chosen, accepted; } Look;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Look look;
static _Atomic uint64_t alive_at, here_at, leaves_at;
static atomic_int over_mouse;
static const uint64_t ALIVE_NS = 200000000ull, CLOSES_NS = 450000000ull;
static uint64_t closes_at;

enum { BAND_TOP = 618, BAND_HIGH = 250, FIRST_AT = 666, STEP = 77, WORD_HALF = 36 };
static float picture_wide = 1024 * 16 / 9.0f;

// ---- The game's thread. ----

static void lost(void) { atomic_store(&alive_at, 0), atomic_store(&here_at, 0), atomic_store(&leaves_at, 0), closes_at = 0; }
STATE_KEEP(title_menu) { state_after_load(lost); }

int title_menu_frame(uint32_t menu, uint32_t pad, int ready) {
  static uint64_t before;
  static float last_x, last_y;
  static int chosen;
  const uint64_t time = host_nanoseconds();
  const int flags = rd8(menu + AT_FLAGS);
  atomic_store(&here_at, time);
  if (!ready || flags & GONE) return 0;
  const int fresh = time - before > ALIVE_NS, own = (int)rd32(menu + AT_CHOSEN);
  before = time;
  int does = 0;
  if (fresh) chosen = own == 1, closes_at = 0, atomic_store(&leaves_at, 0);
  else if (own >= 0 && own < QUIT) chosen = own;
  if (!(flags & (STARTS | OPTIONS)) && !closes_at && !atomic_load(&leaves_at) && pad && host(pad)) {
    uint32_t pressed = rd32(pad + PAD_PRESSED);
    const int was = chosen;
    if (pressed & (PRESSED_UP | PRESSED_DOWN)) chosen = (chosen + (pressed & PRESSED_UP ? WORDS - 1 : 1)) % WORDS;
    pressed &= ~(uint32_t)(PRESSED_UP | PRESSED_DOWN);
    float x, y;
    atomic_store(&over_mouse, mouse_pointer_shown());
    if (mouse_pointer_at(&x, &y)) {
      const int moved = !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f);
      last_x = x, last_y = y;
      y *= 1024 / 480.0f;
      int on = -1;
      for (int i = 0; i < WORDS; i++) if (x > 180 && x < 460 && fabsf(y - (float)(FIRST_AT + i * STEP)) < WORD_HALF) on = i;
      if (on >= 0 && (moved || pressed & PRESSED_A)) chosen = on;
      if (on < 0) pressed &= ~(uint32_t)PRESSED_A;
    }
    if (chosen != was) does |= TITLE_MOVED;
    if (chosen == QUIT && pressed & (PRESSED_A | PRESSED_START)) closes_at = time + CLOSES_NS, does |= TITLE_ACCEPTED;
    if (chosen == QUIT) pressed &= ~(uint32_t)(PRESSED_A | PRESSED_START);
    wr32(pad + PAD_PRESSED, pressed);
    wr32(menu + AT_CHOSEN, chosen == QUIT ? ~0u : (uint32_t)chosen);
  }
  if (closes_at && time > closes_at) window_close();
  pthread_mutex_lock(&lock);
  look = (Look){options_menu_language(), chosen, closes_at || flags & (STARTS | OPTIONS)};
  pthread_mutex_unlock(&lock);
  atomic_store(&alive_at, time);
  return does;
}

static int recent(uint64_t at, uint64_t now) { return at && now < at + ALIVE_NS; }
int title_menu_covers(void) { return recent(atomic_load(&here_at), host_nanoseconds()); }
void title_menu_leaves(void) { if (!atomic_load(&leaves_at)) atomic_store(&leaves_at, host_nanoseconds()); }

// The sky over the planet is two halves over a white picture, and the left one starts three quarters of a point too far in. The
// Wii's picture had no point there; at high resolution a white line shows on the left edge, so that half goes up to it.
// It is known by its shape: it is drawn for a moment before the title's own frames begin.
void title_piece_reaches(uint32_t piece) {
  enum { AT_CORNERS = 144, CORNER = 20 };  // Left top, left bottom, right top and right bottom: x, y, a color and a place in the texture.
  static const float edge = -0.375f, high = 480;
  const uint32_t corners = rd32(piece + AT_CORNERS);
  if (!corners) return;
  float at[3][2];
  for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) {
    const uint32_t bits = rd32(corners + (uint32_t)(i * CORNER + k * 4));
    memcpy(&at[i][k], &bits, 4);
  }
  if (!(at[0][0] > 0 && at[0][0] < 1 && at[1][0] == at[0][0] && at[2][0] > 320 && at[2][0] < 322 && at[2][1] == 0 && at[0][1] == 0 && at[1][1] == high)) return;
  uint32_t bits;
  memcpy(&bits, &edge, 4);
  wr32(corners, bits), wr32(corners + CORNER, bits);
}
int title_menu_mouse(void) { return recent(atomic_load(&alive_at), host_nanoseconds()) && atomic_load(&over_mouse); }

// ---- The drawing, on the picture's thread. ----

enum { BAND, LINE, LETTERS, SPRITES = LETTERS + WORDS * 2 };
enum { MARGIN = 40, BAND_WIDE = 1240, LINE_HIGH = 28 };
static MenuSprite sprites[SPRITES];
static float scale;
static Look drawn;
static struct { uint64_t opened_at, closed_at, last, accepted_at; float grown[WORDS]; } move;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }
static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }

static void dot(UiCanvas *c, int x, int y, float r, float g, float b, float much) {
  uint8_t *p = c->pixels + ((size_t)y * (size_t)c->width + (size_t)x) * 4;
  const float a = clamp01(much), color[4] = {r, g, b, 255};
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)((float)p[i] * (1 - a) + color[i] * a + 0.5f);
}

// White letters with a blue light around them, as the game's own; the chosen one's is wider and paler.
static void paint_word(int i, int bright) {
  MenuWord word;
  if (!title_letters_spell(said[i][drawn.language], &word)) return;
  const float size = fminf(1.12f, 690 / word.wide), w = word.wide * size + 2 * MARGIN, h = TITLE_LETTERS_HIGH * size + 2 * MARGIN;
  UiCanvas *c = menu_sprite_renew(&sprites[LETTERS + i * 2 + bright], (uint64_t)(drawn.language * 8 + i * 2 + bright + 1), w, h, scale);
  if (!c) return;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / scale - MARGIN) / size, y = (((float)py + 0.5f) / scale - MARGIN) / size;
    const float away = title_letters_away(&word, x, y) * size;
    if (away > MARGIN) continue;
    const float out = fmaxf(away, 0), end = clamp01((MARGIN - away) / 12);
    if (bright) dot(c, px, py, 20, 120, 255, end * (0.95f * expf(-out / 11))), dot(c, px, py, 80, 220, 255, 0.95f * expf(-out / 3.6f));
    else dot(c, px, py, 0, 60, 200, end * 0.9f * expf(-out / 7)), dot(c, px, py, 16, 110, 240, 0.9f * expf(-out / 3.0f));
    const float t = clamp01(y / TITLE_LETTERS_HIGH), low = bright ? 0 : 18 * t;
    dot(c, px, py, 255 - 2 * low, 255 - low, 255, clamp01(0.5f - away * scale));
  }
}

static void paint_band(void) {
  UiCanvas *c = menu_sprite_renew(&sprites[BAND], 1, BAND_WIDE, BAND_HIGH, scale);
  if (c) for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = fabsf(((float)px + 0.5f) / (float)c->width * 2 - 1), y = ((float)py + 0.5f) / (float)c->height, side = clamp01((1 - x) / 0.62f), edge = y < 0.5f ? y : 1 - y;
    dot(c, px, py, 8, 26, 84, side * side * (3 - 2 * side) * (0.42f + 0.22f * clamp01(1 - edge * 5)));
  }
  c = menu_sprite_renew(&sprites[LINE], 1, BAND_WIDE, LINE_HIGH, scale);
  if (c) for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = fabsf(((float)px + 0.5f) / (float)c->width * 2 - 1), y = fabsf(((float)py + 0.5f) / scale - LINE_HIGH / 2.0f), side = clamp01((1 - x) / 0.7f), fade = clamp01((LINE_HIGH / 2.0f - y) / 4);
    dot(c, px, py, 48, 110, 255, fade * side * 0.75f * expf(-y / 3.4f)), dot(c, px, py, 235, 245, 255, side * side * clamp01(1.9f - y));
  }
}

int title_menu_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  static unsigned serial;
  if (!recent(atomic_load(&alive_at), now)) {
    if (there_before) there_before = 0, move.closed_at = now;
    if (!move.closed_at || since(now, move.closed_at) > 0.2f) { move.closed_at = 0; return 0; }
    *number = ++serial;
    return 1;
  }
  pthread_mutex_lock(&lock);
  const Look latest = look;
  pthread_mutex_unlock(&lock);
  if (!there_before) memset(&move, 0, sizeof move), move.opened_at = move.last = now, move.grown[latest.chosen] = 1;
  else if (latest.accepted && !drawn.accepted) move.accepted_at = now;
  there_before = 1;
  drawn = latest;
  *number = ++serial;  // The light on what is chosen always moves.
  return 1;
}

void title_menu_draw(UiCanvas *c, uint64_t now) {
  const float scale_was = c->scale;
  scale = (float)c->height / 1024, picture_wide = (float)c->width / scale, c->scale = scale;
  const float step = since(now, move.last), open = since(now, move.opened_at), gone = move.accepted_at ? since(now, move.accepted_at) : 0;
  const float out = (move.closed_at ? 1 - clamp01(since(now, move.closed_at) / 0.2f) : 1) * (1 - clamp01((gone - 0.26f) / 0.18f))
    * (1 - clamp01(since(now, atomic_load(&leaves_at)) / 0.35f));  // With the game's own way to the dark.
  move.last = now;
  const float middle = picture_wide / 2, wide = ease(open / 0.3f);
  paint_band();
  menu_sprite_lay(c, &sprites[BAND], middle - BAND_WIDE / 2.0f, BAND_TOP, scale, 1, wide * out, 0);
  for (int i = 0; i < 2; i++) menu_sprite_lay(c, &sprites[LINE], middle - BAND_WIDE / 2.0f + (i ? 1 : -1) * (1 - wide) * 300, BAND_TOP + (float)i * BAND_HIGH - LINE_HIGH / 2.0f, scale, 1, wide * out, 0);
  const float beat = 0.5f + 0.5f * sinf((float)(now % 6283185307ull) / 1e9f * 4);
  const float flash = gone > 0 ? 0.5f + 0.5f * cosf(gone * 40) : 0;
  for (int i = 0; i < WORDS; i++) {
    const int on = i == drawn.chosen;
    float *grown = &move.grown[i];
    *grown += ((float)on - *grown) * (1 - expf(-step * 16));
    paint_word(i, 0), paint_word(i, 1);
    const MenuSprite *s = &sprites[LETTERS + i * 2];
    const float come = ease((open - 0.06f * (float)i) / 0.3f), size = 0.78f + 0.22f * *grown, shown = come * out * (gone > 0 && !on ? 1 - clamp01(gone / 0.2f) : 1);
    const float x = middle - s->w * size / 2 + (i & 1 ? 1 : -1) * (1 - come) * 120, y = (float)(FIRST_AT + i * STEP) - s->h * size / 2;
    if (*grown < 0.98f) menu_sprite_lay(c, s, x, y, scale, size, shown * (1 - *grown), 0);
    if (*grown > 0.02f) menu_sprite_lay(c, s + 1, x, y, scale, size, shown * *grown, on && gone > 0 ? 0.7f * flash : 0.18f * beat);
  }
  c->scale = scale_was;
}
