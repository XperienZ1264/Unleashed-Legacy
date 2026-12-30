// The port's own screens over the world map (map_screens.h): a country's stages, the overall
// status and the extras.
//
// The game's thread notes each frame what the map is at and moves what is chosen; the thread that
// shows the picture draws it, as many times a second as the window has. The game's own screens go
// on running underneath: what is chosen here is written where they keep theirs, so accepting,
// going back and changing country are still done by them. Everything is placed in units of which
// the picture is 1024 high.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "badges.h"
#include "cpu.h"
#include "guest_memory.h"
#include "input.h"
#include "map_art.h"
#include "map_screens.h"
#include "map_screens_words.h"
#include "menu_frame.h"
#include "menu_sprites.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "options_words.h"
#include "pad_icons.h"
#include "save_select.h"
#include "savestate.h"
#include "sharp_menus.h"
#include "stage_names.h"
#include "super_sonic.h"
#include "timeline.h"
#include "video_menu.h"

// The game's map object: which page it is on and what is chosen there, then the list's country,
// how far down it is, the row, and what is on it.
enum { AT_PAGE = 1780, AT_FLAGS = 3640, LIST_LEAVING = 8, PAGE_ACCEPTED = 0x80, AT_CHOICE = 3676, AT_COUNTRY = 3692, AT_TOP = 3696, AT_ROW = 3704, AT_STATE = 3716, STARTS_IT = 4, AT_COUNT = 3724, AT_ITEMS = 3728, GAME_ROWS = 4 };
enum { PAGE_MAP, PAGE_EXTRAS, PAGE_STATE };
// What the game read of the pad: what was just pressed.
enum { PAD_PRESSED = 8, PRESSED_A = 1, PRESSED_B = 2, PRESSED_UP = 0x10, PRESSED_DOWN = 0x20, PRESSED_LEFT = 0x40, PRESSED_RIGHT = 0x80, PRESSED_WAYS = 0xf0, PRESSED_L = 0x8000, PRESSED_R = 0x10000 };
// The game's data (save_select.c tells more): medals first, then what was reached in each stage,
// what was found, what was cleared and the table of stages.
enum { GAME_DATA = 0x807a6bb4, DATA_RECORDS = 4, COUNTRY_RECORDS = 1440, RECORD_SIZE = 48, DATA_FOUND = 11600, DATA_CLEARED = 12508, CLEARED = 2, DATA_STAGES = 16796, COUNTRY_TABLE = 600, STAGE_SIZE = 20,
       STAGES_IN = 0x806abea0 };
enum { KIND_ACT, KIND_BOSS, KIND_MISSION };
enum { MOST = STAGE_NAMES, COUNTRIES = STAGE_COUNTRIES, EXTRAS = 4 };
static const int found_of[EXTRAS + 1] = {0, 96, 144, 180, 216};  // Illustrations, music, videos and documents, one after another.

typedef struct { uint8_t item, open, kind, when, rank, medals, most, cleared; int time, text; } Stage;  // Time in thousandths, 0 for none. The text is a mission's.
typedef struct { Stage stages[MOST]; int count, open; } Country;
enum { NOWHERE, IN_LIST, IN_STATE, IN_EXTRAS, IN_NOTICE };
enum { ALL, ACTS, MISSIONS, FILTERS };
typedef struct {
  int screen, language, country, chosen, count, filter, in_stages, suns, moons, pointed, names;
  int box, back;                   // Whether a mission is being asked about, and that not starting it is what is chosen.
  int shown[MOST];                 // Which stages of the country are on the list, by their place in the game's.
  int found[EXTRAS];
  Country countries[COUNTRIES];
} Look;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Look look;                  // The game's thread's.
static _Atomic uint64_t alive_at, goes_until, hides_until, asks_until, notice_until;
static atomic_int over_mouse;
static int sound;
static const uint64_t ALIVE_NS = 200000000ull, PAGE_GOES_NS = 700000000ull, EXTRAS_GO_NS = 450000000ull, HURRY_NS = 400000000ull, SCRIPT_NS = 600000000ull, MAP_BACK_NS = 200000000ull;

// Where things are, which the mouse needs as well.
typedef struct { float x, y, w, h; } Box;
typedef struct { float wide, middle; Box left, mid, right; } Places;
enum { PANEL_TOP = 222, PANEL_HIGH = 584, HEAD_HIGH = 44, REGION_TOP = 306, REGION_STEP = 57, REGION_HIGH = 51, TAB_TOP = 252, TAB_HIGH = 38, ROW_TOP = 302, ROW_STEP = 46, ROW_HIGH = 42, ROWS = 10,
       CARD_TOP = 246, CARD_HIGH = 380, CORNER_TOP = 118, CORNER_HIGH = 56 };
static float picture_wide = 1024 * 16 / 9.0f;
static Places places(void) {
  Places p = {.wide = picture_wide, .middle = picture_wide / 2};
  const int broad = p.wide > 1550;
  const float edge = broad ? 36 : 24, gap = broad ? 24 : 16, left = broad ? 350 : 262, right = broad ? 430 : 336;
  p.left = (Box){edge, PANEL_TOP, left, PANEL_HIGH};
  p.right = (Box){p.wide - edge - right, PANEL_TOP, right, PANEL_HIGH};
  p.mid = (Box){edge + left + gap, PANEL_TOP, p.wide - 2 * (edge + gap) - left - right, PANEL_HIGH};
  return p;
}
static Box region_box(const Places *p, int i) { return (Box){p->left.x + 14, (float)(REGION_TOP + i * REGION_STEP), p->left.w - 28, REGION_HIGH}; }
static Box tab_box(const Places *p, int i) {
  const float from = p->mid.x + 70, w = (p->mid.w - 140 - 16) / FILTERS;
  return (Box){from + (float)i * (w + 8), TAB_TOP, w, TAB_HIGH};
}
static Box row_box(const Places *p, int i) { return (Box){p->mid.x + 14, (float)(ROW_TOP + i * ROW_STEP), p->mid.w - 46, ROW_HIGH}; }
static Box extra_box(const Places *p, int i) {
  const float gap = 26, w = fminf((p->wide - 120 - 3 * gap) / 4, 380), all = 4 * w + 3 * gap;
  return (Box){p->middle - all / 2 + (float)i * (w + gap), CARD_TOP, w, CARD_HIGH};
}
static Box corner_box(const Places *p, int right) { return (Box){right ? p->wide - 24 - 330 : 24, CORNER_TOP, 330, CORNER_HIGH}; }
static Box box_place(const Places *p) { const float w = fminf(p->wide - 200, 820); return (Box){p->middle - w / 2, 348, w, 326}; }
static Box box_button(const Places *p, int i) {
  const Box b = box_place(p);
  const float w = (b.w - 72 - 28) / 2;
  return (Box){b.x + 36 + (float)i * (w + 28), b.y + b.h - 88, w, 58};
}
// Whether to go back to the title screen: the notice, and its two buttons.
static Box ask_place(const Places *p) { const float w = fminf(p->wide - 260, 720); return (Box){p->middle - w / 2, 368, w, 252}; }
static Box ask_button(const Places *p, int i) {
  const Box b = ask_place(p);
  const float w = (b.w - 96 - 32) / 2;
  return (Box){b.x + 48 + (float)i * (w + 32), b.y + b.h - 88, w, 58};
}
static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

// ---- The game's thread. ----

static void read_countries(Look *now) {
  now->suns = rd8(GAME_DATA), now->moons = rd8(GAME_DATA + 1);
  for (uint32_t c = 0; c < COUNTRIES; c++) {
    Country *country = &now->countries[c];
    uint32_t count = rd32(STAGES_IN + 4 * c);
    country->count = count > MOST ? MOST : (int)count, country->open = 0;
    for (int i = 0; i < country->count; i++) {
      const uint32_t row = GAME_DATA + DATA_STAGES + COUNTRY_TABLE * c + STAGE_SIZE * (uint32_t)i, record = GAME_DATA + DATA_RECORDS + COUNTRY_RECORDS * c + RECORD_SIZE * (uint32_t)i;
      Stage *s = &country->stages[i];
      memset(s, 0, sizeof *s);
      s->item = (uint8_t)i, s->open = rd32(row) != 0, s->kind = (uint8_t)rd32(row + 4);
      s->when = rd32(row + 12) == 0 ? ART_DAY : rd32(row + 12) == 1 ? ART_NIGHT : ART_BOSS;
      if (s->kind == KIND_BOSS) s->when = ART_BOSS;
      s->cleared = rd32(GAME_DATA + DATA_CLEARED + 4 * rd16(row + 8)) == CLEARED;
      s->text = s->kind == KIND_MISSION ? mission_text(rd16(row + 8)) : 0;
      s->rank = rd8(record) >> 6, s->most = s->kind == KIND_ACT ? 3 : s->kind == KIND_MISSION ? 1 : 0;
      country->open |= s->open;
      const int night = s->when == ART_NIGHT || rd8(record) >> 5 & 1;
      const uint32_t bits = rd32(record + (night ? 4 : 40));
      float seconds;
      memcpy(&seconds, &bits, 4);
      if (s->cleared && seconds > 0 && seconds < 36000) s->time = (int)seconds * 1000 + rd16(record + (night ? 16 : 44)) % 1000;
      const int medals = night ? (rd8(record + 18) >> 7 & 1) + (rd8(record + 18) >> 6 & 1) + (rd8(record + 18) >> 5 & 1) : rd8(record + 46);
      s->medals = (uint8_t)(medals > s->most ? s->most : medals);
    }
  }
  for (int i = 0; i < EXTRAS; i++) {
    now->found[i] = 0;
    for (int j = found_of[i]; j < found_of[i + 1]; j++) now->found[i] += rd32(GAME_DATA + DATA_FOUND + 4 * (uint32_t)j) != 0;
  }
}

static int passes(int filter, int kind) { return filter == ALL || (filter == MISSIONS) == (kind == KIND_MISSION); }

