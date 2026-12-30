// The port's own gallery (gallery_screen.h).
//
// The game's gallery has pages of twelve things and goes on running underneath: it opens what is
// chosen, plays the songs and films, goes to the next and marks them as seen. Here everything of a
// kind is on one screen that slides, with what is chosen beside it, larger. The game's thread notes
// what the gallery is at and writes in it what is chosen; the thread that shows the picture draws it.
// What is shown comes from the disc as it is (gallery_files.c). Everything is placed in units of which
// the picture is 1024 high.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "cpu.h"
#include "gallery_files.h"
#include "gallery_screen.h"
#include "guest_memory.h"
#include "input.h"
#include "map_art.h"
#include "map_screens_words.h"
#include "menu_frame.h"
#include "menu_sprites.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "options_words.h"
#include "pad_icons.h"
#include "savestate.h"
#include "timeline.h"
#include "video_menu.h"

// The game's object: whether what it lists is there, whether it goes to another kind, its fades, the
// film, whether it leaves, the song, then the page and the place on it, the kind and the step it is at.
enum { AT_OPEN = 1598, AT_CHANGES = 1601, AT_ON_ICONS = 1602, AT_FADES_OUT = 1608, AT_DARK_TAKES = 1672, AT_LEAVES = 1610, AT_FILM = 1611, AT_PLAYS = 1613, AT_QUIETENS = 1615, AT_GOES = 1618, AT_GOES_IN = 1718, AT_PAGE = 1684, AT_PLACE = 1690, AT_LIT = 1692, AT_KIND = 1704, AT_STEP = 1706 };
enum { A_PAGE = 12, UNLOCKED = 0x807a9904, IS_NEW = 1 };
enum { PAD_PRESSED = 8, PRESSED_A = 1, PRESSED_B = 2, PRESSED_L = 0x8000, PRESSED_R = 0x10000 };
// What is open is in the small data, for each kind; and the steps at which it is, past those of opening.
static const int open_at[GALLERY_KINDS] = {-5356, -5338, -5348, -5332}, first_step[GALLERY_KINDS] = {5, 5, 99, 5}, last_step[GALLERY_KINDS] = {5, 6, 99, 5};

enum { LIST, OPENED };
typedef struct {
  int language, view, kind, chosen, count, whole, plays, dark, pointed, pointed_tab, found[GALLERY_KINDS];
  uint8_t open[GALLERY_MOST], fresh[GALLERY_MOST];
} Look;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Look look;
static _Atomic uint64_t alive_at, hides_until;
static atomic_int over_mouse, sliding;  // Which row is at the top, in hundredths, for the mouse.
static int chosen_of[GALLERY_KINDS];
static const uint64_t ALIVE_NS = 200000000ull;

typedef struct { float x, y, w, h; } Box;
enum { TABS_TOP = 148, TAB_HIGH = 54, TOP = 224, HIGH = 690, EDGE_WIDE = 36, GAP = 24, INSIDE = 16, KEYS_TOP = 950, ROW_HIGH = 52, ROW_STEP = 57 };
static float picture_wide = 1024 * 16 / 9.0f;
static int is_broad(void) { return picture_wide > 1550; }
static Box side_box(void) { const float w = is_broad() ? 520 : 400; return (Box){picture_wide - EDGE_WIDE - w, TOP, w, HIGH}; }
static Box list_box(void) { return (Box){EDGE_WIDE, TOP, picture_wide - 2 * EDGE_WIDE - GAP - side_box().w, HIGH}; }
static Box tab_box(int i) {
  // The last one's name is the longest.
  const float from = 116, gap = 12, last = 1.4f, w = (picture_wide - 2 * from - (GALLERY_KINDS - 1) * gap) / (GALLERY_KINDS - 1 + last);
  return (Box){from + (float)i * (w + gap), TABS_TOP, i == GALLERY_KINDS - 1 ? w * last : w, TAB_HIGH};
}
// How the things of a kind are laid out: pictures side by side, or rows.
typedef struct { int across; float w, h, picture, step_x, step_y, shown; } Grid;
static Grid grid_of(int kind) {
  const Box b = list_box();
  Grid g = {.across = 1, .w = b.w - 2 * INSIDE - 22, .h = ROW_HIGH, .step_y = ROW_STEP};
  if (kind == GALLERY_ART || kind == GALLERY_VIDEOS) {
    const float gap = 14, room = g.w;
    g.across = (is_broad() ? 5 : 4) - (kind == GALLERY_VIDEOS);
    g.w = (room - gap * (float)(g.across - 1)) / (float)g.across;
    g.picture = (g.w - 12) * (kind == GALLERY_ART ? 424.0f / 602 : 51.0f / 128), g.h = g.picture + 44;
    g.step_y = g.h + gap;
  }
  g.step_x = g.w + 14, g.shown = (HIGH - 2 * INSIDE + g.step_y - g.h) / g.step_y;
  return g;
}
static Box item_box(const Grid *g, int i, float top) {
  const Box b = list_box();
  return (Box){b.x + INSIDE + (float)(i % g->across) * g->step_x, b.y + INSIDE + ((float)(i / g->across) - top) * g->step_y, g->w, g->h};
}
static float top_row(const Grid *g, int chosen, int count, float top) {  // The least it has to slide for what is chosen to be seen, with some around it.
  const float row = (float)(chosen / g->across), rows = (float)((count + g->across - 1) / g->across), around = g->across > 1 ? 0.35f : 1;
  if (row - around < top) top = row - around;
  if (row + 1 + around > top + g->shown) top = row + 1 + around - g->shown;
  if (top > rows - g->shown) top = rows - g->shown;
  return top < 0 ? 0 : top;
}
// What the mouse can press in what is open: the one before, the next, and the song.
static Box song_box(void) { const float w = fminf(picture_wide - 260, 1040); return (Box){(picture_wide - w) / 2, 610, w, 250}; }
static Box arrow_box(int right) { return (Box){right ? picture_wide - 100 : 28, 470, 72, 100}; }
static Box play_box(void) { const Box b = song_box(); return (Box){b.x + b.w - 176, b.y + 57, 136, 136}; }
static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

// ---- The game's thread. ----

static uint64_t before;
static void lost(void) { atomic_store(&alive_at, 0), atomic_store(&hides_until, 0), before = 0; }
STATE_KEEP(gallery_screen) { state_after_load(lost); }

static uint32_t unlocked_at(int kind) { static const uint32_t from[GALLERY_KINDS] = {0, 528, 384, 720}; return UNLOCKED + from[kind]; }
static int count_of(int kind) { return gallery_from[kind + 1] - gallery_from[kind]; }

