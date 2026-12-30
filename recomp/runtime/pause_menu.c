// The port's own pause menu (pause_menu.h).
//
// The game's menu goes on running underneath and still does everything: it reads the pad, moves,
// asks before leaving and leaves. Here it is only noted each frame what it is at, the mouse picks
// what it is on, and the thread that shows the picture draws it anew. Everything is placed in
// units of which the picture is 1024 high.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#include "cpu.h"
#include "guest_memory.h"
#include "menu_frame.h"
#include "menu_sprites.h"
#include "input.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "options_words.h"
#include "pad_icons.h"
#include "pause_menu.h"
#include "savestate.h"
#include "timeline.h"
#include "video_menu.h"

// The game's object: which entry is chosen, which answer when it asks, whether each has been
// accepted, and whether it is asking.
enum { AT_ENTRY = 4812, AT_ANSWER = 4820, AT_ACCEPTED = 4828, AT_ANSWERED = 4829, AT_ASKING = 4830 };
enum { PAD_PRESSED = 8, PRESSED_A = 1, PRESSED_B = 2, PRESSED_SIDES = 0xc0 };
enum { YES, NO };
enum { ENTRIES = 3 };

typedef struct { PauseKind kind; int language, about, entries, chosen, asking, answer, accepted, answered; } Look;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Look look;
static _Atomic uint64_t alive_at, hides_until;
static atomic_int closed;
static atomic_int over_mouse;
static int sound;
static const uint64_t ALIVE_NS = 200000000ull, GOES_NS = 900000000ull;

typedef struct { float x, y, w, h; } Box;
enum { ROW_WIDE = 640, ROW_HIGH = 84, ROW_STEP = 108, ASK_TOP = 352, ASK_HIGH = 300 };
static float picture_wide = 1024 * 16 / 9.0f;
static Box row_box(int i, int entries) { return (Box){(picture_wide - ROW_WIDE) / 2, 512 - ROW_HIGH / 2.0f + ((float)i - (float)(entries - 1) / 2) * ROW_STEP, ROW_WIDE, ROW_HIGH}; }
static Box ask_box(void) { const float w = fminf(picture_wide - 200, 860); return (Box){(picture_wide - w) / 2, ASK_TOP, w, ASK_HIGH}; }
static Box answer_box(int i) {
  const Box b = ask_box();
  const float w = (b.w - 120 - 36) / 2;
  return (Box){b.x + 60 + (float)i * (w + 36), b.y + b.h - 96, w, 64};
}
static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

// ---- The game's thread. ----

static void lost(void) { atomic_store(&alive_at, 0), atomic_store(&hides_until, 0), atomic_store(&closed, 0), sound = 0; }
STATE_KEEP(pause_menu) { state_after_load(lost); }