// Goes on the list to what the filter leaves nearest to what was chosen.
static void filter_from(Look *now, int filter) {
  int nearest = -1;
  const Country *c = &now->countries[now->country];
  for (int i = 0; i < now->count; i++)
    if (passes(filter, c->stages[now->shown[i]].kind) && (nearest < 0 || abs(i - now->chosen) < abs(nearest - now->chosen))) nearest = i;
  if (nearest < 0) return;  // Mazuri has no missions: a list with nothing isn't shown.
  now->filter = filter, now->chosen = nearest, sound = 1;
}
static void step(Look *now, int by) {
  const Country *c = &now->countries[now->country];
  for (int i = 0, at = now->chosen; i < now->count; i++) {
    at = (at + by + now->count) % now->count;  // Past an end it comes back at the other.
    if (!passes(now->filter, c->stages[now->shown[at]].kind)) continue;
    if (at != now->chosen) now->chosen = at, sound = 1;
    return;
  }
}
static int next_country(const Look *now, int from, int by) {
  for (int i = 1; i <= COUNTRIES; i++) {
    const int at = (from + by * i + COUNTRIES * 2) % COUNTRIES;
    if (now->countries[at].open) return at;
  }
  return from;
}
static int listed(const Look *now, int out[MOST]) {  // What the filter leaves, by its place in the list.
  int count = 0;
  for (int i = 0; i < now->count; i++) if (passes(now->filter, now->countries[now->country].stages[now->shown[i]].kind)) out[count++] = i;
  return count;
}
// The row at the top of what can be seen, for one that is chosen to be seen with some around it.
static int first_row(int at, int count) {
  static int top;
  if (at < top + 1) top = at - 1;
  if (at > top + ROWS - 2) top = at - ROWS + 2;
  if (top > count - ROWS) top = count - ROWS;
  if (top < 0) top = 0;
  return top;
}

int map_screens_sound(void) { const int what = sound; sound = 0; return what; }

static int unlit, last_extra;
int map_screens_tells(int done) { if (done) unlit = 0; return unlit; }

// A stage is started by the game's own function, which has to find it on its list.
static int start_country, start_item, start_wanted, start_waits, from_state, started, globe_goes;
static uint64_t goes_at;  // When the map goes: the script of the country has to be running by then.
static uint64_t hurry_until, passes_until, pieces_until, covered_until;
static int closing, away;
static void start(const Look *now) {
  start_country = now->country, start_item = now->countries[now->country].stages[now->shown[now->chosen]].item, start_wanted = 1, start_waits = from_state = now->screen == IN_STATE, sound = 3;
}
static void accept(Look *now) {
  if (now->chosen >= now->count) return;
  if (now->countries[now->country].stages[now->shown[now->chosen]].kind == KIND_MISSION) now->box = 1, now->back = 0, sound = 3;
  else start(now);
}
int map_screens_starts(uint32_t map) {
  if (!start_wanted || start_waits) return 0;
  wr32(map + AT_COUNTRY, (uint32_t)start_country);
  return 1;
}
int map_screens_places(uint32_t map) {
  start_wanted = 0;
  const uint32_t count = rd32(map + AT_COUNT);
  for (uint32_t i = 0; i < count && i < MOST; i++) {
    if (rd32(map + AT_ITEMS + 4 * i) != (uint32_t)start_item) continue;
    const uint32_t top = i + GAME_ROWS <= count ? i : count > GAME_ROWS ? count - GAME_ROWS : 0;
    wr32(map + AT_TOP, top), wr32(map + AT_ROW, i - top);
    started = 1, globe_goes = 2;
    goes_at = host_nanoseconds() + (from_state ? SCRIPT_NS : 0);
    return 1;
  }
  fprintf(stderr, "map: stage %d of country %d isn't on the game's list, so it isn't started\n", start_item, start_country);
  return 0;
}
// The globe's object: the country it is at, the step its function is at, and that function, as C++ keeps one.
enum { GLOBE_COUNTRY = 1144, GLOBE_STEP = 1664, GLOBE_DOES = 1980, WITH_A_LIST = 0x803dbb28, ASKS_TITLE = 0x803dbf38, STEP_TELLS = 1, STEP_GOES = 10 };  // It tells the game the country, then goes.
// What it goes through between one thing and another, of which only the pieces coming in make sounds: the names and the
// panel of a country coming in, which half way don't look right any faster, so they are there at once. The rest goes several
// times as fast in a modern game.
static const uint32_t transitions[] = {0x803d7e9c, 0x803d8b20, 0x803d86e4, 0x803d8740, 0x803d8128, 0x803d8248, 0x803d8394, 0x803d8494, 0x803d856c, 0x803d8664, 0x803d8d6c, 0x803d8ea4};
// Whether the notice to go back to the title screen is there. The game's own goes on unseen under the port's: a second to
// come in, a third for the flash of what is chosen and a second and a half to go, with the globe held still until then.
static int notice_unseen;
static void globe_passes(uint32_t globe) {
  notice_unseen = 0;
  if (!video_settings_modern()) return;
  const uint32_t does = rd32(globe + GLOBE_DOES + 8), step = rd32(globe + GLOBE_STEP);
  notice_unseen = does == ASKS_TITLE && step >= 10 && step < 32;
  for (unsigned i = 0; i < sizeof transitions / sizeof *transitions; i++) {
    if (does != transitions[i]) continue;
    passes_until = host_nanoseconds() + ALIVE_NS;
    if (i < 4) pieces_until = passes_until;
  }
}
void map_screens_globe(uint32_t globe) {
  globe_passes(globe);
  if (!globe_goes || (globe_goes == 1 && host_nanoseconds() < goes_at)) return;
  globe_goes--;
  wr32(globe + GLOBE_COUNTRY, (uint32_t)start_country), wr32(globe + GLOBE_STEP, globe_goes ? STEP_TELLS : STEP_GOES);
  wr32(globe + GLOBE_DOES, 0), wr32(globe + GLOBE_DOES + 4, ~0u), wr32(globe + GLOBE_DOES + 8, WITH_A_LIST);
}
int map_screens_closes(void) { const int what = closing; closing = 0; return what; }
int map_screens_away(int set) { if (set >= 0) away = set; return away; }
int map_screens_returns(void) { const uint64_t since = hurry_until > pieces_until ? hurry_until : pieces_until; return since && host_nanoseconds() < since + 600000000ull; }
static int hurries(uint64_t until) { return until && host_nanoseconds() < until; }
int map_screens_hurries(void) { return hurries(hurry_until) || hurries(pieces_until); }
static uint32_t as_word(float f) { uint32_t word; memcpy(&word, &f, sizeof word); return word; }
// The next layer the game asks about goes several times as fast: the flash of what is chosen on the title screen and the
// ways out of it and of the options, two thirds of a second each with nothing else to do.
static int quickens, steps, unseen;
void map_screens_quickens(void) { quickens = 1; }
// While this is on, what is asked about is a screen under one of the port's: a stage's pause menu, whose own takes most of a
// second to come in and as long to go, and neither answers nor opens again until then.
void map_screens_unseen(int is) { unseen = is; }
// And while this is, one that is seen and only goes faster: a town's, as it comes in and once a place is chosen.
void map_screens_steps(int is) { steps = is && video_settings_modern(); }
void map_screens_layer(uint32_t layer) {
  enum { FRAME = 144, FRAME_BEFORE = 148, LAST = 160, QUICKER = 2 };  // Numbers with a point.
  const int ends = map_screens_hurries() || hurries(covered_until) || save_select_hurries() || unseen || notice_unseen;  // Or only goes faster, as it is seen.
  const int quick = quickens || steps;
  quickens = 0;
  if ((!ends && !quick && !hurries(passes_until)) || !host(layer)) return;
  // The one before it, as the last itself is where the next thing it can do starts.
  const float last = as_float(rd32(layer + LAST)) - 1, at = as_float(rd32(layer + FRAME)), to = ends ? last : fminf(last, at + QUICKER * 60 / video_settings_frame_rate());
  if (last > 0 && last < 10000 && at < last) wr32(layer + FRAME, as_word(to)), wr32(layer + FRAME_BEFORE, as_word(to));
}

static void lost(void) { atomic_store(&alive_at, 0), atomic_store(&goes_until, 0), atomic_store(&hides_until, 0), atomic_store(&asks_until, 0), atomic_store(&notice_until, 0), unlit = start_wanted = started = globe_goes = closing = notice_unseen = 0, hurry_until = passes_until = pieces_until = covered_until = 0; }
STATE_KEEP(map_screens) { state_after_load(lost); }

// Going back from the map, the globe's object asks whether to go to the title screen: the steps it
// is at meanwhile, and which of the two is chosen, or neither yet.
void map_screens_asks(uint32_t globe, uint32_t pad) {
  enum { ASK_CHOICE = 1172, OPENS = 10, CHOOSES = 21, FLASHES = 22, CLOSES = 30, CLOSED = 32, READS = 100, READ = 111, YES = 0, NO = 1 };
  static uint32_t held;
  static float last_x, last_y;
  static uint64_t asked_at;
  const uint64_t time = host_nanoseconds();
  uint32_t at = rd32(globe + GLOBE_STEP);
  if (!video_settings_modern()) return;
  if (!at || (at >= READS && at <= READ)) at = OPENS;  // While the game reads its own from the disc, the port's is there already.
  if (at >= OPENS && at <= CLOSED) atomic_store(&notice_until, time + ALIVE_NS);
  if (at < OPENS || at > CLOSES) { atomic_store(&asks_until, 0); return; }
  if (at == CLOSES) { atomic_store(&asks_until, 0); return; }
  atomic_store(&asks_until, time + ALIVE_NS);
  const int fresh = time - asked_at > ALIVE_NS;
  asked_at = time;
  Look now = look;
  now.screen = IN_NOTICE, now.language = options_menu_language(), now.box = 0, now.pointed = -1;
  static int accepts;  // What is pressed as the game's own opens is kept until it can be told.
  if (fresh) held = ~0u, now.back = 1, accepts = 0;
  if (at < FLASHES && !accepts) {
    PlayerState player;
    input_snapshot(0, &player);
    if (player.sticks[0] < -0.6f) player.buttons |= BUTTON_LEFT;
    if (player.sticks[0] > 0.6f) player.buttons |= BUTTON_RIGHT;
    const uint32_t pressed = player.buttons & ~held;
    held = player.buttons;
    float x, y;
    const int there = mouse_pointer_at(&x, &y);
    atomic_store(&over_mouse, mouse_pointer_shown());
    const int moved = there && !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f), click = there && (pressed & BUTTON_A);
    if (there) last_x = x, last_y = y;
    const Places p = places();
    if (there) x *= p.wide / 640, y *= 1024 / 480.0f;
    int on = -1;
    for (int i = 0; there && i < 2; i++) if (inside(ask_button(&p, i), x, y)) on = i;
    const int was = now.back;
    if (on >= 0 && (moved || click)) now.back = on;
    if (pressed & (BUTTON_LEFT | BUTTON_RIGHT | BUTTON_UP | BUTTON_DOWN)) now.back = !now.back;
    if (now.back != was) sound = 1;
    accepts = pressed & BUTTON_A && (!there || on >= 0);
    if (pressed & BUTTON_B) now.back = NO, accepts = 1;
  }
  if (at == CHOOSES && pad && host(pad)) {
    wr32(globe + ASK_CHOICE, (uint32_t)(now.back ? NO : YES));
    wr32(pad + PAD_PRESSED, accepts ? PRESSED_A : 0);
  }
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
}
int map_screens_notice(void) { return host_nanoseconds() < atomic_load(&notice_until); }
static int asking(uint64_t now) { return now < atomic_load(&asks_until); }