int gallery_screen_frame(uint32_t gallery, uint32_t pad, uint32_t small_data) {
  static uint32_t held, waits;
  static uint64_t repeat_at, chosen_at, waits_until;
  static float last_x, last_y, top;
  static int whole, item_was, listed, regrets;  // The last when what is to be opened was taken back, and the game may open it yet.
  if (!video_settings_modern() || !host(gallery) || !pad || !host(pad)) return 0;
  const uint64_t time = host_nanoseconds();
  const int fresh = time - before > 1000000000ull;
  before = time;
  const int film = rd8(gallery + AT_FILM), leaves = rd8(gallery + AT_LEAVES) || rd8(gallery + AT_GOES), step = (int16_t)rd16(gallery + AT_STEP), theirs = (int16_t)rd16(gallery + AT_KIND);
  if (theirs < 0 || theirs >= GALLERY_KINDS) return 0;
  if (film) { atomic_store(&alive_at, 0), atomic_store(&hides_until, 0), waits = 0; held = ~0u; return 0; }
  atomic_store(&hides_until, time + ALIVE_NS);
  Look now = look;
  now.dark = leaves || (rd8(gallery + AT_FADES_OUT) && theirs == GALLERY_VIDEOS);
  if (leaves) {  // Mine stays, in the dark, until the game's has gone.
    // Its own way to the dark takes a second, and only then does it start to load the map.
    float takes;
    const uint32_t was_taking = rd32(gallery + AT_DARK_TAKES), quick = 0x3e4ccccd;  // 0.2 seconds.
    memcpy(&takes, &was_taking, sizeof takes);
    if (takes > 0.2f && takes < 10) wr32(gallery + AT_DARK_TAKES, quick);
    // And it counts 60 frames besides, however dark it is by then.
    if (rd8(gallery + AT_GOES) && (int16_t)rd16(gallery + AT_GOES_IN) > 2) wr16(gallery + AT_GOES_IN, 2);
    pthread_mutex_lock(&lock);
    look = now;
    pthread_mutex_unlock(&lock);
    atomic_store(&alive_at, time), waits = 0;
    return 0;
  }
  if (fresh) {
    now.kind = theirs, held = ~0u, waits = 0, whole = 0, chosen_at = 0, regrets = 0;
    const int at = ((int16_t)rd16(gallery + AT_PAGE) - gallery_from[theirs] / A_PAGE) * A_PAGE + (int16_t)rd16(gallery + AT_PLACE);
    if (at > 0 && at < count_of(theirs)) chosen_of[theirs] = at;
  }
  const int was_kind = now.kind;
  int does = 0;
  PlayerState player;
  input_snapshot(0, &player);
  if (player.sticks[0] < -0.6f) player.buttons |= BUTTON_LEFT;
  if (player.sticks[0] > 0.6f) player.buttons |= BUTTON_RIGHT;
  if (player.sticks[1] < -0.6f) player.buttons |= BUTTON_DOWN;
  if (player.sticks[1] > 0.6f) player.buttons |= BUTTON_UP;
  const uint32_t ways = BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT, game = rd32(pad + PAD_PRESSED);
  uint32_t pressed = player.buttons & ~held, give = game & ~(uint32_t)(PRESSED_A | PRESSED_B | PRESSED_L | PRESSED_R | 0xf0);
  held = player.buttons;
  const uint32_t newly = pressed;
  if (pressed & ways) repeat_at = time + 330000000ull;
  else if ((player.buttons & ways) && time > repeat_at) pressed |= player.buttons & ways, repeat_at = time + 80000000ull;
  float x, y;
  const int there = mouse_pointer_at(&x, &y);
  atomic_store(&over_mouse, mouse_pointer_shown());
  const int moved = there && !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f), click = there && (pressed & BUTTON_A);
  if (there) last_x = x, last_y = y, x *= picture_wide / 640, y *= 1024 / 480.0f;
  const int accepts = game & PRESSED_A && !there, back = (game & PRESSED_B) != 0;
  now.pointed = now.pointed_tab = -1;

  // A song dies away for over a second before the game leaves it.
  if (step == 0 || step > last_step[theirs] || (theirs == GALLERY_MUSIC && step == last_step[theirs] && rd8(gallery + AT_QUIETENS))) {  // Its list, or going back to it, which isn't waited for.
    // What is to be opened is shown already while the game finishes with the one before; B takes that back.
    const int opening = now.view == OPENED && listed && waits == PRESSED_A;
    if (opening) pressed = 0;
    if (!listed) regrets = 0;
    listed = 1;
    now.view = LIST, now.whole = whole = 0, now.plays = 0;
    int to = now.kind;
    for (int i = 0; there && i < GALLERY_KINDS; i++) if (inside(tab_box(i), x, y)) now.pointed_tab = i;
    if (click && now.pointed_tab >= 0) to = now.pointed_tab;
    if (pressed & BUTTON_CLASSIC_L) to = (to + GALLERY_KINDS - 1) % GALLERY_KINDS;
    if (pressed & BUTTON_CLASSIC_R) to = (to + 1) % GALLERY_KINDS;
    if (to != now.kind) now.kind = to, waits = 0, does = GALLERY_MOVES;
    const int count = count_of(now.kind), was = chosen_of[now.kind];
    const Grid g = grid_of(now.kind);
    int at = was;
    if (to != was_kind) top = top_row(&g, at, count, 0);
    if (pressed & BUTTON_LEFT) at -= g.across > 1 ? 1 : 10;
    if (pressed & BUTTON_RIGHT) at += g.across > 1 ? 1 : 10;
    if (pressed & BUTTON_UP) at = at - g.across >= 0 ? at - g.across : g.across == 1 && newly & BUTTON_UP ? count - 1 : at;
    if (pressed & BUTTON_DOWN) at = at + g.across < count ? at + g.across : at / g.across < (count - 1) / g.across ? count - 1 : g.across == 1 && newly & BUTTON_DOWN ? 0 : at;
    at = at < 0 ? 0 : at >= count ? count - 1 : at;
    const float drawn_top = (float)atomic_load(&sliding) / 100;
    int on = -1;
    if (there && inside(list_box(), x, y)) for (int i = 0; i < count; i++) {
      const Box b = item_box(&g, i, drawn_top);
      if (inside(b, x, y)) on = i;
    }
    now.pointed = on;
    // One that is only seen in part isn't chosen by passing over it, or the list would run.
    if (on >= 0 && (click || (moved && (float)(on / g.across) >= drawn_top - 0.02f && (float)(on / g.across + 1) <= drawn_top + g.shown + 0.02f))) at = on;
    if (at != was) chosen_of[now.kind] = at, chosen_at = time, waits = 0, does = GALLERY_MOVES;
    if (!opening && (accepts || (click && on >= 0)) && rd32(unlocked_at(now.kind) + 4 * (uint32_t)at)) waits = PRESSED_A, waits_until = time + 6000000000ull, regrets = 0;
    if (back && opening) waits = 0, regrets = 1;
    else if (back) waits = PRESSED_B, waits_until = time + 6000000000ull;
    if (waits && time > waits_until) waits = 0;
    // The game goes where this one is as soon as it can, and then does what it was asked.
    const int ready = step == 0 && rd8(gallery + AT_OPEN) && !rd8(gallery + AT_CHANGES) && !rd8(gallery + AT_FADES_OUT);
    if (ready && theirs != now.kind && waits != PRESSED_B) does |= (now.kind + 1) * GALLERY_KIND;
    else if (ready) {
      const int mine = chosen_of[theirs];
      wr16(gallery + AT_PAGE, (uint32_t)(gallery_from[theirs] / A_PAGE + mine / A_PAGE)), wr16(gallery + AT_PLACE, (uint32_t)(mine % A_PAGE)), wr16(gallery + AT_LIT, (uint32_t)(mine % A_PAGE));
      wr8(gallery + AT_ON_ICONS, 0);
      give |= waits;
    }
    if (waits == PRESSED_A && now.kind != GALLERY_VIDEOS) now.view = OPENED;
  } else {
    if (listed) held |= pressed, pressed = 0, waits = regrets ? PRESSED_B : 0, waits_until = time + 2000000000ull, listed = 0;
    if (regrets && time > waits_until) regrets = 0;
    now.view = regrets ? LIST : OPENED, now.kind = theirs;
    const int opened = step >= first_step[theirs], item = (int16_t)rd16(small_data + (uint32_t)open_at[theirs]);
    if (opened && item >= 0 && item < count_of(theirs) && item != chosen_of[theirs]) chosen_of[theirs] = item, chosen_at = time;
    now.plays = theirs == GALLERY_MUSIC && rd8(gallery + AT_PLAYS);
    // The game doesn't listen while it goes to another, so what is asked for then is kept for a moment.
    uint32_t asks = 0;
    if (pressed & (BUTTON_LEFT | BUTTON_CLASSIC_L) || (click && inside(arrow_box(0), x, y))) asks = PRESSED_L;
    if (pressed & (BUTTON_RIGHT | BUTTON_CLASSIC_R) || (click && inside(arrow_box(1), x, y))) asks = PRESSED_R;
    if (accepts || (click && theirs == GALLERY_MUSIC && inside(play_box(), x, y))) give |= PRESSED_A;
    if (theirs == GALLERY_ART && pressed & BUTTON_A && !(click && (inside(arrow_box(0), x, y) || inside(arrow_box(1), x, y)))) whole = !whole;
    if (back) { if (whole) whole = 0; else asks = PRESSED_B; }
    if (regrets) asks = 0, whole = 0, give &= ~(uint32_t)PRESSED_A;
    if (item != item_was || time > waits_until || now.found[theirs] < 2 * (waits != PRESSED_B)) waits = waits == PRESSED_B && time < waits_until ? waits : 0;
    if (asks) waits = asks, waits_until = time + 1000000000ull;
    item_was = item, give |= waits;
    now.whole = whole;
  }
  if (give != game) wr32(pad + PAD_PRESSED, give);

  now.language = options_menu_language(), now.count = count_of(now.kind), now.chosen = chosen_of[now.kind];
  for (int kind = 0; kind < GALLERY_KINDS; kind++) {
    now.found[kind] = 0;
    for (int i = 0; i < count_of(kind); i++) {
      const uint32_t is = rd32(unlocked_at(kind) + 4 * (uint32_t)i);
      now.found[kind] += is != 0;
      if (kind == now.kind) now.open[i] = is != 0, now.fresh[i] = is == IS_NEW || (now.kind == was_kind && !fresh && now.fresh[i] && !(now.view == OPENED && i == now.chosen));
    }
  }
  gallery_files_load(now.language, now.kind, now.chosen, now.view == OPENED || time - chosen_at > 140000000ull, now.open);
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
  atomic_store(&alive_at, time);
  return does;
}