void pause_menu_frame(uint32_t menu, uint32_t pad, int about) {
  static float last_x, last_y;
  static uint64_t before;
  static uint32_t waits;
  if (!video_settings_modern()) return;
  // The game goes on running it for a while once closed: only its own being open again counts.
  if (about & PAUSE_IS_OPEN) atomic_store(&closed, 0);
  const uint64_t time = host_nanoseconds();
  if (atomic_load(&closed)) {  // Unseen still, or as it opens again its own would be there for a frame.
    if (atomic_load(&hides_until) < time + ALIVE_NS) atomic_store(&hides_until, time + ALIVE_NS);
    return;
  }
  const int fresh = time - before > ALIVE_NS;
  before = time;
  Look now = {.language = options_menu_language(), .about = about, .entries = about & PAUSE_ONE ? 1 : about & PAUSE_TWO ? 2 : ENTRIES};
  now.chosen = (int)rd32(menu + AT_ENTRY), now.answer = rd32(menu + AT_ANSWER) != YES, now.asking = rd8(menu + AT_ASKING) != 0;
  now.accepted = rd8(menu + AT_ACCEPTED) != 0, now.answered = rd8(menu + AT_ANSWERED) != 0;
  float x, y;
  const int there = mouse_pointer_at(&x, &y);
  atomic_store(&over_mouse, mouse_pointer_shown());
  if (there && !(now.asking ? now.answered : now.accepted)) {
    const int moved = !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f);
    const uint32_t pressed = pad && host(pad) ? rd32(pad + PAD_PRESSED) : 0;
    last_x = x, last_y = y;
    x *= picture_wide / 640, y *= 1024 / 480.0f;
    int on = -1;
    if (now.asking) { for (int i = 0; i < 2; i++) if (inside(answer_box(i), x, y)) on = i; }
    else for (int i = 0; i < now.entries; i++) if (inside(row_box(i, now.entries), x, y)) on = i;
    int *is = now.asking ? &now.answer : &now.chosen;
    if (on >= 0 && on != *is && (moved || pressed & PRESSED_A)) *is = on, sound = 1, wr32(menu + (now.asking ? AT_ANSWER : AT_ENTRY), (uint32_t)on);
    if (pressed & PRESSED_A && on < 0) wr32(pad + PAD_PRESSED, pressed & ~(uint32_t)PRESSED_A);
  }
  // The game's question takes most of a second to come in, and until then it reads nothing: what is
  // pressed meanwhile, with the port's already there, is answered as soon as it can be.
  if (!now.asking || now.answered) waits = 0;
  else if (pad && host(pad)) {
    uint32_t pressed = rd32(pad + PAD_PRESSED);
    if (pressed & PRESSED_SIDES) now.answer = !now.answer, sound = 1, waits = 0, wr32(menu + AT_ANSWER, (uint32_t)now.answer);
    if (pressed & (PRESSED_A | PRESSED_B)) waits = pressed & (PRESSED_A | PRESSED_B);
    wr32(pad + PAD_PRESSED, (pressed & ~(uint32_t)PRESSED_SIDES) | waits);
  }
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
  atomic_store(&hides_until, time + ALIVE_NS);  // Not longer: leaving the stage, the map comes at once.
  atomic_store(&alive_at, time);
}

int pause_menu_choice(PauseKind kind, int night, uint32_t pad, int chosen, int accepted) {
  static float last_x, last_y;
  const uint64_t time = host_nanoseconds();
  const int fresh = atomic_load(&closed) || time - atomic_load(&alive_at) > ALIVE_NS;
  Look now = {.kind = kind, .language = options_menu_language(), .about = night ? PAUSE_NIGHT : 0, .entries = 2, .chosen = chosen & 1, .accepted = accepted, .answer = NO};
  float x, y;
  int elsewhere = 0;
  atomic_store(&over_mouse, mouse_pointer_shown());
  if (mouse_pointer_at(&x, &y) && !accepted) {
    const int moved = !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f);
    const uint32_t pressed = pad && host(pad) ? rd32(pad + PAD_PRESSED) : 0;
    last_x = x, last_y = y;
    int on = -1;
    for (int i = 0; i < now.entries; i++) if (inside(row_box(i, now.entries), x * picture_wide / 640, y * 1024 / 480.0f)) on = i;
    if (on >= 0 && (moved || pressed & PRESSED_A)) now.chosen = on;
    if (on < 0) elsewhere = PAUSE_ELSEWHERE;
    if (on < 0 && pressed & PRESSED_A) wr32(pad + PAD_PRESSED, pressed & ~(uint32_t)PRESSED_A);
  }
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
  atomic_store(&closed, 0), atomic_store(&alive_at, time);
  return now.chosen | (pad ? 0 : elsewhere);
}
void pause_menu_choice_ends(void) { atomic_store(&closed, 1); }

int pause_menu_retry(uint32_t result, uint32_t pad, int night) {
  enum { AT_FLAGS = 76, ACCEPTED = 0x20, DONE = 0x80, AT_CHOICE = 108 };
  if (!video_settings_modern()) return 0;
  const int flags = rd8(result + AT_FLAGS), chosen = (int)rd32(result + AT_CHOICE) == 1;
  if (flags & DONE) { pause_menu_choice_ends(); return 1; }
  const int to = pause_menu_choice(PAUSE_RETRY, night, pad, chosen, flags & ACCEPTED);
  if (to != chosen) wr32(result + AT_CHOICE, (uint32_t)to), sound = 1;
  // The game's are side by side and these one over the other: up and down do what its left did.
  if (pad && host(pad)) {
    const uint32_t pressed = rd32(pad + PAD_PRESSED);
    wr32(pad + PAD_PRESSED, (pressed & ~(uint32_t)0xc0) | (pressed & 0x30 ? 0x40 : 0));
  }
  return 1;
}