static int language_now(void) { return options_menu_language(); }

void map_screens_frame(uint32_t map, uint32_t pad, int doing) {
  static uint32_t held;
  static uint64_t repeat_at;
  static unsigned frames;
  static float last_x, last_y;
  static int target = -1, tries, accepting;
  const uint64_t time = host_nanoseconds();
  if (!video_settings_modern()) { lost(); return; }
  super_sonic_prepares();
  const int page = doing == MAP_PAGES ? (int)rd32(map + AT_PAGE) : 0;
  const int screen = doing != MAP_PAGES ? IN_LIST : page == PAGE_EXTRAS ? IN_EXTRAS : page == PAGE_STATE ? IN_STATE : NOWHERE;
  static uint64_t called_at, page_at;
  static int last_screen;
  if (time - called_at > 1000000000ull) started = 0;
  called_at = time;
  if (started) {  // Until the game has gone to the stage there is nothing to see or to choose here.
    atomic_store(&alive_at, 0), atomic_store(&hides_until, time + ALIVE_NS), unlit = 0;
    if (pad && host(pad)) wr32(pad + PAD_PRESSED, 0);
    if (time >= goes_at) wr32(map + AT_STATE, STARTS_IT);
    return;
  }
  static uint64_t map_since;
  if (screen != NOWHERE) map_since = time;
  if (start_wanted && start_waits) {  // From the overall status the game goes back to the map first, as the stages' scripts are run from there.
    atomic_store(&alive_at, 0), atomic_store(&hides_until, time + ALIVE_NS), unlit = 0;
    if (pad && host(pad)) wr32(pad + PAD_PRESSED, screen == IN_STATE ? PRESSED_R : 0);
    if (time - map_since > MAP_BACK_NS) start_waits = 0;
    return;
  }
  if (screen == NOWHERE) {
    // Their page takes a while to go, with the map already there again.
    const uint64_t goes = last_screen == IN_EXTRAS ? EXTRAS_GO_NS : PAGE_GOES_NS;  // The extras' sheets are the map's names' too.
    if (page_at && time - page_at < goes) atomic_store(&goes_until, page_at + goes);
    atomic_store(&alive_at, 0), unlit = 0;
    return;
  }
  covered_until = time + ALIVE_NS;  // Theirs isn't seen, so nothing it does is waited for.
  if (doing == MAP_PAGES) page_at = time, last_screen = screen;
  atomic_store(&hides_until, time + ALIVE_NS);
  // The list waits the same way to come in and, once it has been in use, to go.
  static uint64_t used_at, waited_at;
  static int going;
  if (doing == MAP_LIST) used_at = time;
  if (doing == MAP_LIST_OPENS) {
    if (time - waited_at > ALIVE_NS) going = time - used_at < ALIVE_NS;
    waited_at = time;
    if (going) {  // Mine has gone as soon as it is left, and the map's own panel comes back at once.
      going = 0, closing = 1, hurry_until = time + HURRY_NS;
      atomic_store(&alive_at, 0), atomic_store(&hides_until, time + 50000000ull);  // Until the game's own is put away.
      return;
    }
  }
  // On its way out, or accepted, there is nothing more to choose: mine goes, and theirs stays unseen until it has gone.
  if (doing == MAP_LEAVES || (rd8(map + AT_FLAGS) & (doing == MAP_LIST ? LIST_LEAVING : doing == MAP_PAGES ? PAGE_ACCEPTED : 0))) { atomic_store(&alive_at, 0); return; }
  Look now = look;
  const int fresh = time - atomic_load(&alive_at) > ALIVE_NS || now.screen != screen;
  now.screen = screen, now.language = language_now();
  now.names = stage_names_ready(now.language);
  if (fresh) now.filter = ALL, now.in_stages = 0, now.pointed = -1, now.box = 0, target = -1, held = ~0u, frames = 0, accepting = 0;
  if (frames++ % 20 == 0) read_countries(&now);
  int moved_list = 0, top = 0, row = 0;
  if (screen == IN_LIST) {
    const int country = (int)rd32(map + AT_COUNTRY), count = (int)rd32(map + AT_COUNT);
    if (country < 0 || country >= COUNTRIES || count < 0 || count > MOST) return;
    if (country != now.country && !fresh) now.filter = ALL;
    now.country = country, now.count = count;
    for (int i = 0; i < count; i++) { const uint32_t item = rd32(map + AT_ITEMS + 4 * (uint32_t)i); now.shown[i] = item < MOST ? (int)item : 0; }
    top = (int)rd32(map + AT_TOP), row = (int)rd32(map + AT_ROW);
    now.chosen = top >= 0 && row >= 0 && top + row < count ? top + row : 0;
  } else {
    int choice = (int)rd32(map + AT_CHOICE);
    if (choice < 0) choice = 0;
    if (screen == IN_STATE) {
      if (choice >= COUNTRIES) choice = 0;
      if (!now.countries[choice].open) choice = next_country(&now, choice, 1);
      if (choice != now.country || fresh) now.chosen = 0, now.filter = ALL;
      now.country = choice, now.count = 0;
      for (int i = 0; i < now.countries[choice].count; i++) if (now.countries[choice].stages[i].open) now.shown[now.count++] = i;
      if (now.chosen >= now.count) now.chosen = 0;
    } else {
      if (fresh) choice = last_extra;  // Back from one of them, that is the one chosen.
      now.country = 0, now.chosen = choice < EXTRAS ? choice : 0;
      if (fresh) wr32(map + AT_CHOICE, (uint32_t)now.chosen);
    }
  }

  if (pad && host(pad) && !options_menu_over_map() && doing != MAP_LIST_OPENS) {
    PlayerState player;
    input_snapshot(0, &player);
    if (player.sticks[0] < -0.6f) player.buttons |= BUTTON_LEFT;
    if (player.sticks[0] > 0.6f) player.buttons |= BUTTON_RIGHT;
    if (player.sticks[1] < -0.6f) player.buttons |= BUTTON_DOWN;
    if (player.sticks[1] > 0.6f) player.buttons |= BUTTON_UP;
    uint32_t pressed = player.buttons & ~held, game = rd32(pad + PAD_PRESSED);
    held = player.buttons;
    // Held up or down, it goes on by itself, faster than the game's.
    const uint32_t ways = BUTTON_UP | BUTTON_DOWN;
    if (pressed & ways) repeat_at = time + 330000000ull;
    else if ((player.buttons & ways) && time > repeat_at) pressed |= player.buttons & ways, repeat_at = time + 70000000ull;
    float x, y;
    const int there = mouse_pointer_at(&x, &y);
    atomic_store(&over_mouse, mouse_pointer_shown());
    const int moved = there && !fresh && (fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f), click = there && (pressed & BUTTON_A);
    if (there) last_x = x, last_y = y;
    const Places p = places();
    if (there) x *= p.wide / 640, y *= 1024 / 480.0f;
    int pointed = -1, clicked = 0;
    const int up = (pressed & BUTTON_UP) != 0, down = (pressed & BUTTON_DOWN) != 0, left = (pressed & BUTTON_LEFT) != 0, right = (pressed & BUTTON_RIGHT) != 0;
    uint32_t give = game & ~(uint32_t)PRESSED_WAYS;
    if (now.box) {
      give = 0, pointed = now.pointed;
      int on = -1;
      for (int i = 0; there && i < 2; i++) if (inside(box_button(&p, i), x, y)) on = i;
      const int was = now.back;
      if (on >= 0 && (moved || click)) now.back = on;
      if (left || right || up || down) now.back = !now.back;
      if (now.back != was) sound = 1;
      if (pressed & BUTTON_B || (pressed & BUTTON_A && (there ? on == 1 : now.back))) now.box = 0, sound = 4;
      else if (pressed & BUTTON_A && (!there || on == 0)) start(&now);
    } else if (screen != IN_EXTRAS) {
      for (int i = 0; there && i < COUNTRIES; i++) if (inside(region_box(&p, i), x, y) && now.countries[i].open) pointed = i;
      int list[MOST];
      const int count = listed(&now, list);
      int at = 0;
      for (int i = 0; i < count; i++) if (list[i] == now.chosen) at = i;
      const int first = first_row(at, count);
      const int stages = screen == IN_LIST || now.in_stages;
      for (int i = 0; there && i < ROWS && first + i < count; i++) {
        if (!inside((Box){row_box(&p, i).x, row_box(&p, i).y, row_box(&p, i).w, ROW_STEP}, x, y)) continue;
        // At the ends, the row beside one that is out of sight isn't chosen by passing over it, or the list would run.
        const int runs = (i == 0 && first > 0) || (i == ROWS - 1 && first + ROWS < count);
        if ((moved && !runs) || click) { if (now.chosen != list[first + i]) now.chosen = list[first + i], sound = 1; if (screen == IN_STATE && click) now.in_stages = 1; }
        clicked |= click;
      }
      if (click) for (int i = 0; i < FILTERS; i++) if (inside(tab_box(&p, i), x, y) && i != now.filter) filter_from(&now, i);
      if (pressed & (BUTTON_CLASSIC_L | BUTTON_CLASSIC_R) && stages) {
        for (int i = 1, by = pressed & BUTTON_CLASSIC_L ? FILTERS - 1 : 1; i < FILTERS; i++) {
          const int was = now.filter;
          filter_from(&now, (now.filter + by * i) % FILTERS);
          if (now.filter != was) break;
        }
      }
      if (stages && (up || down)) step(&now, up ? -1 : 1);
      give &= ~(uint32_t)PRESSED_A;  // What is accepted is started from here, and a click is only on what is under it.
      if (screen == IN_LIST) {
        if (click && pointed >= 0 && pointed != now.country) target = pointed, tries = 0;
        if (left) give |= PRESSED_LEFT;
        if (right) give |= PRESSED_RIGHT;
        if (target < 0 && (clicked || (pressed & BUTTON_A && !there))) accept(&now);
        if (left || right || target == now.country || ++tries > 400) target = -1;
        if (target >= 0) {  // The game goes from one country to the next: the short way round.
          int ahead = 0;
          for (int c = now.country; c != target && ahead < COUNTRIES; ahead++) c = next_country(&now, c, 1);
          int back = 0;
          for (int c = now.country; c != target && back < COUNTRIES; back++) c = next_country(&now, c, -1);
          give = (give & ~(uint32_t)(PRESSED_A | PRESSED_B)) | (ahead <= back ? PRESSED_RIGHT : PRESSED_LEFT);
        }
      } else {
        int country = now.country;
        if (click && pointed >= 0) country = pointed, now.in_stages = 0;
        else if (!now.in_stages && (up || down)) country = next_country(&now, country, up ? -1 : 1);
        else if (!now.in_stages && ((pressed & BUTTON_A && !there) || right)) now.in_stages = 1, sound = 3;
        else if (clicked || (now.in_stages && pressed & BUTTON_A && !there)) accept(&now);
        else if (now.in_stages && (pressed & BUTTON_B || left)) now.in_stages = 0, sound = 1;
        if (now.in_stages || pressed & BUTTON_B) give &= ~(uint32_t)PRESSED_B;
        if (country != now.country) {
          sound = 1, now.country = country, now.chosen = 0, now.filter = ALL, now.count = 0;
          for (int i = 0; i < now.countries[country].count; i++) if (now.countries[country].stages[i].open) now.shown[now.count++] = i;
          wr32(map + AT_CHOICE, (uint32_t)country);
        }
      }
    } else if (accepting > 0) {
      if (!unlit) give |= PRESSED_A, accepting = accepting > 40 ? 40 : accepting;
      if (!--accepting) unlit = 0;
    } else {
      for (int i = 0; there && i < EXTRAS; i++) if (inside(extra_box(&p, i), x, y)) pointed = i;
      int choice = now.chosen;
      if (pointed >= 0 && (moved || click)) choice = pointed;
      if (left || up) choice = (choice + EXTRAS - 1) % EXTRAS;
      if (right || down) choice = (choice + 1) % EXTRAS;
      if (choice != now.chosen) now.chosen = choice, wr32(map + AT_CHOICE, (uint32_t)choice), sound = 1, unlit = unlit ? unlit : 1;
      // The game only accepts an entry it has lit, which it hasn't always: it is lit now, or when
      // the screen has finished coming in, and accepted once it is.
      if (game & PRESSED_A && !(click && pointed < 0)) accepting = 400, unlit = 2;
      give &= ~(uint32_t)PRESSED_A;
    }
    // The game may read the same press a little later, when it isn't for what was gone back from any more.
    static uint64_t back_at;
    if (now.box != look.box || (screen == IN_STATE && now.in_stages != look.in_stages)) back_at = time;
    if (time - back_at < 150000000ull) give &= ~(uint32_t)(PRESSED_A | PRESSED_B);
    if (screen != IN_LIST && !now.box) {
      // The shoulder buttons go to another page, unless they are the list's here.
      const int among = screen == IN_STATE && now.in_stages;
      if (among) give &= ~(uint32_t)(PRESSED_L | PRESSED_R);
      for (int i = 0; click && i < 2; i++) {
        if (!inside(corner_box(&p, i), x, y)) continue;
        if (!among) give |= i ? PRESSED_R : PRESSED_L; else if (!i) now.in_stages = 0, sound = 1;
      }
    }
    now.pointed = pointed;
    if (screen == IN_EXTRAS) last_extra = now.chosen;
    moved_list = screen == IN_LIST;
    if (give != game) wr32(pad + PAD_PRESSED, give);
  }
  if (moved_list && now.chosen != top + row && now.count) {
    top = now.chosen < now.count - GAME_ROWS ? now.chosen : now.count > GAME_ROWS ? now.count - GAME_ROWS : 0;
    wr32(map + AT_TOP, (uint32_t)top), wr32(map + AT_ROW, (uint32_t)(now.chosen - top));
  }
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
  atomic_store(&alive_at, time);
}