int gallery_screen_covers(void) { return host_nanoseconds() < atomic_load(&hides_until); }
int gallery_screen_mouse(void) { return gallery_screen_covers() && atomic_load(&over_mouse); }

// ---- The drawing, on the picture's thread. ----

typedef enum { SAY_GALLERY, SAY_NEW, SAY_WHERE, SAY_LOCKED, SAY_SEE, SAY_LISTEN, SAY_WATCH, SAY_READ, SAY_STOP, SAY_OTHERS, SAY_WHOLE, SAY_PLAYING, SAY_STOPPED, SAYS } Say;
static const char *const said[SAYS][6] = {
  [SAY_GALLERY] = {"GALLERY", "GALLERY", "GALERIE", "GALERIE", "GALLERIA", "GALERÍA"},
  [SAY_NEW] = {"NEW", "NEW", "NOUVEAU", "NEU", "NUOVO", "NUEVO"},
  [SAY_WHERE] = {"入手場所", "WHERE TO FIND IT", "OÙ LE TROUVER", "FUNDORT", "DOVE TROVARLO", "DÓNDE ENCONTRARLO"},
  [SAY_LOCKED] = {"未入手", "Not found yet", "Pas encore trouvé", "Noch nicht gefunden", "Non ancora trovato", "Sin encontrar"},
  [SAY_SEE] = {"見る", "View", "Voir", "Ansehen", "Guarda", "Ver"},
  [SAY_LISTEN] = {"再生", "Listen", "Écouter", "Anhören", "Ascolta", "Escuchar"},
  [SAY_WATCH] = {"再生", "Play", "Regarder", "Abspielen", "Riproduci", "Reproducir"},
  [SAY_READ] = {"読む", "Read", "Lire", "Lesen", "Leggi", "Leer"},
  [SAY_STOP] = {"停止", "Stop", "Arrêter", "Stoppen", "Ferma", "Parar"},
  [SAY_OTHERS] = {"前 / 次", "Previous / Next", "Précédent / Suivant", "Zurück / Weiter", "Precedente / Successivo", "Anterior / Siguiente"},
  [SAY_WHOLE] = {"全画面", "Full screen", "Plein écran", "Vollbild", "Schermo intero", "Pantalla completa"},
  [SAY_PLAYING] = {"再生中", "NOW PLAYING", "EN COURS DE LECTURE", "WIRD ABGESPIELT", "IN RIPRODUZIONE", "REPRODUCIENDO"},
  [SAY_STOPPED] = {"停止中", "STOPPED", "ARRÊTÉ", "GESTOPPT", "FERMO", "DETENIDO"},
};
static const MapWord kind_words[GALLERY_KINDS] = {MAP_ART, MAP_MUSIC, MAP_VIDEOS, MAP_DOCUMENTS};

enum { POOL = 48 };  // More than are ever seen at once, so each has its own.
enum { BACK, BASE, ABOVE, BELOW, TITLE, GLEAM, PANE_LIST, PANE_SIDE, TABS, KEY_ICONS = TABS + GALLERY_KINDS * 2, DARK = KEY_ICONS + 2, BRIGHT = DARK + POOL, SIDE = BRIGHT + POOL, KEYS, WINDOW, ART_WORDS, SONG, PLAY, DOCUMENT = PLAY + 2, ARROWS, SPRITES = ARROWS + 2 };
enum { TITLE_WIDE = 760 };
static MenuSprite sprites[SPRITES];
static float scale;
static Look drawn;
static struct { uint64_t opened_at, closed_at, last, chosen_at, kind_at, view_at, whole_at; float top, whole, dark, grown[GALLERY_MOST]; int view_was; } move;

#define WHITE UI_RGBA(0xff, 0xff, 0xff, 0xff)
#define NAVY UI_RGBA(0x0c, 0x28, 0x90, 0xff)
#define PALE UI_RGBA(0xb4, 0xdc, 0xff, 0xff)
#define EDGE UI_RGBA(0x04, 0x14, 0x48, 0xff)
#define GOLD UI_RGBA(0xff, 0xdc, 0x6c, 0xff)
#define SKY UI_RGBA(0x7c, 0xdc, 0xff, 0xff)

static uint32_t same(uint32_t color) { return color; }
static UiCanvas *renew(int which, uint64_t key, float w, float h) { return menu_sprite_renew(&sprites[which], key * 8 + (uint64_t)drawn.language, w, h, scale); }
static void lay(UiCanvas *to, int which, float x, float y, float size, float alpha, float light) { menu_sprite_lay(to, &sprites[which], x, y, scale, size, alpha, light); }
static float words(UiCanvas *c, float x, float y, const char *text, float size, float most, int align, uint32_t color, uint32_t outline) {
  return menu_words(c, x, y, text, size, most, align, color, outline, outline ? size * 0.075f : 0, drawn.language == WORDS_JAPANESE);
}
static const char *say(Say what) { return said[what][drawn.language]; }
static uint64_t key_of(const int *data, int count) { return menu_hash(data, (size_t)count * sizeof *data, 0xcbf29ce484222325ull); }
static int buttons_now(void) { return pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now()); }
static int number_of(int item) { return (int)gallery_files_number(drawn.kind, item); }