int pause_menu_hurries(void) { return video_settings_modern(); }
int pause_menu_sound(void) { const int what = sound; sound = 0; return what; }
void pause_menu_closes(void) {
  atomic_store(&closed, 1), atomic_store(&hides_until, host_nanoseconds() + GOES_NS);
  if (video_settings_modern()) input_mask_held(BUTTON_A | BUTTON_B | BUTTON_PLUS);
}

static int alive(uint64_t now) { const uint64_t at = atomic_load(&alive_at); return at && now < at + ALIVE_NS && !atomic_load(&closed); }
int pause_menu_covers(void) { return video_settings_modern() && host_nanoseconds() < atomic_load(&hides_until); }
int pause_menu_aims(void) { return pause_menu_covers() || alive(host_nanoseconds()); }
int pause_menu_mouse(void) { return alive(host_nanoseconds()) && atomic_load(&over_mouse); }

// ---- The drawing, on the picture's thread. ----

typedef enum { PAUSE_SAY_PAUSE, PAUSE_SAY_CONTINUE, PAUSE_SAY_RESTART, PAUSE_SAY_WORLD, PAUSE_SAY_TOWN, PAUSE_SAY_ASK_RESTART, PAUSE_SAY_ASK_WORLD, PAUSE_SAY_ASK_TOWN, PAUSE_SAY_LOST, PAUSE_SAY_WARNING, PAUSE_SAY_YES, PAUSE_SAY_NO, PAUSE_SAY_ACCEPT, PAUSE_SAY_BACK, PAUSE_SAY_FAILED, PAUSE_SAY_RETRY, PAUSE_SAY_QUIT, PAUSE_SAY_SKIP, PAUSE_SAYS } Say;
// As the game's own say. In the options' order: Japanese, English, French, German, Italian and Spanish.
static const char *const said[PAUSE_SAYS][6] = {
  [PAUSE_SAY_PAUSE] = {"PAUSE", "PAUSE", "PAUSE", "PAUSE", "PAUSA", "PAUSA"},
  [PAUSE_SAY_CONTINUE] = {"ゲームに戻る", "Continue", "Continuer", "Fortsetzen", "Continua", "Continuar"},
  [PAUSE_SAY_RESTART] = {"最初からやり直す", "Restart Stage", "Recommencer l'étape", "Level von vorn beginnen", "Ricomincia livello", "Reiniciar fase"},
  [PAUSE_SAY_WORLD] = {"ワールドマップ画面に戻る", "Return to World Map", "Revenir à la carte du monde", "Zurück zur Weltkarte", "Ritorna alla mappa del mondo", "Volver al mapa del mundo"},
  [PAUSE_SAY_TOWN] = {"ビレッジに戻る", "Return to Village", "Retourner au village", "Zurück zum Dorf", "Ritorna al villaggio", "Volver al pueblo"},
  [PAUSE_SAY_ASK_RESTART] = {"最初からやり直しますか？", "Restart Stage?", "Recommencer l'étape ?", "Level neu starten?", "Vuoi ricominciare il livello?", "¿Reiniciar fase?"},
  [PAUSE_SAY_ASK_WORLD] = {"ワールドマップ画面に戻りますか？", "Return to World Map?", "Revenir à la carte du monde ?", "Zur Weltkarte zurückkehren?", "Vuoi tornare alla mappa del mondo?", "¿Volver al mapa del mundo?"},
  [PAUSE_SAY_ASK_TOWN] = {"ビレッジに戻りますか？", "Do you want to return to the village?", "Veux-tu retourner au village ?", "Möchtest du zum Dorf zurückkehren?", "Vuoi tornare al villaggio?", "¿Quieres regresar al pueblo?"},
  [PAUSE_SAY_LOST] = {"保存していないデータは失われます。", "All unsaved data will be lost.", "Les données non sauvegardées seront perdues.", "Aller ungespeicherter Fortschritt wird verloren gehen.", "I dati non salvati saranno perduti.", "Se perderán los datos no guardados."},
  [PAUSE_SAY_WARNING] = {"注意", "WARNING", "ATTENTION", "ACHTUNG", "ATTENZIONE", "ATENCIÓN"},
  [PAUSE_SAY_YES] = {"はい", "Yes", "Oui", "Ja", "Sì", "Sí"},
  [PAUSE_SAY_NO] = {"いいえ", "No", "Non", "Nein", "No", "No"},
  [PAUSE_SAY_ACCEPT] = {"決定", "Accept", "Valider", "Bestätigen", "Conferma", "Aceptar"},
  [PAUSE_SAY_BACK] = {"戻る", "Back", "Retour", "Zurück", "Indietro", "Atrás"},
  [PAUSE_SAY_FAILED] = {"MISSION FAILED", "MISSION FAILED", "MISSION ÉCHOUÉE", "MISSION GESCHEITERT", "MISSIONE FALLITA", "MISIÓN FALLIDA"},
  [PAUSE_SAY_RETRY] = {"リトライ", "Retry", "Réessayer", "Erneut versuchen", "Riprova", "Volver a intentar"},
  [PAUSE_SAY_QUIT] = {"やめる", "Quit", "Quitter", "Verlassen", "Abbandona", "Abandonar"},
  [PAUSE_SAY_SKIP] = {"ムービーをスキップ", "Skip Cutscene", "Passer la cinématique", "Sequenz überspringen", "Salta filmato", "Saltar cinemática"},
};