int map_screens_hides(void) { return video_settings_modern() && host_nanoseconds() < atomic_load(&hides_until); }
int map_screens_goes(void) { return video_settings_modern() && host_nanoseconds() < atomic_load(&goes_until); }
int map_screens_showing(void) { return host_nanoseconds() - atomic_load(&alive_at) < ALIVE_NS || map_screens_notice(); }
int map_screens_covers(void) { return map_screens_showing() || map_screens_hides(); }
int map_screens_mouse(void) { return map_screens_covers() && atomic_load(&over_mouse); }

// ---- The drawing, on the picture's thread. ----

enum { PANELS, REGIONS = PANELS + 3, ROWS_DARK = REGIONS + COUNTRIES * 2, ROWS_BRIGHT = ROWS_DARK + MOST, TABS = ROWS_BRIGHT + MOST, DETAIL = TABS + FILTERS * 2, SUMMARY, MEDALS, CARDS, ABOUT = CARDS + EXTRAS * 2, CORNERS,
       KEYS = CORNERS + 2, BOX = KEYS + 2, BUTTONS, ASK = BUTTONS + 4, ASK_BUTTONS, SPRITES = ASK_BUTTONS + 4 };
static MenuSprite sprites[SPRITES];
static float scale;
static Look drawn;
static struct {
  uint64_t opened_at, last, chosen_at, country_at, focus_at, closed_at, filter_at, box_at;
  int screen, chosen, country, filter, in_stages, box;
  float grown[MOST], cards[EXTRAS], regions[COUNTRIES], scroll, bar, bar_y, fill, focus;
} move;

#define WHITE UI_RGBA(0xff, 0xff, 0xff, 0xff)
#define NAVY UI_RGBA(0x0c, 0x28, 0x90, 0xff)
#define BLUE UI_RGBA(0x1c, 0x4c, 0xdc, 0xff)
#define PALE UI_RGBA(0xb4, 0xdc, 0xff, 0xff)
#define EDGE UI_RGBA(0x04, 0x14, 0x48, 0xff)
#define GOLD UI_RGBA(0xff, 0xdc, 0x6c, 0xff)

static UiCanvas *renew(int which, uint64_t key, float w, float h) { return menu_sprite_renew(&sprites[which], key * 8 + (uint64_t)drawn.language, w, h, scale); }
static void lay(UiCanvas *to, int which, float x, float y, float size, float alpha, float light) { menu_sprite_lay(to, &sprites[which], x, y, scale, size, alpha, light); }
static const char *say(MapWord word) { return map_words[word][drawn.language]; }
static float words(UiCanvas *c, float x, float y, const char *text, float size, float most, int align, uint32_t color, uint32_t outline) {
  return menu_words(c, x, y, text, size, most, align, color, outline, outline ? size * 0.075f : 0, drawn.language == WORDS_JAPANESE);
}
static const char *const country_names[COUNTRIES] = {"APOTOS", "MAZURI", "HOLOSKA", "SPAGONIA", "CHUN-NAN", "SHAMAR", "ADABAT", "EGGMANLAND"};

// What a stage's name is without what it is, which its mark says: "Acto II: Calles bañadas por la luna", "JEFE FINAL [Egg Beetle]".
static void split_name(const Stage *s, int country, char *mark, size_t mark_size, char *name, size_t name_size) {
  const char *full = stage_name(country, s->item), *from = full;
  size_t bytes = strlen(full);
  snprintf(mark, mark_size, "%s", say(s->kind == KIND_MISSION ? MAP_MISSION : s->kind == KIND_BOSS ? MAP_BOSS : MAP_ACT));
  if (s->kind == KIND_ACT) {
    const char *end = strchr(full, ':');
    if (end) {
      const char *number = end;
      while (number > full && number[-1] != ' ') number--;
      snprintf(mark, mark_size, "%s %.*s", say(MAP_ACT), (int)(end - number), number);
      from = end + 1;
    } else if (!strncmp(full, "Act", 3) && full[3] >= '1' && full[3] <= '9') snprintf(mark, mark_size, "%s %c", say(MAP_ACT), full[3]), from = full + 4;  // In Japanese.
    while (*from == ' ') from++;
    bytes = strlen(from);
  } else if (s->kind == KIND_BOSS) {
    const char *open = strchr(full, '['), *close = open ? strchr(open, ']') : 0;
    if (!open && (open = strstr(full, "『"))) open += strlen("『"), close = strstr(open, "』"); else if (open) open++;
    if (open && close) {
      while (*open == ' ') open++;
      while (close > open && close[-1] == ' ') close--;
      from = open, bytes = (size_t)(close - open);
    }
  }
  snprintf(name, name_size, "%.*s", (int)bytes, bytes ? from : "-");
}
static void time_words(int time, char *out, size_t size) { snprintf(out, size, "%d'%02d\"%03d", time / 60000, time / 1000 % 60, time % 1000); }

static uint64_t key_of(const void *data, size_t size, int more) { return menu_hash(&more, sizeof more, menu_hash(data, size, 0xcbf29ce484222325ull)); }

// A pane of glass, with its name on a tongue over its top.
static void paint_panel(UiCanvas *c, float w, float h, const char *title) {
  const float t = HEAD_HIGH / 2.0f;
  ui_fill_box(c, 2, t, w - 4, h - t - 2, 14, UI_RGBA(0x0c, 0x3c, 0x9c, 0xc4), UI_RGBA(0x03, 0x12, 0x46, 0xe4));
  for (int i = 0; i < 9; i++) ui_line_box(c, 6 + (float)i * 2, t + 4 + (float)i * 2, w - 12 - (float)i * 4, h - t - 10 - (float)i * 4, 11, 2.2f, UI_RGBA(0x1c, 0x84, 0xff, (uint32_t)(0x90 * (1 - i / 9.0f) * (1 - i / 9.0f))));
  ui_line_box(c, 2, t, w - 4, h - t - 2, 14, 3, UI_RGBA(0x84, 0xd8, 0xff, 0xff));
  float half = fminf(w * 0.4f, 260);
  UiPoint rim[] = {{w / 2 - half - 26, 1}, {w / 2 + half + 26, 1}, {w / 2 + half, HEAD_HIGH - 1}, {w / 2 - half, HEAD_HIGH - 1}}, in[] = {{w / 2 - half - 20, 4}, {w / 2 + half + 20, 4}, {w / 2 + half - 2, HEAD_HIGH - 4}, {w / 2 - half + 2, HEAD_HIGH - 4}};
  ui_fill_shape(c, rim, 4, 1, UI_RGBA(0xa4, 0xe8, 0xff, 0xff), UI_RGBA(0x4c, 0xb0, 0xff, 0xff));
  ui_fill_shape(c, in, 4, 1, UI_RGBA(0x24, 0x7c, 0xe8, 0xff), UI_RGBA(0x06, 0x2c, 0x84, 0xff));
  words(c, w / 2, HEAD_HIGH / 2.0f, title, 27, half * 2 - 20, UI_ALIGN_CENTER, WHITE, EDGE);
}
static void paint_plate(UiCanvas *c, Box b, int bright, float radius) { menu_plate(c, b.x, b.y, b.w, b.h, radius, bright); }
// The best rank of an act or a boss. A mission has none in the game, which only keeps whether it was done: that is a mark.
static void paint_rank(UiCanvas *c, const Stage *s, float x, float y, float high) {
  if (s->kind != KIND_MISSION) { map_art_rank(c, s->rank, x, y, high); return; }
  const float r = high * 0.36f;
  for (int i = 0; i < 2; i++) {
    const uint32_t color = i ? UI_RGBA(0x7c, 0xf4, 0xa4, 0xff) : UI_RGBA(0x0c, 0x4c, 0x34, 0xff);
    const float wide = high * (i ? 0.17f : 0.29f);
    ui_line(c, x - r, y + r * 0.05f, x - r * 0.28f, y + r * 0.72f, wide, color), ui_line(c, x - r * 0.28f, y + r * 0.72f, x + r, y - r * 0.72f, wide, color);
  }
}
static void paint_medals(UiCanvas *c, float x, float y, float r, float gap, int when, int have, int most, int bright) {
  for (int i = 0; i < most; i++) {
    const float at = x + (float)i * gap;
    if (i < have) badge_medal(c, when == ART_NIGHT ? BADGE_SUN : BADGE_MOON, at, y, r);
    else ui_line_box(c, at - r, y - r, 2 * r, 2 * r, r, r * 0.22f, bright ? UI_RGBA(0x1c, 0x4c, 0xb0, 0xff) : UI_RGBA(0x7c, 0xa8, 0xe4, 0xff));
  }
}