static void paint_pane(UiCanvas *c, float w, float h) {
  ui_fill_box(c, 1, 1, w - 2, h - 2, 16, UI_RGBA(0x0c, 0x3c, 0x9c, 0xd0), UI_RGBA(0x03, 0x12, 0x46, 0xec));
  for (int i = 0; i < 9; i++) ui_line_box(c, 4 + (float)i * 2, 4 + (float)i * 2, w - 8 - (float)i * 4, h - 8 - (float)i * 4, 13, 2.2f, UI_RGBA(0x1c, 0x84, 0xff, (uint32_t)(0x80 * (1 - i / 9.0f) * (1 - i / 9.0f))));
  ui_line_box(c, 1, 1, w - 2, h - 2, 16, 3, UI_RGBA(0x84, 0xd8, 0xff, 0xff));
}
// Puts one that is as large as what it is put on and hides all behind it.
static void cover(UiCanvas *c, const MenuSprite *sprite) {
  const UiCanvas *from = &sprite->canvas;
  if (from->pixels && from->width == c->width && from->height == c->height) memcpy(c->pixels, from->pixels, (size_t)c->width * (size_t)c->height * 4);
}
// The same with its light around it, and what is drawn next starts at its corner.
enum { AROUND = 16 };
static UiCanvas paint_window(UiCanvas *c, float w, float h) {
  UiCanvas inner = *c;
  const int by = (int)lrintf(AROUND * scale);
  UiCanvas *empty = renew(WINDOW, 1, w + 2 * AROUND, h + 2 * AROUND);
  inner.pixels += ((size_t)by * (size_t)c->width + (size_t)by) * 4, inner.height -= 2 * by;
  if (empty) {
    UiCanvas middle = *empty;
    menu_glow(empty, AROUND, AROUND, w, h, 16, 0.55f);
    middle.pixels += ((size_t)by * (size_t)empty->width + (size_t)by) * 4, middle.height -= 2 * by;
    paint_pane(&middle, w, h);
  }
  cover(c, &sprites[WINDOW]);
  return inner;
}
static void paint_lock(UiCanvas *c, float x, float y, float r, uint32_t color) {
  ui_line_box(c, x - r * 0.5f, y - r, r, r * 1.3f, r * 0.5f, r * 0.2f, color);
  ui_fill_box(c, x - r * 0.78f, y - r * 0.12f, r * 1.56f, r * 1.12f, r * 0.2f, color, color);
  ui_fill_box(c, x - r * 0.13f, y + r * 0.2f, r * 0.26f, r * 0.46f, r * 0.13f, EDGE, EDGE);
}
static float paint_new(UiCanvas *c, float right, float y, float size) {
  UiTextStyle style = {.size = size, .bold = 1, .japanese = drawn.language == WORDS_JAPANESE};
  const float w = ui_text_width(say(SAY_NEW), &style) + size * 0.9f, h = size * 1.35f;
  ui_fill_box(c, right - w, y - h / 2, w, h, h * 0.3f, UI_RGBA(0xff, 0x8c, 0x3c, 0xff), UI_RGBA(0xe4, 0x34, 0x1c, 0xff)), ui_line_box(c, right - w, y - h / 2, w, h, h * 0.3f, 2, WHITE);
  words(c, right - w / 2, y, say(SAY_NEW), size, 0, UI_ALIGN_CENTER, WHITE, 0);
  return w;
}
static void paint_picture(UiCanvas *c, const GalleryPicture *picture, float x, float y, float w, float h) {
  ui_fill_box(c, x, y, w, h, 3, UI_RGBA(0x02, 0x08, 0x20, 0xff), UI_RGBA(0x02, 0x08, 0x20, 0xff));
  if (picture) ui_picture_fitted(c, picture->rgba, picture->w, picture->h, x, y, w, h);
}

static void draw_tab(int i, int on, Box b) {
  const int about[] = {i, on, drawn.found[i]}, all = count_of(i);
  UiCanvas *c = renew(TABS + i * 2 + on, key_of(about, 3), b.w, b.h);
  if (!c) return;
  char text[16];
  menu_plate(c, 1, 1, b.w - 2, b.h - 2, 12, on);
  if (on) ui_fill_box(c, 9, 7, 52, b.h - 14, 8, UI_RGBA(0x1c, 0x5c, 0xdc, 0xff), UI_RGBA(0x0c, 0x2c, 0x98, 0xff));
  map_art_extra(c, i, 35, b.h / 2, 17);
  snprintf(text, sizeof text, "%d/%d", drawn.found[i], all);
  const float wide = words(c, b.w - 16, b.h / 2 + 1, text, 24, 0, UI_ALIGN_RIGHT, on ? UI_RGBA(0x1c, 0x4c, 0xdc, 0xff) : drawn.found[i] == all ? GOLD : PALE, 0);
  words(c, 72, b.h / 2 + 1, map_words[kind_words[i]][drawn.language], 30, b.w - 72 - 28 - wide, UI_ALIGN_LEFT, on ? NAVY : WHITE, on ? 0 : EDGE);
}

static void draw_item(int i, int bright, const Grid *g) {
  const int about[] = {drawn.kind, i, bright, drawn.open[i], drawn.fresh[i], number_of(i)};
  UiCanvas *c = renew((bright ? BRIGHT : DARK) + i % POOL, key_of(about, 6), g->w, g->h);
  if (!c) return;
  const uint32_t ink = bright ? NAVY : drawn.open[i] ? WHITE : UI_RGBA(0x7c, 0x9c, 0xd4, 0xff), outline = bright ? 0 : EDGE;
  char text[16];
  menu_plate(c, 1, 1, g->w - 2, g->h - 2, 9, bright);
  if (g->picture > 0) {
    const float w = g->w - 12;
    paint_picture(c, drawn.open[i] ? gallery_picture(drawn.kind, i, 0) : 0, 6, 6, w, g->picture);
    if (!drawn.open[i]) paint_lock(c, g->w / 2, 6 + g->picture / 2, 24, UI_RGBA(0x4c, 0x74, 0xc4, 0xff));
    else if (drawn.kind == GALLERY_VIDEOS) {
      const float x = 28, y = 6 + g->picture - 22;
      const UiPoint p[] = {{x - 5, y - 8}, {x + 9, y}, {x - 5, y + 8}};
      ui_fill_box(c, x - 16, y - 16, 32, 32, 16, UI_RGBA(0x04, 0x18, 0x5c, 0xd0), UI_RGBA(0x04, 0x18, 0x5c, 0xd0)), ui_line_box(c, x - 16, y - 16, 32, 32, 16, 2, WHITE), ui_fill_shape(c, p, 3, 1, WHITE, WHITE);
    }
    ui_line_box(c, 5, 5, w + 2, g->picture + 2, 4, 2, bright ? WHITE : UI_RGBA(0x5c, 0xa0, 0xec, 0xff));
    if (drawn.fresh[i]) paint_new(c, g->w - 12, 24, 19);
    // The game's own Japanese titles are pictures, too long to be read as small as this.
    if (drawn.open[i] && !(drawn.kind == GALLERY_ART && drawn.language == WORDS_JAPANESE)) gallery_line(c, drawn.kind, i, GALLERY_NAME, g->w / 2, g->h - 20, 22, g->w - 22, UI_ALIGN_CENTER, ink, outline);
    else snprintf(text, sizeof text, "%03d", i + 1), words(c, g->w / 2, g->h - 20, text, 22, 0, UI_ALIGN_CENTER, ink, outline);
    return;
  }
  const float y = g->h / 2;
  snprintf(text, sizeof text, "%02d", i + 1);
  words(c, 38, y + 1, text, 25, 0, UI_ALIGN_CENTER, bright ? NAVY : PALE, 0);
  if (drawn.open[i]) map_art_extra(c, drawn.kind, 88, y, 15); else paint_lock(c, 88, y, 14, UI_RGBA(0x5c, 0x88, 0xd4, 0xff));
  float right = g->w - 18;
  if (drawn.fresh[i]) right -= paint_new(c, right, y, 20) + 12;
  if (!drawn.open[i]) { words(c, 122, y + 1, map_words[MAP_LOCKED][drawn.language], 27, right - 122, UI_ALIGN_LEFT, ink, outline); return; }
  if (drawn.kind == GALLERY_MUSIC && drawn.language != WORDS_JAPANESE) right -= gallery_line(c, drawn.kind, i, GALLERY_ABOUT, right, y + 1, 21, g->w * 0.3f, UI_ALIGN_RIGHT, bright ? UI_RGBA(0x1c, 0x4c, 0xdc, 0xff) : PALE, 0) + 20;
  gallery_line(c, drawn.kind, i, GALLERY_NAME, 122, y + 1, 27, right - 122, UI_ALIGN_LEFT, ink, outline);
}