enum { ABOVE, BELOW, TITLE, ROWS, ASK = ROWS + ENTRIES * 2, ANSWERS, KEYS = ANSWERS + 4, GLEAM, ROW_GLOW, ANSWER_GLOW, SPRITES };
enum { TITLE_WIDE = 860, MARGIN = 8, ROW_SLANT = 30, ANSWER_SLANT = 22, PLATE_ROUND = 7 };
static MenuSprite sprites[SPRITES];
static float scale;
static Look drawn;
static struct { uint64_t opened_at, closed_at, last, chosen_at, asked_at, accepted_at; float grown[ENTRIES], asked; } move;

// The same colors for both, turned to purple by night. Greys and whites stay as they are.
static uint32_t hue(uint32_t color) {
  if (!(drawn.about & PAUSE_NIGHT)) return color;
  const int r = (int)(color >> 24), g = (int)(color >> 16 & 255), b = (int)(color >> 8 & 255), more = b - r;
  const int red = r + more * 58 / 100, green = g - more * 38 / 100;
  return UI_RGBA(red > 255 ? 255 : red, green < 0 ? 0 : green, b, color & 255);
}
#define HUE(r, g, b, a) hue(UI_RGBA(r, g, b, a))
#define WHITE UI_RGBA(0xff, 0xff, 0xff, 0xff)
#define EDGE HUE(0x04, 0x14, 0x48, 0xff)
#define NAVY HUE(0x0c, 0x28, 0x90, 0xff)

static UiCanvas *renew(int which, uint64_t key, float w, float h) { return menu_sprite_renew(&sprites[which], (key * 8 + (uint64_t)drawn.language) * 2 + (drawn.about & PAUSE_NIGHT), w, h, scale); }
static void lay(UiCanvas *to, int which, float x, float y, float size, float alpha, float light) { menu_sprite_lay(to, &sprites[which], x, y, scale, size, alpha, light); }
static float words(UiCanvas *c, float x, float y, Say what, float size, float most, int align, uint32_t color, uint32_t outline) {
  return menu_words(c, x, y, said[what][drawn.language], size, most, align, color, outline, outline ? size * 0.075f : 0, drawn.language == WORDS_JAPANESE);
}