static void draw_region(int i, int bright, float w) {
  const Country *country = &drawn.countries[i];
  int done = 0, golds = 0;
  for (int j = 0; j < country->count; j++) done += country->stages[j].cleared, golds += country->stages[j].rank == 3;
  const int about[] = {i, bright, done, golds, country->open};
  UiCanvas *c = renew(REGIONS + i * 2 + bright, key_of(about, sizeof about, 0), w, REGION_HIGH);
  if (!c) return;
  paint_plate(c, (Box){1, 1, w - 2, REGION_HIGH - 2}, bright, 10);
  map_art_sign(c, country->open ? i : -1, 30, REGION_HIGH / 2.0f, 20);
  char text[16];
  snprintf(text, sizeof text, "%d/%d", done, country->count);
  const float right = country->open ? words(c, w - 14, REGION_HIGH / 2.0f + 1, text, 20, 0, UI_ALIGN_RIGHT, bright ? BLUE : done == country->count ? GOLD : PALE, 0) + 22 : 14;
  words(c, 60, REGION_HIGH / 2.0f + 1, country->open ? country_names[i] : say(MAP_LOCKED), 28, w - 60 - right, UI_ALIGN_LEFT, bright ? NAVY : country->open ? WHITE : UI_RGBA(0x7c, 0x94, 0xc4, 0xff), bright ? 0 : EDGE);
}

static void draw_row(int place, int number, int bright, float w) {
  const Stage *s = &drawn.countries[drawn.country].stages[drawn.shown[place]];
  const int more[] = {drawn.country, number, bright, drawn.names, drawn.screen};
  UiCanvas *c = renew((bright ? ROWS_BRIGHT : ROWS_DARK) + place, key_of(s, sizeof *s, (int)key_of(more, sizeof more, 0)), w, ROW_HIGH);
  if (!c) return;
  const float y = ROW_HIGH / 2.0f, narrow = w < 700;
  char mark[48], name[200], text[32];
  split_name(s, drawn.country, mark, sizeof mark, name, sizeof name);
  paint_plate(c, (Box){1, 1, w - 2, ROW_HIGH - 2}, bright, 8);
  map_art_when(c, s->when, 26, y, 15);
  snprintf(text, sizeof text, "%02d", number);
  words(c, 67, y + 1, text, 25, 0, UI_ALIGN_CENTER, bright ? NAVY : PALE, 0);
  static const uint32_t marks[3][3] = {{UI_RGBA(0x2c, 0xa4, 0xff, 0xff), UI_RGBA(0x0c, 0x50, 0xd4, 0xff), UI_RGBA(0xb4, 0xe8, 0xff, 0xff)}, {UI_RGBA(0xf4, 0x4c, 0x44, 0xff), UI_RGBA(0x9c, 0x0c, 0x24, 0xff), UI_RGBA(0xff, 0xb4, 0xa4, 0xff)},
                                       {UI_RGBA(0x5c, 0x48, 0x1c, 0xff), UI_RGBA(0x34, 0x24, 0x0c, 0xff), GOLD}};
  const int kind = s->kind > KIND_MISSION ? KIND_MISSION : s->kind;
  const float left = 92, wide = narrow ? 92 : 116;
  ui_fill_box(c, left, 8, wide, ROW_HIGH - 16, 6, marks[kind][0], marks[kind][1]), ui_line_box(c, left, 8, wide, ROW_HIGH - 16, 6, 1.8f, marks[kind][2]);
  words(c, left + wide / 2, y, mark, 19, wide - 10, UI_ALIGN_CENTER, kind == KIND_MISSION ? GOLD : WHITE, 0);
  float right = w - 16;
  if (s->cleared || s->rank) paint_rank(c, s, right - 10, y, 34);
  right -= 34;
  if (s->most) paint_medals(c, right - 10 - 22 * (float)(s->most - 1), y, 9, 22, s->when, s->medals, s->most, bright);
  right -= narrow && drawn.screen != IN_STATE ? 66 : 74;
  if (drawn.screen == IN_STATE && !narrow) {
    if (s->time) time_words(s->time, text, sizeof text); else snprintf(text, sizeof text, "-'--\"---");
    words(c, right, y + 1, text, 23, 0, UI_ALIGN_RIGHT, bright ? NAVY : PALE, 0), right -= 118;
  }
  words(c, left + wide + 14, y + 1, name, 25, right - left - wide - 22, UI_ALIGN_LEFT, bright ? NAVY : s->cleared ? WHITE : UI_RGBA(0xd4, 0xe4, 0xff, 0xff), bright ? 0 : EDGE);
}

static void draw_tab(int i, int on, float w) {
  static const MapWord tabs[FILTERS] = {MAP_ALL, MAP_ACTS, MAP_MISSIONS};
  UiCanvas *c = renew(TABS + i * 2 + on, (uint64_t)(i * 2 + on + 1), w, TAB_HIGH);
  if (!c) return;
  UiPoint q[] = {{12, 1}, {w - 2, 1}, {w - 12, TAB_HIGH - 1}, {2, TAB_HIGH - 1}};
  ui_fill_shape(c, q, 4, 1, on ? WHITE : UI_RGBA(0x1c, 0x4c, 0xac, 0xe0), on ? UI_RGBA(0x8c, 0xc8, 0xff, 0xff) : UI_RGBA(0x08, 0x24, 0x68, 0xe0));
  ui_line(c, 4, TAB_HIGH - 2, w - 12, TAB_HIGH - 2, 3, on ? WHITE : UI_RGBA(0x4c, 0x94, 0xec, 0xff));
  words(c, w / 2, TAB_HIGH / 2.0f, say(tabs[i]), 22, w - 34, UI_ALIGN_CENTER, on ? NAVY : PALE, 0);
}

static float paragraph(UiCanvas *c, float x, float y, float w, float size, const char *text, uint32_t color) {  // In two lines at most.
  UiTextStyle style = {.size = size, .bold = 1, .japanese = drawn.language == WORDS_JAPANESE};
  if (ui_text_width(text, &style) <= w || drawn.language == WORDS_JAPANESE) { words(c, x, y, text, size, w, UI_ALIGN_LEFT, color, EDGE); return y + size * 1.15f; }
  char line[200];
  size_t cut = 0;
  for (size_t i = 1; text[i]; i++) {
    if (text[i] != ' ' || i >= sizeof line) continue;
    snprintf(line, sizeof line, "%.*s", (int)i, text);
    if (ui_text_width(line, &style) <= w) cut = i; else break;
  }
  if (!cut) { words(c, x, y, text, size, w, UI_ALIGN_LEFT, color, EDGE); return y + size * 1.15f; }
  snprintf(line, sizeof line, "%.*s", (int)cut, text);
  words(c, x, y, line, size, w, UI_ALIGN_LEFT, color, EDGE);
  words(c, x, y + size * 1.1f, text + cut + 1, size, w, UI_ALIGN_LEFT, color, EDGE);
  return y + size * 2.25f;
}
static void paint_heading(UiCanvas *c, float x, float y, float w, const char *text) { words(c, x, y, text, 20, w, UI_ALIGN_LEFT, UI_RGBA(0x7c, 0xdc, 0xff, 0xff), 0); }

// The chosen stage: its view, the best rank and time, and what was found in it.
enum { DETAIL_TOP = 32 };
static void draw_detail(float w, float h) {
  const Stage *s = &drawn.countries[drawn.country].stages[drawn.shown[drawn.chosen]];
  UiCanvas *c = renew(DETAIL, key_of(s, sizeof *s, drawn.country * 2 + drawn.names), w, h);
  if (!c) return;
  char mark[48], name[200], text[32];
  split_name(s, drawn.country, mark, sizeof mark, name, sizeof name);
  const float m = 18, view = w * 0.56f, side = m + view + 10, room = w - side - m;
  float y = DETAIL_TOP;
  map_art_view(c, drawn.country, s->when, m, y, view, 172);
  words(c, side + room / 2, y + 18, say(s->kind == KIND_MISSION ? MAP_MISSION : MAP_RANK), 24, room, UI_ALIGN_CENTER, GOLD, EDGE);
  if (s->cleared || s->rank) paint_rank(c, s, side + room / 2, y + 102, 142); else words(c, side + room / 2, y + 98, "-", 90, 0, UI_ALIGN_CENTER, UI_RGBA(0x5c, 0x84, 0xc4, 0xff), 0);
  y += 198;
  paint_heading(c, m, y, w - 2 * m, mark);
  paragraph(c, m, y + 31, w - 2 * m, 28, name, WHITE);
  y += 100;
  ui_fill_box(c, m, y, w - 2 * m, 48, 9, UI_RGBA(0x03, 0x10, 0x3c, 0xd8), UI_RGBA(0x06, 0x24, 0x64, 0xd8)), ui_line_box(c, m, y, w - 2 * m, 48, 9, 2, UI_RGBA(0x4c, 0x9c, 0xec, 0xff));
  const float label = words(c, m + 14, y + 25, say(MAP_RECORD), 22, w * 0.36f, UI_ALIGN_LEFT, UI_RGBA(0x7c, 0xdc, 0xff, 0xff), 0);
  if (s->time) time_words(s->time, text, sizeof text); else snprintf(text, sizeof text, "%s", say(MAP_NO_RECORD));
  words(c, w - m - 14, y + 25, text, s->time ? 36 : 24, w - 2 * m - label - 42, UI_ALIGN_RIGHT, s->time ? WHITE : UI_RGBA(0x9c, 0xb8, 0xe4, 0xff), 0);
  y += 70;
  if (s->most) paint_heading(c, m, y, w - 2 * m, say(MAP_MEDALS)), paint_medals(c, m + 22, y + 36, 20, 54, s->when, s->medals, s->most, 0);
  y += 82;
  map_art_when(c, s->when, m + 17, y + 6, 17);
  if (s->when != ART_BOSS) words(c, m + 44, y + 7, say(s->when == ART_DAY ? MAP_WITH_SONIC : MAP_WITH_WEREHOG), 23, w - 2 * m - 44, UI_ALIGN_LEFT, WHITE, 0);
  else words(c, m + 44, y + 7, say(MAP_BOSS), 23, w - 2 * m - 44, UI_ALIGN_LEFT, WHITE, 0);
  y += 44;
  const uint32_t color = s->cleared ? UI_RGBA(0x7c, 0xf4, 0xa4, 0xff) : UI_RGBA(0xff, 0xc4, 0x7c, 0xff);
  if (s->cleared) ui_line(c, m + 6, y + 6, m + 14, y + 14, 5, color), ui_line(c, m + 14, y + 14, m + 29, y - 6, 5, color);
  else ui_line_box(c, m + 4, y - 7, 26, 26, 13, 4, color);
  words(c, m + 44, y + 7, say(s->cleared ? MAP_CLEARED : MAP_NOT_CLEARED), 23, w - 2 * m - 44, UI_ALIGN_LEFT, color, 0);
}