// What is chosen, larger, with what the game says of it.
static void draw_side(Box b) {
  const int i = drawn.chosen, open = drawn.open[i], about[] = {drawn.kind, i, open, drawn.fresh[i], number_of(i)};
  UiCanvas *c = renew(SIDE, key_of(about, 5), b.w, b.h);
  if (!c) return;
  const float m = 20, w = b.w - 2 * m, h = drawn.kind == GALLERY_ART ? w * 424 / 602 : drawn.kind == GALLERY_VIDEOS ? w * 51 / 128 : drawn.kind == GALLERY_DOCUMENTS ? w * 128 / 228 : w * 9 / 16;
  float y = m;
  paint_picture(c, open ? gallery_picture(drawn.kind, i, 1) : 0, m, y, w, h);
  if (!open) paint_lock(c, b.w / 2, y + h / 2, 56, UI_RGBA(0x4c, 0x74, 0xc4, 0xff));
  ui_line_box(c, m - 2, y - 2, w + 4, h + 4, 5, 3, UI_RGBA(0xb4, 0xe8, 0xff, 0xff));
  y += h + 34;
  float right = b.w - m;
  if (drawn.fresh[i]) right -= paint_new(c, right, y, 23) + 12;
  if (open) gallery_line(c, drawn.kind, i, GALLERY_NUMBER, m, y, 26, right - m, UI_ALIGN_LEFT, SKY, 0);
  else {
    char text[80];
    snprintf(text, sizeof text, "%s %d", map_words[kind_words[drawn.kind]][drawn.language], i + 1);
    words(c, m, y, text, 26, right - m, UI_ALIGN_LEFT, SKY, 0);
  }
  y += 24;
  ui_line(c, m, y, b.w - m, y, 2.4f, UI_RGBA(0x4c, 0x9c, 0xec, 0xff));
  y += 14;
  if (open) {
    y = gallery_paragraph(c, drawn.kind, i, GALLERY_NAME, m, y, w, 90, 34, UI_ALIGN_LEFT, WHITE) + 12;
    gallery_paragraph(c, drawn.kind, i, GALLERY_ABOUT, m, y, w, b.h - y - m, 26, UI_ALIGN_LEFT, PALE);
  } else {
    words(c, m, y + 22, say(SAY_LOCKED), 34, w, UI_ALIGN_LEFT, UI_RGBA(0xff, 0xc4, 0x7c, 0xff), EDGE);
    if (gallery_has(drawn.kind, i, GALLERY_WHERE)) words(c, m, y + 74, say(SAY_WHERE), 22, w, UI_ALIGN_LEFT, SKY, 0), gallery_paragraph(c, drawn.kind, i, GALLERY_WHERE, m, y + 90, w, b.h - y - 90 - m, 29, UI_ALIGN_LEFT, WHITE);
  }
}

// The buttons at the bottom, and what each does.
static float key(UiCanvas *c, float x, int button, int second, const char *text) {
  x += pad_icons_draw(c, button, x, 26, 40) + 8;
  if (second >= 0) x += pad_icons_draw(c, second, x, 26, 40) + 8;
  return x + 4 + words(c, x + 4, 27, text, 29, 330, UI_ALIGN_LEFT, WHITE, EDGE) + 40;
}
static void draw_keys(UiCanvas *to, float y, float shown) {
  static const Say does[GALLERY_KINDS] = {SAY_SEE, SAY_LISTEN, SAY_WATCH, SAY_READ};
  const int open = drawn.open[drawn.chosen], about[] = {buttons_now(), drawn.view, drawn.kind, open, drawn.plays};
  UiCanvas *c = renew(KEYS, key_of(about, 5), 1280, 52);
  if (c) {
    float x = 4;
    if (drawn.view == LIST) { if (open) x = key(c, x, PAD_MENU_ACCEPT, -1, say(does[drawn.kind])); }
    else {
      if (drawn.kind == GALLERY_MUSIC) x = key(c, x, PAD_MENU_ACCEPT, -1, say(drawn.plays ? SAY_STOP : SAY_LISTEN));
      if (drawn.kind == GALLERY_ART) x = key(c, x, PAD_MENU_ACCEPT, -1, say(SAY_WHOLE));
      x = key(c, x, PAD_MENU_PREVIOUS, PAD_MENU_NEXT, say(SAY_OTHERS));
    }
    x = key(c, x, PAD_MENU_BACK, -1, map_words[MAP_NOT_NOW][drawn.language]);
    sprites[KEYS].w = x - 36;  // How much of it is used, to have it in the middle.
  }
  lay(to, KEYS, (picture_wide - sprites[KEYS].w) / 2, y, 1, shown, 0);
}

static float toward(float from, float to, float seconds, float quick) { return from + (to - from) * (1 - expf(-seconds * quick)); }
static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }
static const float CLOSING = 0.18f;

int gallery_screen_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  static unsigned serial;
  if (now - atomic_load(&alive_at) >= ALIVE_NS) {
    if (there_before) there_before = 0, move.closed_at = drawn.dark ? 0 : atomic_load(&alive_at) + ALIVE_NS;
    if (!move.closed_at || since(now, move.closed_at) > CLOSING) { move.closed_at = 0; return 0; }
    *number = ++serial;
    return 1;
  }
  pthread_mutex_lock(&lock);
  const Look latest = look;
  pthread_mutex_unlock(&lock);
  if (!there_before) memset(&move, 0, sizeof move), move.opened_at = move.last = now, move.top = -1, move.dark = 1;
  else {
    if (latest.kind != drawn.kind) move.kind_at = move.chosen_at = now, move.top = -1, memset(move.grown, 0, sizeof move.grown);
    if (latest.chosen != drawn.chosen) move.chosen_at = now;
    if (latest.whole != drawn.whole) move.whole_at = now;
    if (latest.view != drawn.view) move.view_at = now, move.view_was = drawn.view;
  }
  there_before = 1, drawn = latest;
  *number = ++serial;  // Something always moves on it.
  return 1;
}

// Behind it all, the night with the great wheel's rings.
static void paint_back(UiCanvas *c) {
  const float mx = picture_wide / 2, my = 560;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = ((float)px + 0.5f) / scale - mx, y = ((float)py + 0.5f) / scale - my, r = sqrtf(x * x + y * y), glow = expf(-r * r / 520000);
    float light = 0;
    static const float rings[][2] = {{300, 2}, {318, 1}, {470, 3}, {640, 1.5f}, {660, 5}, {860, 2}};
    for (int i = 0; i < 6; i++) light += clamp01(1 + (rings[i][1] / 2 - fabsf(r - rings[i][0])) * scale) * 0.16f;
    if (r > 672 && r < 690) { const float turn = atan2f(y, x) * 690, notch = fabsf(fmodf(fabsf(turn), 24) - 12); light += clamp01((2 - notch) * scale) * 0.16f; }
    uint8_t *p = c->pixels + ((size_t)py * (size_t)c->width + (size_t)px) * 4;
    p[0] = (uint8_t)(2 + 8 * glow + 60 * light), p[1] = (uint8_t)(8 + 38 * glow + 150 * light), p[2] = (uint8_t)(30 + 92 * glow + 220 * fminf(light, 0.4f)), p[3] = 255;
  }
}