// What each does: on, over again, the world and a town.
static void paint_icon(UiCanvas *c, Say what, float x, float y, uint32_t color) {
  if (what == PAUSE_SAY_CONTINUE) {
    const UiPoint p[] = {{x - 9, y - 14}, {x + 15, y}, {x - 9, y + 14}};
    ui_fill_shape(c, p, 3, 2, color, color);
  } else if (what == PAUSE_SAY_SKIP) {
    for (int i = 0; i < 2; i++) {
      const float at = x - 17 + (float)i * 15;
      const UiPoint p[] = {{at, y - 12}, {at + 14, y}, {at, y + 12}};
      ui_fill_shape(c, p, 3, 1, color, color);
    }
    ui_line(c, x + 16, y - 11, x + 16, y + 11, 5, color);
  } else if (what == PAUSE_SAY_QUIT) {
    ui_line(c, x - 11, y - 11, x + 11, y + 11, 7, color), ui_line(c, x + 11, y - 11, x - 11, y + 11, 7, color);
  } else if (what == PAUSE_SAY_RESTART || what == PAUSE_SAY_RETRY) {
    for (int i = 0; i < 20; i++) {
      const float a = -0.6f + (float)i * 0.25f, b = a + 0.25f;
      ui_line(c, x + 14 * cosf(a), y + 14 * sinf(a), x + 14 * cosf(b), y + 14 * sinf(b), 5, color);
    }
    const float a = -0.6f, tx = x + 14 * cosf(a), ty = y + 14 * sinf(a);
    const UiPoint p[] = {{tx - 13, ty + 3}, {tx + 6, ty + 5}, {tx + 5, ty - 13}};
    ui_fill_shape(c, p, 3, 1, color, color);
  } else if (what == PAUSE_SAY_WORLD) {
    ui_line_box(c, x - 18, y - 18, 36, 36, 18, 3.4f, color), ui_line_box(c, x - 8.5f, y - 18, 17, 36, 8.5f, 2.8f, color);
    ui_line(c, x - 16, y, x + 16, y, 2.8f, color), ui_line(c, x - 13, y - 9.5f, x + 13, y - 9.5f, 2.4f, color), ui_line(c, x - 13, y + 9.5f, x + 13, y + 9.5f, 2.4f, color);
  } else {
    const UiPoint roof[] = {{x, y - 17}, {x + 19, y + 1}, {x - 19, y + 1}}, left[] = {{x - 13, y + 2}, {x - 4, y + 2}, {x - 4, y + 16}, {x - 13, y + 16}}, right[] = {{x + 4, y + 2}, {x + 13, y + 2}, {x + 13, y + 16}, {x + 4, y + 16}};
    ui_fill_shape(c, roof, 3, 1, color, color), ui_fill_shape(c, left, 4, 0.5f, color, color), ui_fill_shape(c, right, 4, 0.5f, color, color);
  }
}

static void slanted(UiCanvas *c, float x, float y, float w, float h, float slant, float round, uint32_t top, uint32_t bottom) {
  const UiPoint p[] = {{x + slant + round, y + round}, {x + w - round, y + round}, {x + w - slant - round, y + h - round}, {x + round, y + h - round}};
  ui_fill_shape(c, p, 4, round, top, bottom);
}
static void paint_plate(UiCanvas *c, float w, float h, float slant, int bright) {
  const float x = MARGIN, y = MARGIN;
  slanted(c, x, y, w, h, slant, PLATE_ROUND, bright ? WHITE : HUE(0x6c, 0xb8, 0xff, 0xff), bright ? WHITE : HUE(0x3c, 0x7c, 0xdc, 0xff));
  slanted(c, x + 4, y + 3.5f, w - 8, h - 7, slant, 5, bright ? HUE(0x5a, 0x96, 0xf8, 0xff) : HUE(0x1c, 0x4c, 0xac, 0xff), bright ? HUE(0xbc, 0xee, 0xff, 0xff) : HUE(0x06, 0x1c, 0x5c, 0xff));
  const float half = h * 0.44f, lean = slant * half / h;
  slanted(c, x + 6 + slant - lean, y + 5, w - 12 - slant + lean, half, lean, 4, bright ? WHITE : HUE(0x5c, 0x9c, 0xf0, 0x90), bright ? HUE(0x8c, 0xc0, 0xff, 0xff) : HUE(0x3c, 0x78, 0xd4, 0x20));
}

static Say entry(int i) {
  if (drawn.kind == PAUSE_RETRY) return i ? PAUSE_SAY_QUIT : PAUSE_SAY_RETRY;
  if (drawn.kind == PAUSE_FILM) return i ? PAUSE_SAY_SKIP : PAUSE_SAY_CONTINUE;
  return i == 0 ? PAUSE_SAY_CONTINUE : i == 1 ? PAUSE_SAY_RESTART : drawn.about & PAUSE_WORLD ? PAUSE_SAY_WORLD : PAUSE_SAY_TOWN;
}
static void paint_row(int i, int bright) {
  const Say what = entry(i);
  UiCanvas *c = renew(ROWS + i * 2 + bright, (uint64_t)(what * 2 + bright + 1), ROW_WIDE + 2 * MARGIN, ROW_HIGH + 2 * MARGIN);
  if (!c) return;
  const float y = MARGIN + ROW_HIGH / 2.0f, x = MARGIN + 74;
  paint_plate(c, ROW_WIDE, ROW_HIGH, ROW_SLANT, bright);
  ui_fill_box(c, x - 28, y - 28, 56, 56, 28, bright ? HUE(0x1c, 0x5c, 0xdc, 0xff) : HUE(0x08, 0x28, 0x74, 0xff), bright ? HUE(0x0c, 0x2c, 0x98, 0xff) : HUE(0x04, 0x14, 0x48, 0xff));
  ui_line_box(c, x - 28, y - 28, 56, 56, 28, 3, bright ? WHITE : HUE(0x5c, 0xa0, 0xec, 0xff));
  paint_icon(c, what, x, y, bright ? WHITE : HUE(0xa4, 0xd4, 0xff, 0xff));
  words(c, MARGIN + (ROW_WIDE + 76) / 2.0f, y + 1, what, 42, ROW_WIDE - 170, UI_ALIGN_CENTER, bright ? NAVY : HUE(0xdc, 0xec, 0xff, 0xff), bright ? 0 : EDGE);
}