// What a country has, or how far each thing is.
typedef struct { int have, all; } Part;
static void parts_of(Part part[5]) {
  const Country *country = &drawn.countries[drawn.country];
  memset(part, 0, 5 * sizeof *part);
  for (int i = 0; i < country->count; i++) {
    const Stage *s = &country->stages[i];
    Part *done = &part[s->kind == KIND_MISSION ? 1 : 0], *medals = &part[s->when == ART_NIGHT ? 3 : 4];
    done->all++, done->have += s->cleared, part[2].all += s->kind != KIND_MISSION, part[2].have += s->rank == 3, medals->all += s->most, medals->have += s->medals;
  }
}
static Box part_box(float w, int i) { return (Box){18, DETAIL_TOP + 246 + (float)i * 53, w - 36, 12}; }
static void draw_summary(float w, float h) {
  Part part[5];
  parts_of(part);
  const int keys = pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now());
  UiCanvas *c = renew(SUMMARY, key_of(part, sizeof part, drawn.country * 128 + keys), w, h);
  if (!c) return;
  map_art_view(c, drawn.country, ART_DAY, 18, DETAIL_TOP, w - 36, 172);
  map_art_sign(c, drawn.country, 62, DETAIL_TOP + 172, 34);
  words(c, 108, DETAIL_TOP + 194, country_names[drawn.country], 32, w - 126, UI_ALIGN_LEFT, WHITE, EDGE);
  static const MapWord name[5] = {MAP_ACTS_CLEARED, MAP_MISSIONS_CLEARED, MAP_S_RANKS, MAP_SUNS, MAP_MOONS};
  for (int i = 0; i < 5; i++) {
    const Box b = part_box(w, i);
    char text[24];
    snprintf(text, sizeof text, "%d/%d", part[i].have, part[i].all);
    const float wide = words(c, b.x + b.w, b.y - 17, text, 23, 0, UI_ALIGN_RIGHT, part[i].all && part[i].have == part[i].all ? GOLD : WHITE, 0);
    words(c, b.x, b.y - 17, say(name[i]), 22, b.w - wide - 12, UI_ALIGN_LEFT, PALE, 0);
  }
  const float icon = pad_icons_draw(c, PAD_MENU_ACCEPT, 18, h - 52, 34);
  words(c, 30 + icon, h - 52, say(MAP_SEE), 23, w - 48 - icon, UI_ALIGN_LEFT, WHITE, 0);
}

static void draw_medals(float w) {
  const int both[] = {drawn.suns, drawn.moons};
  UiCanvas *c = renew(MEDALS, key_of(both, sizeof both, 0), w, 44);
  if (!c) return;
  const float each = (w - 10) / 2;
  for (int i = 0; i < 2; i++) {
    const float x = (float)i * (each + 10);
    char text[16];
    ui_fill_box(c, x + 1, 1, each - 2, 42, 21, UI_RGBA(0x04, 0x14, 0x4c, 0xe0), UI_RGBA(0x0c, 0x38, 0x8c, 0xe0)), ui_line_box(c, x + 1, 1, each - 2, 42, 21, 2.2f, UI_RGBA(0x9c, 0xdc, 0xff, 0xff));
    badge_medal(c, i ? BADGE_MOON : BADGE_SUN, x + 23, 22, 18);
    snprintf(text, sizeof text, "%d", both[i]);
    words(c, x + each - 18, 23, text, 30, each - 66, UI_ALIGN_RIGHT, WHITE, EDGE);
  }
}

static void draw_extra(int i, int bright, float w) {
  const int all = found_of[i + 1] - found_of[i], about[] = {i, bright, drawn.found[i]};
  UiCanvas *c = renew(CARDS + i * 2 + bright, key_of(about, sizeof about, 0), w, CARD_HIGH);
  if (!c) return;
  char text[32];
  paint_plate(c, (Box){2, 2, w - 4, CARD_HIGH - 4}, bright, 18);
  ui_fill_box(c, 18, 18, w - 36, 206, 12, bright ? UI_RGBA(0x2c, 0x84, 0xf4, 0xff) : UI_RGBA(0x08, 0x2c, 0x7c, 0xe0), bright ? UI_RGBA(0x0c, 0x34, 0xa4, 0xff) : UI_RGBA(0x04, 0x14, 0x4c, 0xe0));
  ui_line_box(c, 18, 18, w - 36, 206, 12, 2.5f, bright ? WHITE : UI_RGBA(0x5c, 0xa0, 0xec, 0xff));
  map_art_extra(c, i, w / 2, 121, 74);
  words(c, w / 2, 256, say((MapWord)(MAP_ART + i)), 32, w - 36, UI_ALIGN_CENTER, bright ? NAVY : WHITE, bright ? 0 : EDGE);
  words(c, 24, 302, say(MAP_UNLOCKED), 21, w * 0.6f, UI_ALIGN_LEFT, bright ? BLUE : PALE, 0);
  snprintf(text, sizeof text, "%d/%d", drawn.found[i], all);
  words(c, w - 24, 302, text, 25, w * 0.34f, UI_ALIGN_RIGHT, bright ? NAVY : drawn.found[i] == all ? GOLD : WHITE, 0);
}

// Where the shoulder buttons go to from a page.
static void draw_corner(int right) {
  const int to_state = drawn.screen == IN_EXTRAS, keys = pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now());
  const int back = !right && drawn.screen == IN_STATE && drawn.in_stages;
  const MapWord word = back ? MAP_BACK : right ? (drawn.screen == IN_STATE ? MAP_WORLD : MAP_STATE) : to_state ? MAP_WORLD : MAP_EXTRAS;
  UiCanvas *c = renew(CORNERS + right, (uint64_t)(keys * 128 + word * 2 + right + 1), 330, CORNER_HIGH);
  if (!c) return;
  UiPoint q[] = {{right ? 26 : 2, 6}, {right ? 328 : 304, 6}, {right ? 328 : 328, CORNER_HIGH - 6}, {2, CORNER_HIGH - 6}};
  ui_fill_shape(c, q, 4, 1.5f, UI_RGBA(0x1c, 0x58, 0xc8, 0xe0), UI_RGBA(0x04, 0x1a, 0x60, 0xe8));
  ui_line(c, 4, CORNER_HIGH - 6, 326, CORNER_HIGH - 6, 3, UI_RGBA(0x74, 0xd6, 0xff, 0xff));
  for (int i = 0; i < 2; i++) {
    const float x = right ? 306 - 15 * (float)i : 24 + 15 * (float)i, out = right ? 9 : -9;
    ui_line(c, x - out / 2, 18, x + out / 2, 28, 4.5f, i ? UI_RGBA(0x5c, 0xb8, 0xff, 0xff) : WHITE), ui_line(c, x + out / 2, 28, x - out / 2, 38, 4.5f, i ? UI_RGBA(0x5c, 0xb8, 0xff, 0xff) : WHITE);
  }
  const float icon = pad_icons_draw(c, back ? PAD_MENU_BACK : right ? PAD_MENU_NEXT : PAD_MENU_PREVIOUS, right ? 218 : 54, CORNER_HIGH / 2.0f, 34);
  words(c, right ? 208 : 54 + icon + 12, CORNER_HIGH / 2.0f, say(word), 24, right ? 180 : 330 - 54 - icon - 40, right ? UI_ALIGN_RIGHT : UI_ALIGN_LEFT, WHITE, EDGE);
}
static void draw_key(int right) {
  const int keys = pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now());
  UiCanvas *c = renew(KEYS + right, (uint64_t)(keys * 2 + right + 1), 56, TAB_HIGH);
  if (c) pad_icons_draw(c, right ? PAD_MENU_NEXT : PAD_MENU_PREVIOUS, 2, TAB_HIGH / 2.0f, 30);
}

static float toward(float from, float to, float seconds, float quick) { return from + (to - from) * (1 - expf(-seconds * quick)); }
static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }
static const float CLOSING = 0.16f;
static unsigned serial;

int map_screens_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  static unsigned pulse;
  const int there = now - atomic_load(&alive_at) < ALIVE_NS || asking(now);
  if (!there) {
    if (there_before) there_before = 0, move.closed_at = now;
    if (!move.closed_at || since(now, move.closed_at) > CLOSING) { move.closed_at = 0; return 0; }
    *number = ++serial;
    return 1;
  }
  pthread_mutex_lock(&lock);
  Look latest = look;
  pthread_mutex_unlock(&lock);
  if (!there_before || latest.screen != move.screen) {
    memset(&move, 0, sizeof move), move.opened_at = move.last = now;
    move.screen = latest.screen, move.chosen = latest.chosen, move.country = latest.country, move.filter = latest.filter, move.in_stages = latest.in_stages;
    move.scroll = -1;
  }
  there_before = 1;
  const int changed = memcmp(&latest, &drawn, sizeof latest) != 0;
  drawn = latest;
  if (drawn.chosen != move.chosen) move.chosen = drawn.chosen, move.chosen_at = now;
  if (drawn.country != move.country) move.country = drawn.country, move.country_at = move.chosen_at = now, move.scroll = -1, move.fill = 0;
  if (drawn.filter != move.filter) move.filter = drawn.filter, move.filter_at = now, move.scroll = -1;
  if (drawn.in_stages != move.in_stages) move.in_stages = drawn.in_stages, move.focus_at = now;
  if (drawn.box != move.box) move.box = drawn.box, move.box_at = now;
  uint64_t latest_change = move.opened_at > move.box_at ? move.opened_at : move.box_at;
  if (move.chosen_at > latest_change) latest_change = move.chosen_at;
  if (move.country_at > latest_change) latest_change = move.country_at;
  if (move.filter_at > latest_change) latest_change = move.filter_at;
  if (move.focus_at > latest_change) latest_change = move.focus_at;
  // While something moves it is drawn with every picture; otherwise only its light changes, slowly.
  const unsigned beat = (unsigned)(now / 50000000ull);
  if (changed || now - latest_change < 900000000ull || beat != pulse) serial++;
  pulse = beat;
  *number = serial;
  return 1;
}