// A picture that fills much of the screen takes longer to work out than there is for a frame, so it
// is done in parts, one a frame, and the one before it is shown until it is whole.
typedef struct { MenuSprite shown, next; uint64_t shown_key, key; int done; } Large;
static Large behind, art;
static int enlarge(Large *l, uint64_t key, const GalleryPicture *picture, float w, float h, float x, float y, float wide, float high) {
  enum { PARTS = 8 };
  const float sizes[3] = {w, h, scale};
  key = menu_hash(sizes, sizeof sizes, key);
  if (l->shown_key == key) return 1;
  if (!picture) return 0;
  UiCanvas *c = &l->next.canvas;
  if (l->key != key) l->key = key, l->done = 0, l->next.w = w, l->next.h = h, ui_canvas_size(c, (int)ceilf(w * scale), (int)ceilf(h * scale)), c->scale = scale;
  if (!c->pixels) return 0;
  const int from = c->height * l->done / PARTS, to = c->height * (l->done + 1) / PARTS;
  UiCanvas part = *c;
  part.pixels += (size_t)from * (size_t)c->width * 4, part.height = to - from;
  ui_picture_fitted(&part, picture->rgba, picture->w, picture->h, x, y - (float)from / scale, wide, high);
  if (++l->done < PARTS) return 0;
  const MenuSprite whole = l->next;
  l->next = l->shown, l->shown = whole, l->shown_key = key, l->key = 0;
  return 1;
}
// What is behind a song or a document, as the game has it: over the whole screen.
static int enlarge_behind(void) {
  const int song = drawn.kind == GALLERY_MUSIC, about[] = {drawn.kind, song ? drawn.chosen : 0, 1};
  const float wide = fmaxf(picture_wide, 1024 * 16 / 9.0f);
  return enlarge(&behind, key_of(about, 3), song ? gallery_picture(GALLERY_MUSIC, drawn.chosen, 1) : gallery_backdrop(), picture_wide, 1024, (picture_wide - wide) / 2, (1024 - wide * 9 / 16) / 2 - 2, wide, wide * 9 / 16 + 4);
}
static void draw_behind(UiCanvas *c) {
  UiCanvas *q = renew(BACK, 1, picture_wide, 1024);
  if (q) paint_back(q);
  // While the next is worked out the one before stays, if it was seen here.
  if (enlarge_behind() || move.chosen_at > move.view_at) cover(c, &behind.shown); else cover(c, &sprites[BACK]);
}
// An illustration's place beside its words, and by itself.
static Box art_box(int whole) {
  const int broad = is_broad();
  const float wide = fminf(picture_wide, 1024 * 602 / 424.0f), beside = broad ? 440 : 0, room = picture_wide - 230 - beside, high = broad ? 880 : 760, w = fminf(room, high * 602 / 424), h = w * 424 / 602;
  if (whole) return (Box){(picture_wide - wide) / 2, (1024 - wide * 424 / 602) / 2, wide, wide * 424 / 602};
  return (Box){broad ? 115 + (room - w) / 2 : (picture_wide - w) / 2, broad ? 34 + (high - h) / 2 : 24, w, h};
}
static int enlarge_art(void) {
  const GalleryPicture *picture = gallery_picture(GALLERY_ART, drawn.chosen, 1);
  const int about[] = {drawn.chosen, picture ? picture->w : 0, drawn.whole};
  const Box b = art_box(drawn.whole);
  return enlarge(&art, key_of(about, 3), picture, b.w, b.h, 0, 0, b.w, b.h);
}

static void paint_pieces(const Box *list, const Box *side) {
  UiCanvas *q;
  if ((q = renew(BACK, 1, picture_wide, 1024)) != 0) paint_back(q);
  for (int i = 0; i < 2; i++) if ((q = renew(ABOVE + i, 1, picture_wide, MENU_ARC_HIGH)) != 0) menu_arc(q, picture_wide, i, same);
  if ((q = renew(TITLE, 1, TITLE_WIDE, MENU_TITLE_HIGH)) != 0) menu_title(q, say(SAY_GALLERY), same);
  if ((q = renew(GLEAM, 1, MENU_GLEAM_WIDE, MENU_GLEAM_HIGH)) != 0) menu_gleam(q, same);
  if ((q = renew(PANE_LIST, 1, list->w, list->h)) != 0) paint_pane(q, list->w, list->h);
  if ((q = renew(PANE_SIDE, 1, side->w, side->h)) != 0) paint_pane(q, side->w, side->h);
}
static void lay_pieces(UiCanvas *c, const Box *list, const Box *side, float in) {
  lay(c, ABOVE, 0, (in - 1) * 150, 1, in, 0), lay(c, BELOW, 0, 1024 - MENU_ARC_HIGH + (1 - in) * 120, 1, in, 0);
  lay(c, TITLE, (picture_wide - TITLE_WIDE) / 2, 8 + (in - 1) * 150, 1, in, 0);
  lay(c, PANE_LIST, list->x, list->y + (1 - in) * 60, 1, in, 0), lay(c, PANE_SIDE, side->x + (1 - in) * 200, side->y, 1, in, 0);
}