static void paint_ask(Box b) {
  UiCanvas *c = renew(ASK, (uint64_t)(entry(drawn.chosen) * 2 + (drawn.about & PAUSE_SAFE ? 1 : 0)), b.w, b.h);
  if (!c) return;
  const float t = 24, w = b.w, h = b.h, half = 170;
  ui_fill_box(c, 2, t, w - 4, h - t - 2, 14, HUE(0x0c, 0x3c, 0x9c, 0xec), HUE(0x03, 0x12, 0x46, 0xf4));
  for (int i = 0; i < 9; i++) ui_line_box(c, 6 + (float)i * 2, t + 4 + (float)i * 2, w - 12 - (float)i * 4, h - t - 10 - (float)i * 4, 11, 2.2f, HUE(0x1c, 0x84, 0xff, (uint32_t)(0x90 * (1 - i / 9.0f) * (1 - i / 9.0f))));
  ui_line_box(c, 2, t, w - 4, h - t - 2, 14, 3, HUE(0x84, 0xd8, 0xff, 0xff));
  const UiPoint rim[] = {{w / 2 - half - 28, 1}, {w / 2 + half + 28, 1}, {w / 2 + half, 47}, {w / 2 - half, 47}}, in[] = {{w / 2 - half - 22, 4}, {w / 2 + half + 22, 4}, {w / 2 + half - 2, 44}, {w / 2 - half + 2, 44}};
  ui_fill_shape(c, rim, 4, 1, HUE(0xa4, 0xe8, 0xff, 0xff), HUE(0x4c, 0xb0, 0xff, 0xff)), ui_fill_shape(c, in, 4, 1, HUE(0x24, 0x7c, 0xe8, 0xff), HUE(0x06, 0x2c, 0x84, 0xff));
  words(c, w / 2, 24, PAUSE_SAY_WARNING, 28, half * 2 - 20, UI_ALIGN_CENTER, WHITE, EDGE);
  const int safe = drawn.about & PAUSE_SAFE;
  words(c, w / 2, safe ? 124 : 100, (Say)(PAUSE_SAY_ASK_RESTART + entry(drawn.chosen) - PAUSE_SAY_RESTART), 42, w - 90, UI_ALIGN_CENTER, WHITE, EDGE);
  if (!safe) words(c, w / 2, 152, PAUSE_SAY_LOST, 27, w - 90, UI_ALIGN_CENTER, HUE(0xb4, 0xdc, 0xff, 0xff), 0);
  ui_line(c, 60, 182, w - 60, 182, 2.4f, HUE(0x5c, 0xac, 0xff, 0xff));
}

static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }
static const float CLOSING = 0.18f;

int pause_menu_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  static unsigned serial;
  if (!alive(now)) {
    if (there_before) there_before = 0, move.closed_at = now;
    if (!move.closed_at || since(now, move.closed_at) > CLOSING) { move.closed_at = 0; return 0; }
    *number = ++serial;
    return 1;
  }
  pthread_mutex_lock(&lock);
  const Look latest = look;
  pthread_mutex_unlock(&lock);
  if (!there_before) memset(&move, 0, sizeof move), move.opened_at = move.last = now, move.asked = latest.asking;
  else {
    if (latest.asking != drawn.asking) move.asked_at = now;
    if (latest.chosen != drawn.chosen) move.chosen_at = now;
    if ((latest.accepted && !drawn.accepted) || (latest.answered && !drawn.answered)) move.accepted_at = now;
  }
  there_before = 1;
  drawn = latest;
  *number = ++serial;  // Something always moves on it.
  return 1;
}