static void glow_box(UiCanvas *c, Box b, float radius, float much) { menu_glow(c, b.x, b.y, b.w, b.h, radius, much); }

static void draw_list(UiCanvas *c, const Places *p, float seconds, uint64_t now, float opened, float out, float beat) {
  const int stages = drawn.screen == IN_LIST || drawn.in_stages;
  char title[96];
  UiCanvas *q = renew(PANELS, 1, p->left.w, PANEL_HIGH);
  if (q) paint_panel(q, p->left.w, PANEL_HIGH, say(MAP_REGIONS));
  if ((q = renew(PANELS + 1, (uint64_t)(2 + drawn.country), p->mid.w, PANEL_HIGH)) != 0) snprintf(title, sizeof title, "%s - %s", say(MAP_STAGES), country_names[drawn.country]), paint_panel(q, p->mid.w, PANEL_HIGH, title);
  if ((q = renew(PANELS + 2, (uint64_t)(20 + stages), p->right.w, PANEL_HIGH)) != 0) paint_panel(q, p->right.w, PANEL_HIGH, say(stages ? MAP_DETAIL : MAP_SUMMARY));

  // The panels come in one after another, from the sides and from below.
  const float a = ease(opened / 0.28f), b = ease((opened - 0.06f) / 0.28f), d = ease((opened - 0.12f) / 0.28f), head = HEAD_HIGH / 2.0f;
  const float left = -(1 - a) * 200 - (1 - out) * 120, low = (1 - b) * 70 + (1 - out) * 40, right = (1 - d) * 200 + (1 - out) * 120;
  lay(c, PANELS, p->left.x + left, p->left.y - head, 1, a * out, 0);
  lay(c, PANELS + 1, p->mid.x, p->mid.y - head + low, 1, b * out, 0);
  lay(c, PANELS + 2, p->right.x + right, p->right.y - head, 1, d * out, 0);

  draw_medals(p->left.w - 28);
  lay(c, MEDALS, p->left.x + 14 + left, 254, 1, a * out, 0);
  for (int i = 0; i < COUNTRIES; i++) {
    const Box box = region_box(p, i);
    const int on = i == drawn.country, hot = i == drawn.pointed && !on;
    const float in = ease((opened - 0.1f - 0.03f * (float)i) / 0.25f) * out;
    move.regions[i] = toward(move.regions[i], on ? 1 : hot ? 0.35f : 0, seconds, 16);
    const float grown = move.regions[i], x = box.x + left - (1 - in) * 60 + (on ? 6 * grown : 0);
    if (on && !stages) glow_box(c, (Box){x, box.y, box.w, box.h}, 10, in * (0.5f + 0.5f * beat));
    if (grown < 0.98f) draw_region(i, 0, box.w), lay(c, REGIONS + i * 2, x, box.y, 1, in, 0.35f * grown);
    if (on && grown > 0.02f) draw_region(i, 1, box.w), lay(c, REGIONS + i * 2 + 1, x, box.y, 1, in * grown * (stages && drawn.screen == IN_STATE ? 0.75f : 1), 0.1f * beat);
  }

  for (int i = 0; i < FILTERS; i++) {
    const Box box = tab_box(p, i);
    const int on = i == drawn.filter;
    draw_tab(i, on, box.w), lay(c, TABS + i * 2 + on, box.x, box.y + low, 1, b * out, on ? 0.12f * beat : 0);
  }
  if (stages) for (int i = 0; i < 2; i++) draw_key(i), lay(c, KEYS + i, i ? p->mid.x + p->mid.w - 66 : p->mid.x + 14, TAB_TOP + low, 1, b * out, 0);

  // The rows, of which as many as fit are seen. They slide under the panel's edges.
  int list[MOST], at = 0;
  const int count = listed(&drawn, list);
  for (int i = 0; i < count; i++) if (list[i] == drawn.chosen) at = i;
  const int first = first_row(at, count);
  if (move.scroll < 0) { move.scroll = (float)first; for (int i = 0; i < MOST; i++) move.grown[i] = 0; }
  move.scroll = toward(move.scroll, (float)first, seconds, 18);
  if (fabsf(move.scroll - (float)first) < 0.004f) move.scroll = (float)first;
  UiCanvas part = *c;
  const int from = (int)((ROW_TOP - 5 + low) * scale), to = (int)fminf((ROW_TOP + ROWS * ROW_STEP + 1 + low) * scale, (float)c->height);
  const float newer = fmaxf((float)(move.country_at > move.filter_at ? move.country_at : move.filter_at), (float)move.opened_at) > 0 ? since(now, move.country_at > move.filter_at ? (move.country_at > move.opened_at ? move.country_at : move.opened_at) : (move.filter_at > move.opened_at ? move.filter_at : move.opened_at)) : 1;
  if (to > from) {
    part.pixels += (size_t)from * c->width * 4, part.height = to - from;
    const float shift = (float)from / scale;
    for (int turn = 0; turn < 2; turn++) for (int i = 0; i < count; i++) {
      const int place = list[i], on = place == drawn.chosen && stages;
      const float y = ROW_TOP + ((float)i - move.scroll) * ROW_STEP + low - shift;
      if (y < -ROW_STEP || y > (float)part.height / scale) { move.grown[place] = 0; continue; }
      if (on != turn) continue;
      const Box box = row_box(p, 0);
      const float in = ease((newer - 0.02f * ((float)i - move.scroll) - (move.country_at || move.filter_at ? 0 : 0.12f)) / 0.2f) * b * out;
      move.grown[place] = toward(move.grown[place], on ? 1 : 0, seconds, 20);
      const float grown = move.grown[place], x = box.x + (1 - in) * 50;
      if (on) glow_box(&part, (Box){x, y, box.w, box.h}, 8, in * (0.45f + 0.55f * beat));
      if (grown < 0.98f) draw_row(place, i + 1, 0, box.w), lay(&part, ROWS_DARK + place, x, y, 1, in, 0);
      if (grown > 0.02f) draw_row(place, i + 1, 1, box.w), lay(&part, ROWS_BRIGHT + place, x, y, 1, in * grown, 0.1f * beat);
    }
  }
  if (count > ROWS) {
    const float x = p->mid.x + p->mid.w - 22, high = ROWS * ROW_STEP - 6, part_high = high * ROWS / (float)count, y = ROW_TOP + low + (high - part_high) * move.scroll / (float)(count - ROWS), alpha = b * out;
    ui_fill_box(c, x, ROW_TOP + low, 10, high, 5, UI_RGBA(0x04, 0x18, 0x5c, (uint32_t)(0xe0 * alpha)), UI_RGBA(0x04, 0x18, 0x5c, (uint32_t)(0xe0 * alpha)));
    ui_fill_box(c, x + 1, y, 8, part_high, 4, UI_RGBA(0xf0, 0xfa, 0xff, (uint32_t)(0xff * alpha)), UI_RGBA(0x5c, 0xbc, 0xff, (uint32_t)(0xff * alpha)));
  }

  // Beside it, the stage that is chosen, or the country's sum.
  const float turned = ease(since(now, move.chosen_at > move.focus_at ? move.chosen_at : move.focus_at) / 0.2f), shown = move.chosen_at || move.focus_at ? turned : 1;
  if (stages && drawn.count) draw_detail(p->right.w, PANEL_HIGH), lay(c, DETAIL, p->right.x + right + (1 - shown) * 26, p->right.y - 4, 1, d * out * (0.2f + 0.8f * shown), 0);
  else if (!stages) {
    draw_summary(p->right.w, PANEL_HIGH), lay(c, SUMMARY, p->right.x + right + (1 - shown) * 26, p->right.y - 4, 1, d * out * (0.2f + 0.8f * shown), 0);
    static const uint32_t colors[5][2] = {{UI_RGBA(0x7c, 0xf0, 0xff, 0xff), UI_RGBA(0x2c, 0xa4, 0xff, 0xff)}, {UI_RGBA(0x9c, 0xf8, 0xb4, 0xff), UI_RGBA(0x2c, 0xc4, 0x7c, 0xff)}, {UI_RGBA(0xff, 0xec, 0x8c, 0xff), UI_RGBA(0xf4, 0xb4, 0x2c, 0xff)},
                                          {UI_RGBA(0xff, 0xc0, 0x5c, 0xff), UI_RGBA(0xe4, 0x7c, 0x2c, 0xff)}, {UI_RGBA(0x5c, 0xe4, 0xf4, 0xff), UI_RGBA(0x1c, 0x94, 0xc4, 0xff)}};
    if (opened > 0.25f) move.fill = toward(move.fill, 1, seconds, 7);
    Part parts[5];
    parts_of(parts);
    for (int i = 0; i < 5 && d * out > 0.6f; i++) {
      const Box bar = part_box(p->right.w, i);
      const float x = p->right.x + right + (1 - shown) * 26 + bar.x, y = p->right.y - 4 + bar.y, full = parts[i].all ? (float)parts[i].have / (float)parts[i].all * move.fill : 0;
      ui_fill_box(c, x, y, bar.w, bar.h, 6, UI_RGBA(0x03, 0x0c, 0x34, 0xff), UI_RGBA(0x06, 0x18, 0x50, 0xff));
      if (full > 0) ui_fill_box(c, x, y, fmaxf(bar.w * full, bar.h), bar.h, 6, colors[i][0], colors[i][1]);
    }
  }
}