static void draw_list(UiCanvas *c, float seconds, uint64_t now, float opened, float out, float clock, float beat) {
  const float in = ease(opened / 0.25f) * out, low = (1 - in) * 60;
  const Box list = list_box(), side = side_box();
  const Grid g = grid_of(drawn.kind);
  UiCanvas *q;
  paint_pieces(&list, &side);
  if (in >= 0.999f) {  // Once all of it is in its place, what doesn't move is put together, and laid at once.
    if ((q = renew(BASE, 1, picture_wide, 1024)) != 0) cover(q, &sprites[BACK]), lay_pieces(q, &list, &side, 1);
    cover(c, &sprites[BASE]);
  } else if (out >= 1) cover(c, &sprites[BACK]), lay_pieces(c, &list, &side, in);
  else lay(c, BACK, 0, 0, 1, out, 0), lay_pieces(c, &list, &side, in);
  for (int i = 0; i < 4; i++) {
    const int below = i & 1;
    const float at = fmodf(clock / 6.283185307f * 2 + (float)(i / 2) * 0.5f + (float)below * 0.25f, 1), x = (below ? 1 - at : at) * (picture_wide + 260) - 130, edge = menu_arc_edge(x, picture_wide, below) - 2;
    lay(c, GLEAM, x - 130, below ? 1024 - edge - 12 : edge - 12, 1, in * sinf(at * 3.14159f), 0);
  }
  for (int i = 0; i < GALLERY_KINDS; i++) {
    const Box b = tab_box(i);
    const int on = i == drawn.kind;
    draw_tab(i, on, b);
    if (on) menu_glow(c, b.x, b.y - low, b.w, b.h, 12, in * (0.4f + 0.4f * beat));
    lay(c, TABS + i * 2 + on, b.x, b.y - low, 1, in, on ? 0.1f * beat : i == drawn.pointed_tab ? 0.2f : 0);
  }
  for (int i = 0; i < 2; i++) {
    if ((q = renew(KEY_ICONS + i, (uint64_t)(buttons_now() + 1), 72, TAB_HIGH)) != 0) pad_icons_draw(q, i ? PAD_MENU_NEXT : PAD_MENU_PREVIOUS, 4, TAB_HIGH / 2.0f, 36);
    lay(c, KEY_ICONS + i, i ? picture_wide - 108 : EDGE_WIDE, TABS_TOP - low, 1, in, 0);
  }

  const float goal = top_row(&g, drawn.chosen, drawn.count, move.top < 0 ? 0 : move.top);
  move.top = move.top < 0 ? goal : toward(move.top, goal, seconds, 16);
  if (fabsf(move.top - goal) < 0.003f) move.top = goal;
  atomic_store(&sliding, (int)lrintf(move.top * 100));
  UiCanvas part = *c;  // They slide under the panel's edges.
  const int from = (int)((list.y + 5 + low) * scale), to = (int)fminf((list.y + list.h - 5 + low) * scale, (float)c->height);
  const float newer = move.kind_at ? since(now, move.kind_at) : opened - 0.1f;
  if (to > from) {
    part.pixels += (size_t)from * c->width * 4, part.height = to - from;
    const float shift = (float)from / scale;
    for (int turn = 0; turn < 2; turn++) for (int i = 0; i < drawn.count; i++) {
      Box b = item_box(&g, i, move.top);
      const int on = i == drawn.chosen;
      b.y += low - shift;
      if (b.y < -b.h || b.y > (float)part.height / scale) { move.grown[i] = 0; continue; }
      if (on != turn) continue;
      const float come = ease((newer - 0.02f * ((float)(i / g.across) - move.top + (float)(i % g.across))) / 0.22f) * in;
      move.grown[i] = toward(move.grown[i], on ? 1 : 0, seconds, 18);
      const float grown = move.grown[i], size = g.picture > 0 ? 1 + 0.05f * grown : 1, x = b.x - b.w * (size - 1) / 2 + (1 - come) * 40, y = b.y - b.h * (size - 1) / 2;
      if (on) menu_glow(&part, x, y, b.w * size, b.h * size, 9, come * (0.5f + 0.5f * beat));
      if (grown < 0.98f) draw_item(i, 0, &g), lay(&part, DARK + i % POOL, x, y, size, come, i == drawn.pointed ? 0.15f : 0);
      if (grown > 0.02f) draw_item(i, 1, &g), lay(&part, BRIGHT + i % POOL, x, y, size, come * grown, 0.06f * beat);
    }
  }
  const float rows = (float)((drawn.count + g.across - 1) / g.across);
  if (rows > g.shown) {
    const float x = list.x + list.w - 25, high = list.h - 2 * INSIDE, bar = high * g.shown / rows, y = list.y + INSIDE + low + (high - bar) * move.top / (rows - g.shown);
    ui_fill_box(c, x, list.y + INSIDE + low, 10, high, 5, UI_RGBA(0x04, 0x18, 0x5c, (uint32_t)(0xe0 * in)), UI_RGBA(0x04, 0x18, 0x5c, (uint32_t)(0xe0 * in)));
    ui_fill_box(c, x + 1, y, 8, bar, 4, UI_RGBA(0xf0, 0xfa, 0xff, (uint32_t)(0xff * in)), UI_RGBA(0x5c, 0xbc, 0xff, (uint32_t)(0xff * in)));
  }
  const float shown = move.chosen_at ? ease(since(now, move.chosen_at) / 0.2f) : 1;
  draw_side(side), lay(c, SIDE, side.x + (1 - in) * 200 + (1 - shown) * 24, side.y, 1, in * (0.25f + 0.75f * shown), 0);
  // What it would open to is made ready beforehand.
  if (in >= 0.999f && since(now, move.chosen_at) > 0.25f) { if (drawn.kind == GALLERY_ART) enlarge_art(); else if (drawn.kind != GALLERY_VIDEOS) enlarge_behind(); }
  draw_keys(c, KEYS_TOP + (1 - in) * 80, in);
}

static void draw_arrows(UiCanvas *c, float clock, float shown) {
  for (int i = 0; i < 2; i++) {
    const Box b = arrow_box(i);
    const float at = 0.5f + 0.5f * sinf(clock * 3), x = b.x + b.w / 2 + (i ? 6 : -6) * at, y = b.y + b.h / 2, lean = i ? 13 : -13;
    const uint32_t dark = UI_RGBA(0x04, 0x14, 0x48, (uint32_t)(0xc0 * shown)), light = UI_RGBA(0xd8, 0xf4, 0xff, (uint32_t)(0xff * shown));
    for (int turn = 0; turn < 2; turn++) ui_line(c, x - lean, y - 30, x + lean, y, turn ? 8 : 15, turn ? light : dark), ui_line(c, x + lean, y, x - lean, y + 30, turn ? 8 : 15, turn ? light : dark);
  }
}

// An illustration, as large as fits: beside what is said of it, or by itself.
static void draw_art(UiCanvas *c, uint64_t now, float in, float seconds, float clock) {
  const int i = drawn.chosen;
  const size_t bytes = (size_t)c->width * (size_t)c->height * 4;
  for (size_t p = 0; p < bytes; p += 4) c->pixels[p] = 2, c->pixels[p + 1] = 5, c->pixels[p + 2] = 18, c->pixels[p + 3] = 255;
  move.whole = toward(move.whole, drawn.whole ? 1 : 0, seconds, 14);
  if (fabsf(move.whole - (float)drawn.whole) < 0.01f) move.whole = (float)drawn.whole;
  const int broad = is_broad(), ready = enlarge_art();
  const Box small = art_box(0), large = art_box(1);
  const float most = move.whole, beside = broad ? 440 : 0, y0 = small.y, h = small.h;
  const float x1 = small.x + (large.x - small.x) * most, y1 = small.y + (large.y - small.y) * most, w1 = small.w + (large.w - small.w) * most, h1 = w1 * 424 / 602;
  UiCanvas *q;
  const float turned = move.chosen_at > move.view_at ? ease(since(now, move.chosen_at) / 0.25f) : 1, shown = 1 - most;
  // Worked out at one size, and only laid at the others as it goes from one to the other.
  if (art.shown.w > 0 && (ready || move.chosen_at > move.view_at || move.whole_at > move.view_at)) menu_sprite_lay(c, &art.shown, x1, y1, scale, fabsf(w1 - art.shown.w) > 0.5f ? w1 / art.shown.w : 1, in * (0.2f + 0.8f * turned), 0);
  if (shown <= 0.01f) return;
  const uint32_t rim = UI_RGBA(0x5c, 0xb8, 0xff, (uint32_t)(0xff * in * shown));
  ui_line_box(c, x1 - 4, y1 - 4, w1 + 8, h1 + 8, 6, 4, rim);
  const Box b = broad ? (Box){picture_wide - 28 - 72 - 28 - beside + 36, y0, beside - 36, h} : (Box){130, y0 + h + 16, picture_wide - 260, KEYS_TOP - y0 - h - 26};
  const int words_about[] = {i, number_of(i)};
  if ((q = renew(ART_WORDS, key_of(words_about, 2), b.w, b.h)) != 0) {
    gallery_line(q, GALLERY_ART, i, GALLERY_NUMBER, 0, 22, 26, b.w, UI_ALIGN_LEFT, SKY, 0);
    ui_line(q, 2, 46, b.w - 2, 46, 2.6f, UI_RGBA(0x4c, 0x9c, 0xec, 0xff));
    const float y = gallery_paragraph(q, GALLERY_ART, i, GALLERY_NAME, 0, 58, b.w, broad ? 130 : 44, 38, UI_ALIGN_LEFT, WHITE) + (broad ? 16 : 2);
    gallery_paragraph(q, GALLERY_ART, i, GALLERY_ABOUT, 0, y, b.w, b.h - y, 28, UI_ALIGN_LEFT, PALE);
  }
  lay(c, ART_WORDS, b.x + (1 - turned) * 30, b.y, 1, in * shown * turned, 0);
  draw_arrows(c, clock, in * shown);
  draw_keys(c, KEYS_TOP + 6 + (1 - in * shown) * 80, in * shown);
}