static void glow_box(UiCanvas *c, Box b, float much) {
  for (int i = 0; i < 6; i++) {
    const float out = 1 + (float)i * 2.4f, fade = (1 - (float)i / 6) * (1 - (float)i / 6);
    ui_line_box(c, b.x - out, b.y - out, b.w + 2 * out, b.h + 2 * out, 12 + out, 2.6f, HUE(0x3c, 0xb4, 0xff, (uint32_t)(200 * clamp01(much) * fade)));
  }
}
// Around a plate, laid out at `size`: its light is made once, and only how strong it is changes.
static void light_plate(UiCanvas *c, int which, Box b, float slant, float size, float much) {
  UiCanvas *q = renew(which, 1, b.w + 2 * MENU_GLOW, b.h + 2 * MENU_GLOW);
  if (q) menu_glow_leaning(q, b.w, b.h, slant, PLATE_ROUND, hue);
  lay(c, which, b.x - MENU_GLOW * size, b.y - MENU_GLOW * size, size, much, 0);
}

static void draw_keys(UiCanvas *c, float shown) {
  const int keys = pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now());
  UiCanvas *q = renew(KEYS, (uint64_t)((keys + 1) * 2 + (drawn.kind == PAUSE_RETRY)), 620, 52);
  if (q) {
    float x = 4;
    x += pad_icons_draw(q, PAD_MENU_ACCEPT, x, 26, 40) + 12;
    x += words(q, x, 27, PAUSE_SAY_ACCEPT, 30, 200, UI_ALIGN_LEFT, WHITE, EDGE) + 44;
    if (drawn.kind == PAUSE_RETRY) x -= 40;  // From this one there is nowhere to go back to.
    else {
      x += pad_icons_draw(q, PAD_MENU_BACK, x, 26, 40) + 12;
      x += words(q, x, 27, PAUSE_SAY_BACK, 30, 200, UI_ALIGN_LEFT, WHITE, EDGE) + 4;
    }
    sprites[KEYS].w = x;  // How much of it is used, to have it in the middle.
  }
  lay(c, KEYS, (picture_wide - sprites[KEYS].w) / 2, 952 + (1 - shown) * 80, 1, shown, 0);
}