// A mission before it is started: what it asks for, and whether to start it.
static void draw_box(UiCanvas *c, const Places *p, uint64_t now, float out, float beat) {
  const float since_box = since(now, move.box_at), in = drawn.box ? ease(since_box / 0.22f) : 1 - clamp01(since_box / 0.14f), shown = in * out;
  if (!move.box_at || shown <= 0 || drawn.chosen >= drawn.count) return;
  const Box *panels[3] = {&p->left, &p->mid, &p->right};
  for (int i = 0; i < 3; i++) {  // The list is still there, in the dark.
    const uint32_t dark = UI_RGBA(0x01, 0x06, 0x1c, (uint32_t)(0xa8 * shown));
    ui_fill_box(c, panels[i]->x, panels[i]->y - HEAD_HIGH / 2.0f, panels[i]->w, panels[i]->h, 14, dark, dark);
  }
  const Stage *s = &drawn.countries[drawn.country].stages[drawn.shown[drawn.chosen]];
  const Box b = box_place(p);
  UiCanvas *q = renew(BOX, key_of(s, sizeof *s, drawn.country * 2 + drawn.names), b.w, b.h);
  if (q) {
    paint_panel(q, b.w, b.h, say(MAP_MISSION));
    map_art_sign(q, drawn.country, 58, 84, 24);
    words(q, 94, 85, country_names[drawn.country], 30, b.w * 0.4f, UI_ALIGN_LEFT, GOLD, EDGE);
    float right = b.w - 38;
    if (s->cleared || s->rank) paint_rank(q, s, right - 14, 84, 46), right -= 48;
    words(q, right, 85, say(s->cleared ? MAP_CLEARED : MAP_NOT_CLEARED), 24, b.w * 0.36f, UI_ALIGN_RIGHT, s->cleared ? UI_RGBA(0x7c, 0xf4, 0xa4, 0xff) : UI_RGBA(0xff, 0xc4, 0x7c, 0xff), 0);
    ui_line(q, 36, 114, b.w - 36, 114, 2.4f, UI_RGBA(0x5c, 0xac, 0xff, 0xff));
    const char *text = mission_says(s->text), *cut = strchr(text, '\n');
    if (!text[0] || !strcmp(text, "-")) text = stage_name(drawn.country, s->item), cut = 0;
    char line[200];
    snprintf(line, sizeof line, "%.*s", cut ? (int)(cut - text) : (int)strlen(text), text);
    words(q, b.w / 2, cut ? 151 : 173, line, 35, b.w - 72, UI_ALIGN_CENTER, WHITE, EDGE);
    if (cut) words(q, b.w / 2, 195, cut + 1, 35, b.w - 72, UI_ALIGN_CENTER, WHITE, EDGE);
  }
  const float size = 0.92f + 0.08f * in, dx = b.w * (1 - size) / 2, dy = b.h * (1 - size) / 2;
  glow_box(c, (Box){b.x + dx, b.y + dy + HEAD_HIGH / 2.0f, b.w * size, (b.h - HEAD_HIGH / 2.0f) * size}, 14, 0.6f * shown);
  lay(c, BOX, b.x + dx, b.y + dy, size, shown, 0);
  for (int i = 0; i < 2; i++) {
    const Box k = box_button(p, i);
    const int on = i == drawn.back;
    if ((q = renew(BUTTONS + i * 2 + on, (uint64_t)(i * 2 + on + 1), k.w, k.h)) != 0) paint_plate(q, (Box){2, 2, k.w - 4, k.h - 4}, on, 12), words(q, k.w / 2, k.h / 2 + 1, say(i ? MAP_NOT_NOW : MAP_START), 31, k.w - 36, UI_ALIGN_CENTER, on ? NAVY : WHITE, on ? 0 : EDGE);
    const float x = b.x + dx + (k.x - b.x) * size, y = b.y + dy + (k.y - b.y) * size;
    if (on) glow_box(c, (Box){x, y, k.w * size, k.h * size}, 12, shown * (0.5f + 0.5f * beat));
    lay(c, BUTTONS + i * 2 + on, x, y, size, shown, on ? 0.1f * beat : 0);
  }
}

static void draw_notice(UiCanvas *c, const Places *p, float opened, float out, float beat) {
  const float in = ease(opened / 0.22f), shown = in * out, size = 0.92f + 0.08f * in;
  const Box b = ask_place(p);
  UiCanvas *q = renew(ASK, 1, b.w, b.h);
  if (q) {
    paint_panel(q, b.w, b.h, say(MAP_WARNING));
    words(q, b.w / 2, 96, say(MAP_TO_TITLE), 38, b.w - 84, UI_ALIGN_CENTER, WHITE, EDGE);
    ui_line(q, 48, 140, b.w - 48, 140, 2.4f, UI_RGBA(0x5c, 0xac, 0xff, 0xff));
  }
  const float dx = b.w * (1 - size) / 2, dy = b.h * (1 - size) / 2;
  glow_box(c, (Box){b.x + dx, b.y + dy + HEAD_HIGH / 2.0f, b.w * size, (b.h - HEAD_HIGH / 2.0f) * size}, 14, 0.6f * shown);
  lay(c, ASK, b.x + dx, b.y + dy, size, shown, 0);
  for (int i = 0; i < 2; i++) {
    const Box k = ask_button(p, i);
    const int on = i == drawn.back;
    if ((q = renew(ASK_BUTTONS + i * 2 + on, (uint64_t)(i * 2 + on + 1), k.w, k.h)) != 0) paint_plate(q, (Box){2, 2, k.w - 4, k.h - 4}, on, 12), words(q, k.w / 2, k.h / 2 + 1, say(i ? MAP_NO : MAP_YES), 32, k.w - 36, UI_ALIGN_CENTER, on ? NAVY : WHITE, on ? 0 : EDGE);
    const float x = b.x + dx + (k.x - b.x) * size, y = b.y + dy + (k.y - b.y) * size;
    if (on) glow_box(c, (Box){x, y, k.w * size, k.h * size}, 12, shown * (0.5f + 0.5f * beat));
    lay(c, ASK_BUTTONS + i * 2 + on, x, y, size, shown, on ? 0.1f * beat : 0);
  }
}

static void draw_extras(UiCanvas *c, const Places *p, float seconds, uint64_t now, float opened, float out, float beat) {
  for (int turn = 0; turn < 2; turn++) for (int i = 0; i < EXTRAS; i++) {
    const Box box = extra_box(p, i);
    const int on = i == drawn.chosen;
    if (on != turn) continue;
    const float in = ease((opened - 0.05f * (float)i) / 0.3f) * out;
    move.cards[i] = toward(move.cards[i], on ? 1 : 0, seconds, 13);
    const float grown = move.cards[i], size = 0.94f + 0.08f * grown, x = box.x + box.w * (1 - size) / 2, y = box.y + box.h * (1 - size) / 2 + (1 - in) * 90 - 8 * grown - (on ? 3 * beat : 0);
    if (on) glow_box(c, (Box){x, y, box.w * size, box.h * size}, 18, in * (0.5f + 0.5f * beat));
    if (grown < 0.98f) draw_extra(i, 0, box.w), lay(c, CARDS + i * 2, x, y, size, in, 0);
    if (grown > 0.02f) draw_extra(i, 1, box.w), lay(c, CARDS + i * 2 + 1, x, y, size, in * grown, 0.08f * beat);
    if (opened > 0.2f) move.fill = toward(move.fill, 1, seconds, 2);
    const float full = (float)drawn.found[i] / (float)(found_of[i + 1] - found_of[i]) * move.fill, bx = x + 24 * size, by = y + 330 * size, bw = (box.w - 48) * size;
    if (in > 0.7f) {
      ui_fill_box(c, bx, by, bw, 14 * size, 7 * size, on ? UI_RGBA(0x5c, 0x84, 0xd4, 0xff) : UI_RGBA(0x03, 0x0c, 0x34, 0xff), on ? UI_RGBA(0x7c, 0xa4, 0xe4, 0xff) : UI_RGBA(0x06, 0x18, 0x50, 0xff));
      if (full > 0) ui_fill_box(c, bx, by, fmaxf(bw * full, 14 * size), 14 * size, 7 * size, UI_RGBA(0xff, 0xec, 0x8c, 0xff), UI_RGBA(0xf4, 0xa4, 0x2c, 0xff));
    }
  }
  const float w = fminf(p->wide - 160, 1000);
  UiCanvas *q = renew(ABOUT, (uint64_t)(drawn.chosen + 1), w, 74);
  if (q) {
    UiPoint s[] = {{30, 2}, {w - 30, 2}, {w - 4, 72}, {4, 72}};
    ui_fill_shape(q, s, 4, 1, UI_RGBA(0x0a, 0x3c, 0x9c, 0xc0), UI_RGBA(0x04, 0x18, 0x54, 0xe8));
    ui_line(q, 30, 3, w - 30, 3, 2, UI_RGBA(0x5c, 0xac, 0xff, 0xff)), ui_line(q, 5, 71, w - 5, 71, 4, UI_RGBA(0x74, 0xd6, 0xff, 0xff));
    words(q, w / 2, 37, say((MapWord)(MAP_ABOUT_ART + drawn.chosen)), 32, w - 90, UI_ALIGN_CENTER, WHITE, EDGE);
  }
  const float turned = move.chosen_at ? ease(since(now, move.chosen_at) / 0.2f) : 1;
  lay(c, ABOUT, p->middle - w / 2 + (1 - turned) * 24, 666, 1, ease((opened - 0.2f) / 0.25f) * out * (0.3f + 0.7f * turned), 0);
}

void map_screens_draw(UiCanvas *c, uint64_t now) {
  scale = (float)c->height / 1024;
  picture_wide = (float)c->width / scale;
  const float scale_was = c->scale, seconds = fminf(since(now, move.last), 0.1f), opened = since(now, move.opened_at), beat = 0.5f + 0.5f * sinf((float)(now % 6283185307ull) / 1e9f * 4);
  float out = move.closed_at ? 1 - clamp01(since(now, move.closed_at) / CLOSING) : 1;
  c->scale = scale;
  move.last = now;
  const Places p = places();
  if (drawn.screen == IN_NOTICE) { draw_notice(c, &p, opened, out, beat), c->scale = scale_was; return; }
  if (drawn.screen == IN_EXTRAS) draw_extras(c, &p, seconds, now, opened, out, beat);
  else draw_list(c, &p, seconds, now, opened, out, beat), draw_box(c, &p, now, out, beat);
  if (drawn.screen != IN_LIST) for (int i = 0; i < 2; i++) {
    const Box b = corner_box(&p, i);
    if (i && drawn.screen == IN_STATE && drawn.in_stages) continue;
    const float in = ease((opened - 0.1f) / 0.25f) * out;
    draw_corner(i), lay(c, CORNERS + i, b.x + (i ? 1 : -1) * (1 - in) * 80, b.y, 1, in, 0);
  }
  c->scale = scale_was;
}