static void draw_song(UiCanvas *c, uint64_t now, float in, float clock, float beat) {
  const int i = drawn.chosen, about[] = {i, number_of(i), drawn.plays};
  const Box b = song_box(), play = play_box();
  draw_behind(c);
  UiCanvas *q = renew(SONG, key_of(about, 3), b.w + 2 * AROUND, b.h + 2 * AROUND);
  if (q) {
    UiCanvas inner = paint_window(q, b.w, b.h);
    q = &inner;
    const float x = 214, w = b.w - x - 200;
    words(q, x, 44, say(drawn.plays ? SAY_PLAYING : SAY_STOPPED), 24, w * 0.6f, UI_ALIGN_LEFT, drawn.plays ? GOLD : PALE, 0);
    gallery_line(q, GALLERY_MUSIC, i, GALLERY_NUMBER, x + w, 44, 24, w * 0.38f, UI_ALIGN_RIGHT, SKY, 0);
    ui_line(q, x, 66, x + w, 66, 2.6f, UI_RGBA(0x4c, 0x9c, 0xec, 0xff));
    gallery_paragraph(q, GALLERY_MUSIC, i, GALLERY_NAME, x, 78, w, 108, 50, UI_ALIGN_LEFT, WHITE);
    gallery_line(q, GALLERY_MUSIC, i, GALLERY_ABOUT, x, 212, 28, w, UI_ALIGN_LEFT, PALE, 0);
  }
  const float low = (1 - in) * 90, turned = move.chosen_at > move.view_at ? ease(since(now, move.chosen_at) / 0.25f) : 1;
  lay(c, SONG, b.x - AROUND, b.y - AROUND + low, 1, in * (0.4f + 0.6f * turned), 0);
  for (int k = 0; k < 9; k++) {  // It moves while it plays.
    const float t = clock * 7, up = drawn.plays ? 0.5f + 0.27f * sinf(t * (0.7f + 0.13f * (float)k) + (float)k * 1.7f) + 0.2f * sinf(t * 1.9f + (float)k * 2.6f) : 0.07f, high = fmaxf(150 * clamp01(up), 9), x = b.x + 42 + (float)k * 16;
    ui_fill_box(c, x, b.y + low + b.h / 2 + 78 - high, 11, high, 4, UI_RGBA(0xd8, 0xf8, 0xff, (uint32_t)(0xff * in)), UI_RGBA(0x1c, 0x84, 0xff, (uint32_t)(0xff * in)));
  }
  if ((q = renew(PLAY, (uint64_t)(drawn.plays + 1), play.w, play.h)) != 0) {
    const float r = play.w / 2;
    ui_fill_box(q, 2, 2, play.w - 4, play.h - 4, r - 2, UI_RGBA(0x5a, 0xa8, 0xff, 0xff), UI_RGBA(0x0c, 0x3c, 0xbc, 0xff)), ui_line_box(q, 2, 2, play.w - 4, play.h - 4, r - 2, 5, WHITE);
    const UiPoint p[] = {{r - 18, r - 30}, {r + 34, r}, {r - 18, r + 30}};
    if (drawn.plays) ui_fill_box(q, r - 25, r - 25, 50, 50, 6, WHITE, WHITE); else ui_fill_shape(q, p, 3, 3, WHITE, WHITE);
  }
  menu_glow(c, play.x, play.y + low, play.w, play.h, play.w / 2, in * (0.3f + 0.7f * beat));
  lay(c, PLAY, play.x, play.y + low, 1, in, 0);
  draw_arrows(c, clock, in), draw_keys(c, KEYS_TOP - 30 + (1 - in) * 80, in);
}

static void draw_document(UiCanvas *c, uint64_t now, float in, float clock) {
  const int i = drawn.chosen, about[] = {i, number_of(i)};
  const float wide = fminf(picture_wide - 270, 1500);
  const Box b = {(picture_wide - wide) / 2, 190, wide, 620};
  draw_behind(c);
  UiCanvas *q = renew(DOCUMENT, key_of(about, 2), b.w + 2 * AROUND, b.h + 2 * AROUND);
  if (q) {
    const float m = 40, photo = fminf(b.w * 0.44f, 640), left = b.w - 2 * m - photo - 36;
    UiCanvas inner = paint_window(q, b.w, b.h);
    q = &inner;
    gallery_line(q, GALLERY_DOCUMENTS, i, GALLERY_NUMBER, b.w - m, 58, 26, b.w * 0.25f, UI_ALIGN_RIGHT, SKY, 0);
    gallery_line(q, GALLERY_DOCUMENTS, i, gallery_has(GALLERY_DOCUMENTS, i, GALLERY_TITLE) ? GALLERY_TITLE : GALLERY_NAME, m, 56, 42, b.w * 0.7f, UI_ALIGN_LEFT, WHITE, EDGE);
    ui_line(q, m, 92, b.w - m, 92, 3, UI_RGBA(0x5c, 0xac, 0xff, 0xff));
    gallery_line(q, GALLERY_DOCUMENTS, i, GALLERY_SUBTITLE, m, 132, 34, b.w - 2 * m, UI_ALIGN_LEFT, GOLD, 0);
    gallery_paragraph(q, GALLERY_DOCUMENTS, i, GALLERY_PAGE, m, 176, left, b.h - 176 - m, 36, UI_ALIGN_LEFT, WHITE);
    paint_picture(q, gallery_picture(GALLERY_DOCUMENTS, i, 0), b.w - m - photo, 182, photo, photo * 128 / 228), ui_line_box(q, b.w - m - photo - 3, 179, photo + 6, photo * 128 / 228 + 6, 6, 4, UI_RGBA(0xb4, 0xe8, 0xff, 0xff));
  }
  const float turned = move.chosen_at > move.view_at ? ease(since(now, move.chosen_at) / 0.25f) : 1, size = 0.94f + 0.06f * in, x = b.x + b.w * (1 - size) / 2, y = b.y + b.h * (1 - size) / 2;
  lay(c, DOCUMENT, x - AROUND * size, y - AROUND * size, size, in * (0.3f + 0.7f * turned), 0);
  draw_arrows(c, clock, in), draw_keys(c, KEYS_TOP - 24 + (1 - in) * 80, in);
}

void gallery_screen_draw(UiCanvas *c, uint64_t now) {
  scale = (float)c->height / 1024;
  const float scale_was = c->scale, seconds = fminf(since(now, move.last), 0.1f), clock = (float)(now % 6283185307ull) / 1e9f, beat = 0.5f + 0.5f * sinf(clock * 4);
  const float out = move.closed_at ? 1 - clamp01(since(now, move.closed_at) / CLOSING) : 1, opened = since(now, move.view_at > move.opened_at ? move.view_at : move.opened_at), in = ease(opened / 0.25f) * out;
  picture_wide = (float)c->width / scale;
  c->scale = scale, move.last = now;
  gallery_files_hold();
  if (drawn.view == LIST) draw_list(c, seconds, now, opened, out, clock, beat);
  else if (drawn.kind == GALLERY_ART) draw_art(c, now, in, seconds, clock);
  else if (drawn.kind == GALLERY_MUSIC) draw_song(c, now, in, clock, beat);
  else if (drawn.kind == GALLERY_DOCUMENTS) draw_document(c, now, in, clock);
  gallery_files_release();
  move.dark = toward(move.dark, drawn.dark ? 1.05f : -0.05f, seconds, 12), move.dark = clamp01(move.dark);
  if (move.dark > 0) {  // It comes and goes with the dark, as the game's.
    const uint32_t keep = (uint32_t)(256 * (1 - move.dark));
    for (size_t i = 0, bytes = (size_t)c->width * (size_t)c->height * 4; i < bytes; i += 4) {
      for (int k = 0; k < 3; k++) c->pixels[i + (size_t)k] = (uint8_t)(c->pixels[i + (size_t)k] * keep >> 8);
      c->pixels[i + 3] = (uint8_t)(255 - ((255 - c->pixels[i + 3]) * keep >> 8));
    }
  }
  c->scale = scale_was;
}