void pause_menu_draw(UiCanvas *c, uint64_t now) {
  scale = (float)c->height / 1024;
  const float scale_was = c->scale, seconds = fminf(since(now, move.last), 0.1f), opened = since(now, move.opened_at), clock = (float)(now % 6283185307ull) / 1e9f, beat = 0.5f + 0.5f * sinf(clock * 4);
  const float out = move.closed_at ? 1 - clamp01(since(now, move.closed_at) / CLOSING) : 1, in = ease(opened / 0.25f) * out;
  picture_wide = (float)c->width / scale;
  c->scale = scale, move.last = now;
  UiCanvas *q;
  for (int i = 0; i < 2; i++) if ((q = renew(ABOVE + i, 1, picture_wide, MENU_ARC_HIGH)) != 0) menu_arc(q, picture_wide, i, hue);
  const Say title = drawn.kind == PAUSE_RETRY ? PAUSE_SAY_FAILED : PAUSE_SAY_PAUSE;
  if ((q = renew(TITLE, (uint64_t)title + 1, TITLE_WIDE, MENU_TITLE_HIGH)) != 0) menu_title(q, said[title][drawn.language], hue);
  if ((q = renew(GLEAM, 1, MENU_GLEAM_WIDE, MENU_GLEAM_HIGH)) != 0) menu_gleam(q, hue);
  // Over a stage the game darkens what is behind.
  if (drawn.kind != PAUSE_OF_STAGE) menu_shade(c, HUE(0x03, 0x09, 0x20, 0xa4), in);
  lay(c, ABOVE, 0, (in - 1) * 150, 1, in, 0), lay(c, BELOW, 0, 1024 - MENU_ARC_HIGH + (1 - in) * 120, 1, in, 0);
  for (int i = 0; i < 4; i++) {
    const int below = i & 1;
    const float at = fmodf(clock / 6.283185307f * 2 + (float)(i / 2) * 0.5f + (float)below * 0.25f, 1), x = (below ? 1 - at : at) * (picture_wide + 260) - 130, edge = menu_arc_edge(x, picture_wide, below) - 2;
    lay(c, GLEAM, x - 130, below ? 1024 - edge - 12 : edge - 12, 1, in * sinf(at * 3.14159f), 0);
  }
  lay(c, TITLE, (picture_wide - TITLE_WIDE) / 2, 8 + (in - 1) * 150, 1, in, 0.12f * beat);
  draw_keys(c, in);

  move.asked += ((drawn.asking ? 1 : 0) - move.asked) * (1 - expf(-seconds * 16));
  const float flash = move.accepted_at && since(now, move.accepted_at) < 0.45f ? 0.5f + 0.5f * sinf(since(now, move.accepted_at) * 50) : 0;
  for (int turn = 0; turn < 2; turn++) for (int i = 0; i < drawn.entries; i++) {
    const int on = i == drawn.chosen;
    if (on != turn) continue;
    const Box b = row_box(i, drawn.entries);
    const float come = ease((opened - 0.06f * (float)i) / 0.3f) * out, shown = come * (1 - 0.8f * move.asked);
    move.grown[i] += ((on ? 1 : 0) - move.grown[i]) * (1 - expf(-seconds * 15));
    const float grown = move.grown[i], size = 0.9f + 0.14f * grown, x = b.x + b.w * (1 - size) / 2 + (i & 1 ? 1 : -1) * (1 - come) * 260, y = b.y + b.h * (1 - size) / 2;
    if (on && shown > 0.05f) light_plate(c, ROW_GLOW, (Box){x, y, b.w, b.h}, ROW_SLANT, size, shown * (0.55f + 0.45f * beat));
    if (grown < 0.98f) paint_row(i, 0), lay(c, ROWS + i * 2, x - MARGIN * size, y - MARGIN * size, size, shown, 0);
    if (grown > 0.02f) paint_row(i, 1), lay(c, ROWS + i * 2 + 1, x - MARGIN * size, y - MARGIN * size, size, shown * grown, drawn.asking ? 0 : 0.6f * flash);
    if (on && shown > 0.3f) for (int side = -1; side < 2; side += 2) for (int k = 0; k < 2; k++) {
      const float at = fmodf(clock / 6.283185307f * 7 + (float)k / 2, 1), far = 56 - 30 * at, cx = side < 0 ? x - far : x + b.w * size + far, cy = b.y + b.h / 2, lean = side < 0 ? 11 : -11;
      const uint32_t color = HUE(0xb4, 0xec, 0xff, (uint32_t)(255 * shown * sinf(at * 3.14159f)));
      ui_line(c, cx - lean / 2, cy - 17, cx + lean / 2, cy, 6, color), ui_line(c, cx + lean / 2, cy, cx - lean / 2, cy + 17, 6, color);
    }
  }
  if (move.asked > 0.02f && drawn.chosen > 0) {
    const Box b = ask_box();
    const float shown = move.asked * out, size = 0.9f + 0.1f * move.asked, dx = b.w * (1 - size) / 2, dy = b.h * (1 - size) / 2;
    paint_ask(b);
    glow_box(c, (Box){b.x + dx, b.y + dy + 24, b.w * size, (b.h - 24) * size}, 0.6f * shown);
    lay(c, ASK, b.x + dx, b.y + dy, size, shown, 0);
    for (int i = 0; i < 2; i++) {
      const Box k = answer_box(i);
      const int on = i == drawn.answer;
      UiCanvas *q = renew(ANSWERS + i * 2 + on, (uint64_t)(i * 2 + on + 1), k.w + 2 * MARGIN, k.h + 2 * MARGIN);
      if (q) paint_plate(q, k.w, k.h, ANSWER_SLANT, on), words(q, MARGIN + k.w / 2, MARGIN + k.h / 2 + 1, i ? PAUSE_SAY_NO : PAUSE_SAY_YES, 36, k.w - 70, UI_ALIGN_CENTER, on ? NAVY : WHITE, on ? 0 : EDGE);
      const float x = b.x + dx + (k.x - b.x) * size, y = b.y + dy + (k.y - b.y) * size;
      if (on) light_plate(c, ANSWER_GLOW, (Box){x, y, k.w, k.h}, ANSWER_SLANT, size, shown * (0.55f + 0.45f * beat));
      lay(c, ANSWERS + i * 2 + on, x - MARGIN * size, y - MARGIN * size, size, shown, on && drawn.answered ? 0.6f * flash : 0);
    }
  }
  c->scale = scale_was;
}
