// The port's own file select (save_select.h).
//
// The game's thread notes each frame where the game's file select is, and the thread that shows
// the picture draws it, as many times a second as the window has. What takes long to draw, the
// cards and the words, is drawn once and kept (Sprite); a frame only lays them in their places.
// Everything is placed in units of which the picture is 1024 high, as in options_menu.c.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badges.h"
#include "cpu.h"
#include "gx.h"
#include "gx_backend.h"
#include "guest_memory.h"
#include "input.h"
#include "menu_sprites.h"
#include "mouse_pointer.h"
#include "options_state.h"
#include "options_words.h"
#include "pad_icons.h"
#include "save_icons.h"
#include "save_select.h"
#include "save_select_words.h"
#include "savestate.h"
#include "timeline.h"
#include "video_menu.h"

// The game's file select object, and what it is at: its list, the list again for where to copy,
// a game opened, its icons, a new game, and the questions.
enum { AT_STATE = 256, AT_TOP = 264, AT_ACROSS = 268, AT_OPTION = 272, AT_ROW = 280, AT_FROM_TOP = 284, AT_FROM_ROW = 288, AT_ICONS = 300, AT_PAGE = 304, AT_CHANGES = 325, AT_ICON = 332,
       AT_SHOWN = 1324, SHOWN_SIZE = 24, AT_PICKED = 1568 };
enum { IN_NOTICE = 7, IN_LIST, IN_WHERE, IN_GAME, IN_ICONS, IN_NEW, IN_ERASE, IN_USE_ICON, IN_COPY, IN_COPY_TO, IN_STARTING, IN_LEAVING };
// Each game's data, one after another: whether there is any, its icon and when it was saved.
enum { SAVES = 0x8086eeb8, SAVE_SIZE = 21664, SAVE_ICON = 28, SAVE_KIND = 32, KIND_EMPTY = 4, SAVE_YEAR = 42 };
enum { GAME_LANGUAGE = 0x8086f108, GAME_LAST_SLOT = 0x8086f10e };
// The game's data in memory, kept whole in each save, from its medals on. Eight places have their
// stages in a table: whether each is an act, a boss or a mission, and its number, by which
// it is told whether it was cleared. Then what was reached in each, with the rank in its top
// two bits: gold, the best there is, is 3. And what was found: 96 illustrations, 48 pieces of
// music, 36 videos and 36 documents.
enum { GAME_DATA = 0x807a6bb4, SAVE_DATA = 64, PLACES = 8, PLACE_STAGES = 30, DATA_RECORDS = 4, PLACE_RECORDS = 1440, RECORD_SIZE = 48, DATA_ITEMS = 11600, ITEMS = 216,
       DATA_CLEARED = 12508, CLEARED = 2, DATA_STAGES = 16800, PLACE_TABLE = 600, STAGE_SIZE = 20, IS_MISSION = 2, RANK_GOLD = 3,
       STAGES_IN = 0x806abea0 };  // How many of its rows each place uses.
enum { ROWS = 3, PAGE = 5, MOST_ICONS = 10 };
static const uint64_t ALIVE_NS = 200000000ull;

typedef struct { int empty, icon, year, month, day, hour, minute, lives, suns, moons, modern, stages, cleared, golds, missions, missions_done, items, percent; } Slot;
typedef struct {
  int state, chosen, from, across, option, icons, icon_ids[MOST_ICONS], picked, language;
  int all_suns, all_moons;
  Slot slots[SAVE_SLOTS];
} Look;

int save_select_original;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Look look;
static _Atomic uint64_t alive_at;
static atomic_uint alive_frame;
static atomic_int over_mouse;
static int sound;

// Where things are, which the mouse needs as well.
typedef struct { float x, y, w, h; } Box;
typedef struct { float wide, middle; Box frame, detail; float row_x, row_w; } Places;
enum { ROW_TOP = 212, ROW_STEP = 93, ROW_HIGH = 82, DETAIL_HIGH = 540 };
static const float OPEN_SIZE = 0.74f;
static float picture_wide = 1024 * 16 / 9.0f;
static Places places(void) {
  Places p = {.wide = picture_wide, .middle = picture_wide / 2};
  float w = fminf(p.wide - 80, 1640);
  p.frame = (Box){p.middle - w / 2, 180, w, 604};
  p.row_x = p.frame.x + 28, p.row_w = w * 0.385f;
  float left = p.row_x + p.row_w + 50;
  p.detail = (Box){left, ROW_TOP, p.frame.x + w - 28 - left, DETAIL_HIGH};
  return p;
}
static Box progress_box(float w) { return (Box){18, 426, w - 36, 98}; }  // In the detail.
static Box choice_box(const Places *p, int original) {  // The two ways to play a new game.
  float w = fminf(620, p->wide / 2 - 70);
  return (Box){p->middle + (original ? 18 : -18 - w), 288, w, 316};
}
static Box button_box(const Places *p, int count, int i) {
  float w = count > 2 ? 290 : 250, gap = 22, all = w * (float)count + gap * (float)(count - 1);
  if (all > p->wide - 80) w = (p->wide - 80 - gap * (float)(count - 1)) / (float)count, all = p->wide - 80;
  return (Box){p->middle - all / 2 + (float)i * (w + gap), 706, w, 58};
}
static Box icon_box(const Places *p, int i) {
  return (Box){p->middle + ((float)(i % PAGE) - 2) * 200 - 85, 290 + (float)(i / PAGE) * 195, 170, 170};
}
static int inside(Box b, float x, float y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

// The buttons under a question.
static int buttons_of(int state, const SelectWord **out) {
  static const SelectWord game[] = {DO_START, DO_ERASE, DO_COPY, DO_LEAVE}, question[] = {DO_OK, DO_LEAVE}, icons[] = {DO_LEAVE};
  *out = state == IN_GAME ? game : state == IN_ICONS ? icons : question;
  return state == IN_GAME ? 4 : state == IN_ICONS ? 1 : state > IN_GAME && state < IN_STARTING ? 2 : 0;
}

// Which game is played which way, kept beside the settings: the game's own saves are left alone. A game is
// created with Sonic (`modes`) and the Werehog (`hogs`) both modern or both original; once finished, each changes alone, and its
// modern Sonic can change into Super Sonic (SONIC_SUPER in the settings), which is a prize that comes by itself and isn't kept here.
static int modes[SAVE_SLOTS] = {-1, -1, -1, -1, -1, -1}, hogs[SAVE_SLOTS] = {-1, -1, -1, -1, -1, -1}, modes_read;
static const char *const mode_names[] = {"original", "moderno"};
static void modes_path(char *path, size_t size) { pad_icons_file("modo-partidas.ini", "MODO_PARTIDAS", path, size); }
static void modes_write(void) {
  char path[1024];
  modes_path(path, sizeof path);
  FILE *file = fopen(path, "w");
  if (!file) { fprintf(stderr, "file select: can't write %s\n", path); return; }
  fprintf(file, "# Con que Sonic (de dia) y con que Werehog (de noche) se juega cada partida: moderno u original.\n");
  for (int i = 0; i < SAVE_SLOTS; i++) fprintf(file, "partida_%d = %s\nwerehog_%d = %s\n", i + 1, mode_names[modes[i]], i + 1, hogs[i] ? "moderno" : "original");
  fclose(file);
}
static void modes_load(void) {
  if (modes_read) return;
  modes_read = 1;
  char path[1024], line[128], word[32];
  int slot;
  modes_path(path, sizeof path);
  FILE *file = fopen(path, "r");
  while (file && fgets(line, sizeof line, file))
    if (sscanf(line, " partida_%d = %31s", &slot, word) == 2 && slot >= 1 && slot <= SAVE_SLOTS) modes[slot - 1] = !strcmp(word, "moderno") || !strcmp(word, "ssonic") ? SONIC_MODERN : SONIC_ORIGINAL;
    else if (sscanf(line, " werehog_%d = %31s", &slot, word) == 2 && slot >= 1 && slot <= SAVE_SLOTS) hogs[slot - 1] = !strcmp(word, "moderno");
  if (file) fclose(file);
  int unknown = 0;  // Games from before there was this: as they were played until now.
  for (int i = 0; i < SAVE_SLOTS; i++) if (modes[i] < 0) modes[i] = options_state.modern_sonic ? SONIC_MODERN : SONIC_ORIGINAL, unknown = 1;
  for (int i = 0; i < SAVE_SLOTS; i++) if (hogs[i] < 0) hogs[i] = modes[i] != SONIC_ORIGINAL, unknown = 1;
  if (unknown) modes_write();
}
static void modes_set(int slot, int modern, int hog) {
  if (slot < 0 || slot >= SAVE_SLOTS || (modes[slot] == modern && hogs[slot] == hog)) return;
  modes[slot] = modern, hogs[slot] = hog;
  modes_write();
}
static void mode_set(int slot, int style) { modes_set(slot, style, style != SONIC_ORIGINAL); }
// The settings become those of a game. With the options' lock held.
static void play_as(int slot, int super) {
  const int style = modes[slot] == SONIC_ORIGINAL ? SONIC_ORIGINAL : super ? SONIC_SUPER : SONIC_MODERN;
  if (style != options_state.modern_sonic) options_modern_set(style);
  options_state.werehog = hogs[slot] ? WEREHOG_MODERN : WEREHOG_ORIGINAL;
}
void save_select_mode_changed(int style, int hog) {
  if (save_select_original || !save_icons_count()) return;
  modes_load();
  modes_set(rd8(GAME_LAST_SLOT), style == SONIC_ORIGINAL ? SONIC_ORIGINAL : SONIC_MODERN, hog != 0);
}

// How far a game is: the acts and bosses cleared, those with the best rank and the collection, a third each.
// It is only 100 with everything.
static void progress(uint32_t data, Slot *slot) {
  slot->stages = slot->cleared = slot->golds = slot->missions = slot->missions_done = slot->items = 0;
  for (uint32_t place = 0; place < PLACES; place++) {
    uint32_t count = rd32(STAGES_IN + 4 * place);
    for (uint32_t i = 0; i < count && i < PLACE_STAGES; i++) {
      uint32_t row = data + DATA_STAGES + PLACE_TABLE * place + STAGE_SIZE * i, stage = rd16(row + 4);
      if (!stage || stage > 108) continue;
      const int cleared = rd32(data + DATA_CLEARED + 4 * stage) == CLEARED;
      if (rd32(row) == IS_MISSION) { slot->missions++, slot->missions_done += cleared; continue; }
      slot->stages++;
      slot->cleared += cleared;
      slot->golds += rd8(data + DATA_RECORDS + PLACE_RECORDS * place + RECORD_SIZE * i) >> 6 == RANK_GOLD;
    }
  }
  for (uint32_t i = 0; i < ITEMS; i++) slot->items += rd32(data + DATA_ITEMS + 4 * i) != 0;
  slot->percent = slot->stages ? 100 * ((slot->cleared + slot->golds) * ITEMS + slot->items * slot->stages) / (3 * slot->stages * ITEMS) : 0;
}

static int ready(void) { return !save_select_original && save_icons_count() > 0; }
static int alive(uint64_t now) {
  // A save written on this thread holds the game up for longer, with no frames made.
  uint64_t at = atomic_load(&alive_at);
  return at && (now - at <= ALIVE_NS || gx_frame_number() - atomic_load(&alive_frame) < 12);
}
// How a game is played is chosen as it is created. The one being played can change only with everything done.
int save_select_mode_locked(int playing) {
  Slot now;
  if (!ready()) return 0;
  if (playing) progress(GAME_DATA, &now);
  return !playing || now.percent < 100;
}

// Super Sonic is earned with the best rank in every stage and boss and every mission done, which the game gives no ranks. What
// can be collected doesn't count.
static int earns_super(const Slot *slot) {
  return slot->stages && slot->cleared == slot->stages && slot->golds == slot->stages && slot->missions_done == slot->missions;
}
int save_select_super(void) {
  Slot now;
  progress(GAME_DATA, &now);
  return earns_super(&now);
}

void save_select_prize(void) {
  if (options_state.modern_sonic == SONIC_ORIGINAL) return;
  const int style = save_select_super() ? SONIC_SUPER : SONIC_MODERN;
  pthread_mutex_lock(&options_lock);
  if (options_state.modern_sonic != SONIC_ORIGINAL && options_state.modern_sonic != style) options_modern_set(style);
  pthread_mutex_unlock(&options_lock);
}

// A save state was loaded, maybe of another game: it is played as that one is.
static atomic_int loaded;
static void state_loaded(void) { atomic_store(&alive_at, 0), atomic_store(&loaded, 1); }
STATE_KEEP(save_select) { state_after_load(state_loaded); }

// It takes no buttons until its own list has come in, 2.4 seconds, and as long again to go. This one's way out is let be seen.
static uint64_t changes_at, goes_at;
int save_select_hurries(void) {
  const uint64_t now = host_nanoseconds();
  return changes_at && now - changes_at < 100000000ull && (!goes_at || now - goes_at > 350000000ull);
}

static int shown_in(int state) { return state >= IN_LIST && state <= IN_LEAVING; }
int save_select_showing(void) { return alive(host_nanoseconds()) && shown_in(look.state); }
int save_select_mouse(void) { return save_select_showing() && look.state < IN_STARTING && atomic_load(&over_mouse); }
// The original's panels, in every state: while a save is written, and with a notice of the game's own ("Select
// a file to copy the data to"), there is only its background.
int save_select_hides(void) { return ready(); }
int save_select_there(void) { return ready() && alive(host_nanoseconds()); }

// Two of the game's notices only stop what is being done: that a place to copy to is to be chosen, which the
// port's own says beside the list, and that it was copied, which is seen in it.
int save_select_quiet(uint32_t notice) {
  enum { CHOOSE_WHERE = 13, COPIED = 11 };
  return save_select_there() && (notice == CHOOSE_WHERE || notice == COPIED);
}

int save_select_sound(void) {
  int what = sound;
  sound = 0;
  return what;
}

static void choose(uint32_t menu, int slot) {
  int top = (int)rd32(menu + AT_TOP);
  if (slot < top) top = slot;
  if (slot > top + ROWS - 1) top = slot - ROWS + 1;
  wr32(menu + AT_TOP, (uint32_t)top), wr32(menu + AT_ACROSS, (uint32_t)(slot - top)), wr32(menu + AT_ROW, (uint32_t)(slot - top));
}

// Goes to one of all the icons. The game shows them five at a time and takes the one chosen from
// those it has drawn, so its page is changed whole.
static void choose_icon(uint32_t menu, int icon) {
  int count = (int)rd32(menu + AT_ICONS), page = icon / PAGE;
  wr32(menu + AT_PAGE, (uint32_t)page), wr32(menu + AT_ACROSS, 0), wr32(menu + AT_OPTION, (uint32_t)(icon % PAGE));
  for (uint32_t i = 0; i < PAGE && page * PAGE + (int)i < count; i++) {
    uint32_t from = menu + AT_ICON + 8 * ((uint32_t)(page * PAGE) + i), to = menu + AT_SHOWN + SHOWN_SIZE * i;
    wr32(to, rd32(from)), wr32(to + 4, rd32(from + 4));
  }
}

// The icons are in two rows here, so up and down go through both on the way to the button under
// them. The game has already moved, between its one row and the button.
static void two_rows(uint32_t menu, const Look *before, uint32_t way, uint32_t pressed) {
  int across = (int)rd32(menu + AT_ACROSS), was = before->option;
  if (across == 0 && was >= PAGE && (pressed & BUTTON_UP)) {
    choose_icon(menu, was - PAGE), sound = 1;  // Up does nothing there in the game's own.
  } else if (before->across == 0 && was >= 0 && across == 1) {
    if ((way & BUTTON_DOWN) && was + PAGE < before->icons) choose_icon(menu, was + PAGE);
  } else if (before->across == 1 && across == 0) {
    int column = (int)rd32(menu + AT_OPTION);
    if (column < 0 || column >= PAGE) column = 0;
    if ((way & BUTTON_UP) && column + PAGE < before->icons) choose_icon(menu, column + PAGE);
    if (way & BUTTON_DOWN) choose_icon(menu, column);
  }
}

// What the mouse is on is what is chosen, as with the remote's pointer in the game's own. Returns whether it is on
// one of the two ways to play a new game: 1 for the modern one and 2 for the original.
static int follow_mouse(uint32_t menu, Look *now, int fresh) {
  static float last_x, last_y;
  float x, y;
  int there = mouse_pointer_at(&x, &y);
  atomic_store(&over_mouse, mouse_pointer_shown());
  if (!there || now->state >= IN_STARTING) return 0;
  int really = fabsf(x - last_x) > 0.3f || fabsf(y - last_y) > 0.3f, moved = fresh || really;
  last_x = x, last_y = y;
  Places p = places();
  x *= p.wide / 640, y *= 1024 / 480.0f;
  if (now->state == IN_LIST || now->state == IN_WHERE) {
    if ((int)rd32(menu + AT_ROW) < 0) choose(menu, now->chosen);
    for (int i = 0; really && i < SAVE_SLOTS; i++) {  // Back in the list, the game that was chosen stays so.
      if (!inside((Box){p.row_x, (float)(ROW_TOP + i * ROW_STEP), p.row_w + 40, ROW_STEP}, x, y) || i == now->chosen) continue;
      choose(menu, now->chosen = i);
      sound = 1;
    }
    return 0;
  }
  for (int i = 0; now->state == IN_NEW && i < 2; i++) {
    if (!inside(choice_box(&p, i), x, y)) continue;
    wr32(menu + AT_OPTION, (uint32_t)-1);  // A click here isn't one on the game's buttons.
    return 1 + i;
  }
  if (!moved) return 0;
  const SelectWord *words;
  int count = buttons_of(now->state, &words), across = -1, option = -1;
  for (int i = 0; i < count; i++) if (inside(button_box(&p, count, i), x, y)) across = now->state == IN_GAME || now->state == IN_ICONS, option = now->state == IN_ICONS ? 0 : i;
  if (now->state == IN_GAME) {
    float size = OPEN_SIZE, left = p.middle - p.detail.w * size / 2;
    if (inside((Box){left + 18 * size, 268 + 18 * size, 260 * size, 260 * size}, x, y)) across = 0, option = 0;
  }
  if (now->state == IN_ICONS) for (int i = 0; i < now->icons; i++) if (inside(icon_box(&p, i), x, y)) across = 0, option = i;
  if (now->state == IN_ICONS && across == 0) {
    if (now->across != 0 || now->option != option) sound = 1;
    choose_icon(menu, option);
    return 0;
  }
  if (option >= 0 && (option != (int)rd32(menu + AT_OPTION) || across != (int)rd32(menu + AT_ACROSS))) sound = 1;
  wr32(menu + AT_ACROSS, (uint32_t)across), wr32(menu + AT_OPTION, (uint32_t)option);
  return 0;
}

int save_select_frame(uint32_t menu) {
  static uint32_t held, way;
  static int way_left;
  static unsigned frames;
  static int last_language = -1;
  if (!ready()) return 0;
  modes_load();
  uint64_t time = host_nanoseconds();
  int fresh = !alive(time);
  Look now;
  pthread_mutex_lock(&lock);
  now = look;
  pthread_mutex_unlock(&lock);
  int before = fresh ? -1 : now.state;
  now.state = (int)rd32(menu + AT_STATE);
  if (fresh) now.chosen = 0, frames = 0;
  changes_at = rd8(menu + AT_CHANGES) == 1 && shown_in(now.state) ? time : 0;
  if (now.state < IN_STARTING) goes_at = 0;
  else if (!goes_at) goes_at = time;
  if ((now.state == IN_LIST || now.state == IN_WHERE) && now.state != before) frames = 0;
  int row = (int)rd32(menu + AT_ROW), top = (int)rd32(menu + AT_TOP);
  if (row >= 0 && row < ROWS && top >= 0 && top + row < SAVE_SLOTS) now.chosen = top + row;
  // The game's list has no row chosen as it opens, and waits for a way to be pressed: this one always has.
  else if (now.state == IN_LIST || now.state == IN_WHERE) choose(menu, now.chosen);
  // Its questions as well: going back for what can't be undone, and yes for the rest. With the mouse, only what it is on.
  if (now.state >= IN_GAME && now.state < IN_STARTING && before == now.state && (int)rd32(menu + AT_OPTION) < 0 && !mouse_pointer_shown() && !(now.state == IN_GAME && !rd32(menu + AT_ACROSS)) &&
      !(now.state == IN_ICONS && rd32(menu + AT_ACROSS) == 1))  // Going back from the icons: the game waits for its button.
    wr32(menu + AT_ACROSS, now.state == IN_GAME), wr32(menu + AT_OPTION, now.state == IN_ERASE || (now.state == IN_COPY_TO && !now.slots[now.chosen].empty));
  now.from = (int)rd32(menu + AT_FROM_TOP) + (int)rd32(menu + AT_FROM_ROW);
  uint32_t saves = rd32(SAVES);
  // A copy is played as what it was copied from. The game says so with a notice, once it is written (which
  // can take longer than this takes for the screen being gone); going back shows the list.
  static int copy_from = -1, copy_to;
  if (now.state == IN_COPY_TO) copy_from = now.from, copy_to = now.chosen;
  else if (now.state == IN_NOTICE) {
    if (copy_from >= 0 && copy_from < SAVE_SLOTS) modes_set(copy_to, modes[copy_from], hogs[copy_from]);
    copy_from = -1;
  } else if (now.state > IN_NOTICE && now.state < IN_COPY_TO) copy_from = -1;  // Other states are the writing's.
  PlayerState player;
  input_snapshot_unmasked(0, &player);
  uint32_t pressed = fresh ? 0 : player.buttons & ~held;
  held = player.buttons;
  // The game answers a direction a frame or two later. Going back chooses the button too, by no direction.
  if (player.buttons & BUTTON_B || (way_left && !--way_left)) way = 0, way_left = 0;
  if (now.state == IN_ICONS && before == IN_ICONS) two_rows(menu, &now, way, pressed);
  if (player.buttons & (BUTTON_UP | BUTTON_DOWN)) way = player.buttons, way_left = 8;
  int on_mode = shown_in(now.state) ? follow_mouse(menu, &now, fresh || before != now.state) : 0;
  if (now.state == IN_NEW) {
    const int was = modes[now.chosen] != SONIC_ORIGINAL;
    int modern = was;
    if (pressed & (BUTTON_TWO | BUTTON_UP | BUTTON_DOWN)) modern = !modern;
    if (on_mode && (pressed & BUTTON_A)) modern = on_mode == 1;
    if (modern != was) mode_set(now.chosen, modern ? SONIC_MODERN : SONIC_ORIGINAL), sound = 1;
  }
  now.across = (int)rd32(menu + AT_ACROSS), now.option = (int)rd32(menu + AT_OPTION);
  now.icons = (int)rd32(menu + AT_ICONS);
  if (now.icons > MOST_ICONS) now.icons = MOST_ICONS;
  for (int i = 0; i < now.icons; i++) now.icon_ids[i] = (int)rd32(menu + AT_ICON + 4 + 8 * (uint32_t)i);
  if (now.state == IN_ICONS && now.across == 0 && now.option >= 0) now.option += PAGE * (int)rd32(menu + AT_PAGE);
  now.picked = (int)rd32(menu + AT_PICKED);
  static const int words[] = {WORDS_JAPANESE, WORDS_ENGLISH, WORDS_ENGLISH, WORDS_FRENCH, WORDS_GERMAN, WORDS_ITALIAN, WORDS_SPANISH};
  int code = rd8(GAME_LANGUAGE);
  now.language = code < 7 ? words[code] : WORDS_ENGLISH;
  badges_load(now.language);
  int hand_over = frames++ % 15 == 0 || last_language != code;
  last_language = code;
  for (int i = 0; i < SAVE_SLOTS; i++) {
    uint32_t save = saves + SAVE_SIZE * (uint32_t)i;
    Slot *slot = &now.slots[i];
    int empty = rd8(save + SAVE_KIND) == KIND_EMPTY;
    if (empty != slot->empty || (int)rd32(save + SAVE_ICON) != slot->icon) hand_over = 1;
    if (empty && !slot->empty && !fresh) mode_set(i, options_state.modern_sonic ? SONIC_MODERN : SONIC_ORIGINAL);  // Erased.
    slot->empty = empty, slot->icon = (int)rd32(save + SAVE_ICON), slot->modern = modes[i] != SONIC_ORIGINAL;
    slot->year = rd16(save + SAVE_YEAR), slot->month = rd8(save + SAVE_YEAR + 2), slot->day = rd8(save + SAVE_YEAR + 3);
    slot->hour = rd8(save + SAVE_YEAR + 4), slot->minute = rd8(save + SAVE_YEAR + 5);
    if (hand_over && !empty) progress(save + SAVE_DATA, slot);
  }
  if (now.state == IN_STARTING && before != IN_STARTING) {
    fprintf(stderr, "file select: game %d starts with the %s Sonic and the %s Werehog\n", now.chosen + 1, modes[now.chosen] ? "modern" : "original", hogs[now.chosen] ? "modern" : "original");
    pthread_mutex_lock(&options_lock);
    play_as(now.chosen, earns_super(&now.slots[now.chosen]));
    pthread_mutex_unlock(&options_lock);
  }
  pthread_mutex_lock(&lock);
  look = now;
  pthread_mutex_unlock(&lock);
  atomic_store(&alive_at, time), atomic_store(&alive_frame, gx_frame_number());
  return hand_over;
}

void save_select_data(int slot, int lives, int suns, int moons) {
  pthread_mutex_lock(&lock);
  look.slots[slot].lives = lives, look.slots[slot].suns = suns, look.slots[slot].moons = moons;
  pthread_mutex_unlock(&lock);
}
void save_select_totals(int suns, int moons) {
  pthread_mutex_lock(&lock);
  look.all_suns = suns, look.all_moons = moons;
  pthread_mutex_unlock(&lock);
}

// ---- The drawing, on the picture's thread. ----

// What is drawn once and laid many times. `key` tells what it was drawn of.
enum { DARK_ROW, BRIGHT_ROW = DARK_ROW + SAVE_SLOTS, DETAIL = BRIGHT_ROW + SAVE_SLOTS, BUTTONS = DETAIL + SAVE_SLOTS, FRAME = BUTTONS + 8, SWEEP, BAND, QUESTION, NAME, NOTE, CHOICES, PICTURES = CHOICES + 4,
       SPRITES = PICTURES + 16 };
static MenuSprite sprites[SPRITES];
static float scale;
static Look drawn;

static UiCanvas *renew(int which, uint64_t key, float w, float h) { return menu_sprite_renew(&sprites[which], key, w, h, scale); }
static void lay(UiCanvas *to, int which, float x, float y, float size, float alpha, float light) { menu_sprite_lay(to, &sprites[which], x, y, scale, size, alpha, light); }

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float t) { t = clamp01(t); return 1 - (1 - t) * (1 - t) * (1 - t); }

static const char *say(SelectWord word) { return select_words[word][drawn.language]; }

static float words_at(UiCanvas *c, float x, float y, const char *text, float size, float most, int align, uint32_t color, uint32_t outline, float outline_width) {
  return menu_words(c, x, y, text, size, most, align, color, outline, outline_width, drawn.language == WORDS_JAPANESE);
}

#define NAVY UI_RGBA(0x12, 0x2c, 0x96, 0xff)
#define BLUE UI_RGBA(0x1c, 0x4c, 0xdc, 0xff)
#define WHITE UI_RGBA(0xff, 0xff, 0xff, 0xff)
#define PALE UI_RGBA(0xa8, 0xcc, 0xf4, 0xff)

// The game's card: white falling into blue and coming back paler, or in shade when it isn't the one chosen.
static void card(UiCanvas *c, Box b, int bright) {
  if (bright) {
    ui_fill_box(c, b.x, b.y, b.w, b.h, 12, UI_RGBA(0xa6, 0xc4, 0xff, 0xff), UI_RGBA(0xd2, 0xee, 0xff, 0xff));
    ui_fill_box(c, b.x + 2, b.y + 2, b.w - 4, b.h * 0.4f, 11, WHITE, UI_RGBA(0x5a, 0x86, 0xf4, 0xff));
    ui_fill_box(c, b.x + 2, b.y + b.h * 0.4f - 12, b.w - 4, 24, 0, UI_RGBA(0x5a, 0x86, 0xf4, 0xff), UI_RGBA(0x5a, 0x86, 0xf4, 0xff));
    ui_fill_box(c, b.x + 2, b.y + b.h * 0.4f, b.w - 4, b.h * 0.6f - 2, 11, UI_RGBA(0x5a, 0x86, 0xf4, 0xff), UI_RGBA(0xb4, 0xe2, 0xff, 0xff));
    ui_line_box(c, b.x, b.y, b.w, b.h, 12, 3, WHITE);
  } else {
    ui_fill_box(c, b.x, b.y, b.w, b.h, 12, UI_RGBA(0x36, 0x48, 0x88, 0xe8), UI_RGBA(0x24, 0x54, 0x86, 0xe8));
    ui_line_box(c, b.x, b.y, b.w, b.h, 12, 2.5f, UI_RGBA(0x8c, 0xac, 0xd8, 0xff));
  }
}

static void bar(UiCanvas *c, Box b, float radius) {
  ui_fill_box(c, b.x, b.y, b.w, b.h, radius, WHITE, UI_RGBA(0xd8, 0xe8, 0xff, 0xff));
  ui_line_box(c, b.x, b.y, b.w, b.h, radius, 2, UI_RGBA(0x3c, 0x7c, 0xf0, 0xff));
}

static void face(UiCanvas *c, int number, Box b) {
  int side = 0;
  const uint8_t *rgba = save_icons_picture(number, &side);
  if (rgba) ui_picture_fitted(c, rgba, side, side, b.x, b.y, b.w, b.h);
}

// The globe the game shows for a file with nothing in it.
static void nothing(UiCanvas *c, Box b, int words) {
  float r = fminf(b.w, b.h) * 0.38f, x = b.x + b.w / 2, y = b.y + b.h / 2;
  uint32_t line = UI_RGBA(0x7c, 0xb0, 0xf0, 0xff);
  ui_fill_box(c, x - r, y - r, 2 * r, 2 * r, r, UI_RGBA(0x4c, 0x86, 0xe4, 0xff), UI_RGBA(0x22, 0x50, 0xb4, 0xff));
  ui_line_box(c, x - r, y - r, 2 * r, 2 * r, r, r * 0.06f, line);
  ui_line_box(c, x - r * 0.45f, y - r, r * 0.9f, 2 * r, r * 0.45f, r * 0.05f, line);
  ui_line(c, x - r, y, x + r, y, r * 0.05f, line);
  ui_line(c, x - r * 0.85f, y - r * 0.5f, x + r * 0.85f, y - r * 0.5f, r * 0.05f, line);
  ui_line(c, x - r * 0.85f, y + r * 0.5f, x + r * 0.85f, y + r * 0.5f, r * 0.05f, line);
  if (words) words_at(c, x, y, say(SELECT_NO_PICTURE), r * 0.42f, b.w - 12, UI_ALIGN_CENTER, WHITE, UI_RGBA(0x1c, 0x44, 0xa8, 0xff), 3);
}

// Which Sonic a game is played with: lit for the modern one, in shade for the original.
static void mode_mark(UiCanvas *c, Box b, int modern, int on, float size) {
  if (on) {
    ui_fill_box(c, b.x, b.y, b.w, b.h, b.h * 0.24f, modern ? UI_RGBA(0x2c, 0xc4, 0xff, 0xff) : UI_RGBA(0x4c, 0x6c, 0xd8, 0xff), modern ? UI_RGBA(0x10, 0x5c, 0xf0, 0xff) : UI_RGBA(0x1c, 0x30, 0x90, 0xff));
    ui_line_box(c, b.x, b.y, b.w, b.h, b.h * 0.24f, 2.5f, modern ? WHITE : UI_RGBA(0xb0, 0xc8, 0xff, 0xff));
  } else {
    ui_fill_box(c, b.x, b.y, b.w, b.h, b.h * 0.24f, UI_RGBA(0x24, 0x3c, 0x80, 0x70), UI_RGBA(0x24, 0x3c, 0x80, 0x70));
    ui_line_box(c, b.x, b.y, b.w, b.h, b.h * 0.24f, 2, UI_RGBA(0x6c, 0x90, 0xd8, 0x90));
  }
  words_at(c, b.x + b.w / 2, b.y + b.h / 2, say(modern ? SELECT_MODERN : SELECT_ORIGINAL), size, b.w - 12, UI_ALIGN_CENTER, on ? WHITE : UI_RGBA(0xd4, 0xe2, 0xff, 0xc0),
        on ? UI_RGBA(0x08, 0x20, 0x70, 0xff) : 0, 2);
}

static uint64_t slot_key(const Slot *slot, int more) {
  uint64_t key = menu_hash(slot, sizeof *slot, 0xcbf29ce484222325ull);
  int also[4] = {drawn.language, drawn.all_suns, drawn.all_moons, more};
  return menu_hash(also, sizeof also, key);
}

static void draw_row(int i, int bright, float w) {
  const Slot *slot = &drawn.slots[i];
  UiCanvas *c = renew((bright ? BRIGHT_ROW : DARK_ROW) + i, slot_key(slot, bright), w, ROW_HIGH);
  if (!c) return;
  char text[96];
  card(c, (Box){1, 1, w - 2, ROW_HIGH - 2}, bright);
  Box picture = {9, 8, 92, ROW_HIGH - 16};
  ui_fill_box(c, picture.x, picture.y, picture.w, picture.h, 8, bright ? UI_RGBA(0xf4, 0xfa, 0xff, 0xff) : UI_RGBA(0x5a, 0x74, 0xac, 0xff), bright ? UI_RGBA(0x8c, 0xb8, 0xff, 0xff) : UI_RGBA(0x1c, 0x3c, 0x7c, 0xff));
  ui_line_box(c, picture.x, picture.y, picture.w, picture.h, 8, 2, bright ? BLUE : UI_RGBA(0x7c, 0x9c, 0xd4, 0xff));
  if (slot->empty) nothing(c, picture, 0); else face(c, slot->icon, (Box){picture.x + 4, picture.y + 2, picture.w - 8, picture.h - 4});
  float left = 114, chip = fminf(150, w * 0.26f), room = w - left - chip - 26;
  if (slot->empty) snprintf(text, sizeof text, "%s: %d", say(SELECT_DATA), i + 1); else snprintf(text, sizeof text, "%s: %d   -   %d%%", say(SELECT_DATA), i + 1, slot->percent);
  words_at(c, left, 24, text, 21, room, UI_ALIGN_LEFT, bright ? NAVY : PALE, 0, 0);
  if (slot->empty) snprintf(text, sizeof text, "%s", say(SELECT_EMPTY)); else snprintf(text, sizeof text, say(SELECT_NAME), i + 1);
  words_at(c, left, 54, text, 32, room, UI_ALIGN_LEFT, bright ? (slot->empty ? UI_RGBA(0x3c, 0x64, 0xd0, 0xff) : BLUE) : slot->empty ? UI_RGBA(0x86, 0xa4, 0xd4, 0xff) : WHITE, 0, 0);
  if (!slot->empty) mode_mark(c, (Box){w - chip - 14, 21, chip, 40}, slot->modern, 1, 23);
}

static void medals(UiCanvas *c, Box b, int moons, int have, int all, int modern) {
  char text[32];
  bar(c, b, 10);
  ui_fill_box(c, b.x + 2, b.y + 2, b.w - 4, 32, 9, UI_RGBA(0x64, 0x98, 0xf8, 0xff), UI_RGBA(0x3c, 0x74, 0xec, 0xff));
  words_at(c, b.x + b.w / 2, b.y + 18, say(moons ? SELECT_MOONS : SELECT_SUNS), 23, b.w - 20, UI_ALIGN_CENTER, WHITE, 0, 0);
  const int which = moons ? BADGE_MOON : BADGE_SUN;
  if (modern || !badge_original(c, which, b.x + 10, b.y + 36, 58)) badge(c, which, 0, b.x + 10, b.y + 36, 58);
  snprintf(text, sizeof text, "/%d", all);
  float right = b.x + b.w - 18, wide = words_at(c, right, b.y + 68, text, 30, 0, UI_ALIGN_RIGHT, BLUE, 0, 0);
  snprintf(text, sizeof text, moons ? "%02d" : "%03d", have);
  words_at(c, right - wide - 6, b.y + 64, text, 46, 0, UI_ALIGN_RIGHT, NAVY, 0, 0);
}
static Box medals_box(float w, int moons) { float each = (w - 54) / 2; return (Box){18 + (float)moons * (each + 18), 294, each, 118}; }

// The three parts of how far a game is.
static Box part_box(float w, int i) {
  Box all = progress_box(w);
  float left = all.w * 0.24f, each = (all.w - left - 18 - 2 * 22) / 3;
  return (Box){all.x + left + (float)i * (each + 22), all.y + 14, each, 70};
}
static int part_have(const Slot *slot, int i) { return i == 0 ? slot->cleared : i == 1 ? slot->golds : slot->items; }

// The chosen game, large. Its icon and how full its medals' lines are move, and are drawn apart.
static void draw_detail(int i, float w) {
  const Slot *slot = &drawn.slots[i];
  UiCanvas *c = renew(DETAIL + i, slot_key(slot, 2), w, DETAIL_HIGH);
  if (!c) return;
  char text[96];
  card(c, (Box){1, 1, w - 2, DETAIL_HIGH - 2}, 1);
  ui_fill_box(c, 18, 18, 260, 260, 14, UI_RGBA(0xf6, 0xfb, 0xff, 0xff), UI_RGBA(0x8c, 0xb8, 0xff, 0xff));
  ui_line_box(c, 18, 18, 260, 260, 14, 3, BLUE);
  if (slot->empty) nothing(c, (Box){28, 48, 240, 224}, 1);
  float left = 296, room = w - left - 18;
  bar(c, (Box){left, 18, room, 72}, 10);
  ui_fill_box(c, left + 14, 34, 9, 40, 2, BLUE, NAVY);
  if (slot->empty) snprintf(text, sizeof text, "%s", say(SELECT_EMPTY)); else snprintf(text, sizeof text, say(SELECT_NAME), i + 1);
  words_at(c, left + 36, 54, text, 44, room - 54, UI_ALIGN_LEFT, BLUE, 0, 0);
  if (!slot->empty) {
    // The date, on the game's blue tongue.
    float start = left + room * 0.18f;
    UiPoint tongue[] = {{start + 44, 100}, {w - 22, 100}, {w - 22, 142}, {start, 142}}, behind[] = {{start + 20, 100}, {start + 44, 100}, {start, 142}, {start - 24, 142}};
    ui_fill_shape(c, behind, 4, 2, UI_RGBA(0x1c, 0x4c, 0xdc, 0xff), UI_RGBA(0x1c, 0x6c, 0xec, 0xff));
    ui_fill_shape(c, tongue, 4, 2, UI_RGBA(0x4c, 0xb0, 0xff, 0xff), UI_RGBA(0xa8, 0xec, 0xff, 0xff));
    snprintf(text, sizeof text, "%02d/%02d/%04d  %02d:%02d", slot->day, slot->month, slot->year, slot->hour, slot->minute);
    words_at(c, w - 36, 122, text, 30, room * 0.7f, UI_ALIGN_RIGHT, NAVY, 0, 0);
    // The lives, and how it is played beside them.
    float part = (room - 14) * 0.42f;
    for (int i = 0; i < 2; i++) {
      Box b = {left + (float)i * (part + 14), 156, i ? room - part - 14 : part, 122};
      bar(c, b, 10);
      ui_fill_box(c, b.x + 2, b.y + 2, b.w - 4, 32, 9, UI_RGBA(0x64, 0x98, 0xf8, 0xff), UI_RGBA(0x3c, 0x74, 0xec, 0xff));
      words_at(c, b.x + b.w / 2, b.y + 18, say(i ? SELECT_MODE : SELECT_LIVES), 23, b.w - 20, UI_ALIGN_CENTER, WHITE, 0, 0);
      if (i) mode_mark(c, (Box){b.x + 14, b.y + 48, b.w - 28, 58}, slot->modern, 1, 34);
      else {
        if (slot->modern || !badge_original(c, BADGE_DAY, b.x + 8, b.y + 38, 84)) badge(c, BADGE_DAY, 0, b.x + 8, b.y + 38, 84);
        snprintf(text, sizeof text, "%d", slot->lives);
        words_at(c, b.x + b.w - 20, b.y + 78, text, 58, b.w - 112, UI_ALIGN_RIGHT, NAVY, 0, 0);
      }
    }
    medals(c, medals_box(w, 0), 0, slot->suns, drawn.all_suns, slot->modern);
    medals(c, medals_box(w, 1), 1, slot->moons, drawn.all_moons, slot->modern);
  }
  if (slot->empty) return;
  Box all = progress_box(w);
  ui_fill_box(c, all.x, all.y, all.w, all.h, 12, UI_RGBA(0x10, 0x22, 0x74, 0xf0), UI_RGBA(0x18, 0x44, 0x9c, 0xf0));
  ui_line_box(c, all.x, all.y, all.w, all.h, 12, 2.5f, UI_RGBA(0x9c, 0xc8, 0xff, 0xff));
  words_at(c, all.x + 18, all.y + 24, say(SELECT_PROGRESS), 23, all.w * 0.24f - 20, UI_ALIGN_LEFT, PALE, 0, 0);
  snprintf(text, sizeof text, "%d%%", slot->percent);
  words_at(c, all.x + 18, all.y + 64, text, 58, all.w * 0.24f - 20, UI_ALIGN_LEFT, slot->percent == 100 ? UI_RGBA(0xff, 0xdc, 0x6c, 0xff) : WHITE, UI_RGBA(0x08, 0x18, 0x60, 0xff), 3);
  for (int i = 0; i < 3; i++) {
    Box b = part_box(w, i);
    snprintf(text, sizeof text, "%d/%d", part_have(slot, i), i == 2 ? ITEMS : slot->stages);
    int narrow = b.w < 170;  // In 4:3 the number goes under its name.
    float wide = words_at(c, b.x + b.w, b.y + (narrow ? 33 : 26), text, narrow ? 23 : 25, 0, UI_ALIGN_RIGHT, WHITE, 0, 0);
    words_at(c, b.x, b.y + (narrow ? 8 : 26), say((SelectWord)(SELECT_STORY + i)), narrow ? 21 : 23, narrow ? b.w : b.w - wide - 10, UI_ALIGN_LEFT, PALE, 0, 0);
  }
}

static void draw_button(int which, SelectWord word, int lit, float w, float h) {
  UiCanvas *c = renew(which, (uint64_t)word * 64 + (uint64_t)lit * 32 + (uint64_t)drawn.language, w, h);
  if (!c) return;
  ui_fill_box(c, 1, 1, w - 2, h - 2, 5, lit ? WHITE : UI_RGBA(0x1c, 0x58, 0xb4, 0xf0), lit ? UI_RGBA(0x8c, 0xc4, 0xff, 0xff) : UI_RGBA(0x24, 0x34, 0x98, 0xf0));
  ui_line_box(c, 1, 1, w - 2, h - 2, 5, 3, lit ? WHITE : UI_RGBA(0x5c, 0x9c, 0xf8, 0xff));
  words_at(c, w / 2, h / 2, say(word), 32, w - 28, UI_ALIGN_CENTER, lit ? BLUE : UI_RGBA(0xb4, 0xd4, 0xff, 0xff), lit ? 0 : UI_RGBA(0x10, 0x28, 0x78, 0xff), 2);
}

static void draw_frame(const Places *p) {
  float w = p->frame.w, h = p->frame.h;
  UiCanvas *c = renew(FRAME, 1, w, h);
  if (c) {
    ui_fill_box(c, 2, 2, w - 4, h - 4, 10, UI_RGBA(0x04, 0x10, 0x4c, 0xe8), UI_RGBA(0x10, 0x34, 0x58, 0xe8));
    // The blue light along the inside of the game's frame.
    for (int i = 0; i < 14; i++) ui_line_box(c, 8 + (float)i * 2, 8 + (float)i * 2, w - 16 - (float)i * 4, h - 16 - (float)i * 4, 8, 2.2f, UI_RGBA(0x1c, 0x74, 0xf4, (uint32_t)(0xc0 * (1 - i / 14.0f) * (1 - i / 14.0f))));
    ui_line_box(c, 1, 1, w - 2, h - 2, 10, 3, UI_RGBA(0x9c, 0xc4, 0xec, 0xff));
    ui_line_box(c, 7, 7, w - 14, h - 14, 8, 3, UI_RGBA(0x2c, 0x84, 0xf8, 0xff));
  }
  if ((c = renew(SWEEP, 2, p->frame.w - 16, 96)) != 0) {
    for (int i = 0; i < 2; i++) ui_fill_box(c, 0, i ? 48 : 0, w, 48, 0, UI_RGBA(0x2c, 0x8c, 0xff, i ? 0x90 : 0), UI_RGBA(0x2c, 0x8c, 0xff, i ? 0 : 0x90));
    ui_fill_box(c, 0, 46, w, 4, 0, UI_RGBA(0xb4, 0xe4, 0xff, 0xff), UI_RGBA(0xb4, 0xe4, 0xff, 0xff));
  }
  if ((c = renew(BAND, 3, p->wide + 4, 596)) != 0) {
    ui_fill_box(c, -4, 0, p->wide + 12, 596, 0, UI_RGBA(0x04, 0x14, 0x5c, 0xe4), UI_RGBA(0x0c, 0x30, 0x54, 0xe4));
    ui_fill_box(c, -4, 0, p->wide + 12, 60, 0, UI_RGBA(0x1c, 0x74, 0xf4, 0x90), UI_RGBA(0x1c, 0x74, 0xf4, 0));
    ui_fill_box(c, -4, 536, p->wide + 12, 60, 0, UI_RGBA(0x1c, 0x74, 0xf4, 0), UI_RGBA(0x1c, 0x74, 0xf4, 0x90));
    for (int i = 0; i < 2; i++) ui_fill_box(c, -4, i ? 592 : 0, p->wide + 12, 4, 0, UI_RGBA(0x8c, 0xcc, 0xff, 0xff), UI_RGBA(0x8c, 0xcc, 0xff, 0xff));
    float half = fminf(p->wide / 2 - 90, 720);
    for (int i = 0; i < 2; i++) ui_fill_box(c, p->wide / 2 - half, i ? 492 : 72, 2 * half, 2.5f, 0, UI_RGBA(0x5c, 0xac, 0xff, 0xff), UI_RGBA(0x5c, 0xac, 0xff, 0xff));
  }
}

static void draw_icon(int number) {
  if (number < 0 || number >= 16) return;
  UiCanvas *c = renew(PICTURES + number, 4, 230, 230);
  if (c) face(c, number, (Box){0, 0, 230, 230});
}

// How far each movement is. They start as the game's do: a line that widens and opens into the
// frame with a light running down it, cards that come in one after another, a band that opens over the
// list for a question, the chosen one growing, its light coming and going.
static struct {
  uint64_t opened_at, last, moved_at, asked_at, left_at, moded_at;
  int state, chosen, was, option, across, question, moderns;
  float grown[SAVE_SLOTS], open, lit[8], fill;
} move;
static unsigned serial;

static float toward(float from, float to, float seconds, float quick) { return from + (to - from) * (1 - expf(-seconds * quick)); }
static float since(uint64_t now, uint64_t at) { return at && now > at ? (float)(now - at) / 1e9f : 0; }

int save_select_wanted(uint64_t now, unsigned *number) {
  static int there_before;
  if (ready() && atomic_exchange(&loaded, 0)) {
    modes_load();
    int slot = rd8(GAME_LAST_SLOT);
    if (slot < SAVE_SLOTS) play_as(slot, save_select_super());
  }
  static unsigned pulse;
  int there = ready() && save_select_showing();
  if (!there) { there_before = 0; return 0; }
  pthread_mutex_lock(&lock);
  Look latest = look;
  pthread_mutex_unlock(&lock);
  if (!there_before) memset(&move, 0, sizeof move), move.opened_at = move.moved_at = move.asked_at = move.last = now, move.chosen = move.was = latest.chosen, move.state = latest.state;
  there_before = 1;
  int changed = memcmp(&latest, &drawn, sizeof latest) != 0;
  drawn = latest;
  uint64_t latest_change = move.opened_at;
  if (move.moved_at > latest_change) latest_change = move.moved_at;
  if (move.asked_at > latest_change) latest_change = move.asked_at;
  if (move.left_at > latest_change) latest_change = move.left_at;
  if (move.moded_at > latest_change) latest_change = move.moded_at;
  // While something moves it is drawn with every picture; otherwise only its light changes, slowly.
  unsigned step = (unsigned)(now / 50000000ull);
  if (changed || now - latest_change < 1300000000ull || step != pulse) serial++;
  pulse = step;
  *number = serial;
  return 1;
}

static void hair(UiCanvas *c, float x, float y, float w, float h, float alpha) {
  uint32_t color = UI_RGBA(0xe4, 0xf4, 0xff, (uint32_t)(255 * clamp01(alpha)));
  ui_fill_box(c, x, y, w, h, 0, color, color);
}

static int question_of(int state) {
  switch (state) {
  case IN_GAME: return ASK_PLAY;
  case IN_NEW: return ASK_CREATE;
  case IN_ERASE: return ASK_ERASE;
  case IN_COPY: return ASK_COPY;
  case IN_COPY_TO: return drawn.slots[drawn.chosen].empty ? ASK_COPY_HERE : ASK_COPY_OVER;
  case IN_ICONS: return ASK_ICON;
  case IN_USE_ICON: return ASK_USE_ICON;
  }
  return -1;
}

static void lay_detail(UiCanvas *c, int slot, float x, float y, float size, float alpha, float w, float beat, float icon_lit) {
  const Slot *s = &drawn.slots[slot];
  lay(c, DETAIL + slot, x, y, size, alpha, 0);
  if (s->empty) return;
  float grow = 1 + 0.07f * icon_lit * (0.6f + 0.4f * beat);
  if (icon_lit > 0.02f) {
    uint32_t light = UI_RGBA(0x1c, 0x9c, 0xff, (uint32_t)(255 * icon_lit * (0.5f + 0.5f * beat) * alpha));
    ui_line_box(c, x + 12 * size, y + 12 * size, 272 * size, 272 * size, 18 * size, 8 * size, light);
  }
  if (s->icon >= 0 && s->icon < 16) lay(c, PICTURES + s->icon, x + (148 - 115 * grow) * size, y + (150 - 115 * grow) * size, size * grow, alpha, 0);
  static const uint32_t colors[5][2] = {{UI_RGBA(0xff, 0xc0, 0x5c, 0xff), UI_RGBA(0xe4, 0x7c, 0x2c, 0xff)}, {UI_RGBA(0x5c, 0xe4, 0xf4, 0xff), UI_RGBA(0x1c, 0x94, 0xc4, 0xff)},
                                        {UI_RGBA(0x7c, 0xf0, 0xff, 0xff), UI_RGBA(0x2c, 0xa4, 0xff, 0xff)}, {UI_RGBA(0xff, 0xec, 0x8c, 0xff), UI_RGBA(0xf4, 0xb4, 0x2c, 0xff)},
                                        {UI_RGBA(0x9c, 0xf8, 0xb4, 0xff), UI_RGBA(0x2c, 0xc4, 0x7c, 0xff)}};
  for (int i = 0; i < 5 && alpha > 0.5f; i++) {
    Box b = i < 2 ? medals_box(w, i) : part_box(w, i - 2);
    int have = i == 0 ? s->suns : i == 1 ? s->moons : part_have(s, i - 2), all = i == 0 ? drawn.all_suns : i == 1 ? drawn.all_moons : i == 4 ? ITEMS : s->stages;
    b = i < 2 ? (Box){b.x + 18, b.y + 97, b.w - 36, 11} : (Box){b.x, b.y + 50, b.w, 13};
    float part = all > 0 ? clamp01((float)have / (float)all) * move.fill : 0;
    uint32_t behind = i < 2 ? UI_RGBA(0x9c, 0xb8, 0xec, 0xff) : UI_RGBA(0x08, 0x14, 0x50, 0xff);
    ui_fill_box(c, x + b.x * size, y + b.y * size, b.w * size, b.h * size, b.h / 2 * size, behind, behind);
    if (part > 0) ui_fill_box(c, x + b.x * size, y + b.y * size, fmaxf(b.w * part, b.h) * size, b.h * size, b.h / 2 * size, colors[i][0], colors[i][1]);
  }
}

static void draw_choice(int original, int on, float w, float h) {
  UiCanvas *c = renew(CHOICES + original * 2 + on, (uint64_t)drawn.language * 4 + (uint64_t)original * 2 + (uint64_t)on, w, h);
  if (!c) return;
  card(c, (Box){1, 1, w - 2, h - 2}, on);
  mode_mark(c, (Box){22, 22, w - 44, 76}, !original, on, 46);
  // What it is, in as many lines as it takes: Japanese has no spaces, and breaks where the text says.
  const char *text = say(original ? ABOUT_ORIGINAL : ABOUT_MODERN);
  char line[160];
  float y = 134;
  while (*text) {
    size_t length = strcspn(text, "\n");
    snprintf(line, sizeof line, "%.*s", (int)length, text);
    words_at(c, w / 2, y, line, 28, w - 40, UI_ALIGN_CENTER, on ? NAVY : PALE, 0, 0);
    text += length + (text[length] != 0), y += 42;
  }
}

void save_select_draw(UiCanvas *c, uint64_t now) {
  scale = (float)c->height / 1024;
  picture_wide = (float)c->width / scale;
  float scale_was = c->scale, seconds = fminf(since(now, move.last), 0.1f);
  c->scale = scale;
  move.last = now;
  Places p = places();
  int asking = drawn.state >= IN_GAME && drawn.state < IN_STARTING, listing = !asking && drawn.state < IN_STARTING;
  if (drawn.chosen != move.chosen) move.was = move.chosen, move.chosen = drawn.chosen, move.moved_at = now, move.fill = 0;
  if (drawn.state != move.state) {
    if (drawn.state >= IN_STARTING) move.left_at = now;
    else move.asked_at = now, move.left_at = 0;
    move.state = drawn.state;
  }
  if (drawn.option != move.option || drawn.across != move.across) move.option = drawn.option, move.across = drawn.across, move.moded_at = now;
  int moderns = 0;
  for (int i = 0; i < SAVE_SLOTS; i++) moderns |= drawn.slots[i].modern << i;
  if (moderns != move.moderns) move.moderns = moderns, move.moded_at = now;

  float opened = since(now, move.opened_at), leaving = drawn.state >= IN_STARTING ? 1 - clamp01(since(now, move.left_at) / 0.35f) : 1;
  float beat = 0.5f + 0.5f * sinf((float)(now % 6283185307ull) / 1e9f * 4);
  move.open = toward(move.open, asking ? 1 : 0, seconds, 11);
  if (fabsf(move.open - (asking ? 1 : 0)) < 0.004f) move.open = asking ? 1 : 0;
  if (opened > 0.8f) move.fill = toward(move.fill, 1, seconds, 6);

  draw_frame(&p);
  for (int i = 0; i < SAVE_SLOTS; i++) draw_row(i, 0, p.row_w), draw_row(i, 1, p.row_w), draw_icon(drawn.slots[i].icon);
  draw_detail(drawn.chosen, p.detail.w);

  // The frame: a white line that widens, then opens.
  float widen = ease(opened / 0.22f), unfold = ease((opened - 0.2f) / 0.3f) * (0.15f + 0.85f * leaving), dim = 1 - 0.78f * move.open, middle = p.frame.y + p.frame.h / 2;
  if (unfold < 0.995f) {
    float half = p.frame.h / 2 * unfold;
    // Only the part of the frame that has opened.
    UiCanvas part = *c;
    int first = (int)((middle - half) * scale), last = (int)((middle + half) * scale);
    if (first < 0) first = 0;
    if (last > c->height) last = c->height;
    if (last > first) {
      part.pixels += (size_t)first * c->width * 4, part.height = last - first;
      lay(&part, FRAME, p.frame.x, p.frame.y - (float)first / scale, 1, leaving, 0);
    }
    float wide = p.frame.w * widen, line = leaving * (1.2f - unfold);
    hair(c, p.middle - wide / 2, middle - half - 3, wide, 6 * (1 - unfold * 0.5f), line);
    hair(c, p.middle - wide / 2, middle + half - 3, wide, 6 * (1 - unfold * 0.5f), line);
  } else lay(c, FRAME, p.frame.x, p.frame.y, 1, dim, 0);

  // The list: each card comes in from the side after the one above it.
  for (int turn = 0; turn < 2; turn++) {
    for (int i = 0; i < SAVE_SLOTS; i++) {
      if ((i == drawn.chosen) != turn) continue;  // The chosen one last, over the others.
      if (!turn || opened > 0.5f) move.grown[i] = toward(move.grown[i], i == drawn.chosen ? 1 : 0, seconds, 16);
      float in = ease((opened - 0.42f - 0.06f * (float)i) / 0.32f), out = drawn.state >= IN_STARTING ? 1 - leaving : 0;
      float shown = in * dim * leaving, y = (float)(ROW_TOP + i * ROW_STEP), grown = move.grown[i], size = 1 + 0.035f * grown;
      float x = p.row_x - (1 - in) * 130 - out * 160 + 14 * grown - 40 * move.open, up = ROW_HIGH * (size - 1) / 2;
      int source = drawn.state == IN_WHERE && i == drawn.from;
      if (grown < 0.98f) lay(c, DARK_ROW + i, x, y - up, size, shown, 0);
      if (grown > 0.02f) lay(c, BRIGHT_ROW + i, x, y - up, size, shown * grown, 0.12f * beat * grown);
      if (source) ui_line_box(c, x - 4, y - 4, p.row_w + 8, ROW_HIGH + 8, 14, 5, UI_RGBA(0x5c, 0xe4, 0xff, (uint32_t)(255 * shown * (0.45f + 0.55f * beat))));
    }
  }

  // The light that runs down the frame as it opens, and over the card just chosen.
  if (opened > 0.35f && opened < 1.05f) lay(c, SWEEP, p.frame.x + 8, p.frame.y + 8 + (p.frame.h - 112) * ease((opened - 0.35f) / 0.7f), 1, leaving * sinf((opened - 0.35f) / 0.7f * 3.14159f), 0);
  float moved = since(now, move.moved_at);
  if (listing && opened > 1.05f && moved < 0.4f) lay(c, SWEEP, p.frame.x + 8, (float)(ROW_TOP + drawn.chosen * ROW_STEP) - 40 + 60 * moved / 0.4f, 1, 0.75f * (1 - moved / 0.4f), 0);

  // The chosen game: beside the list, or in the middle under a question.
  float came = fminf(ease((opened - 0.55f) / 0.35f), 1), turned = ease(moved / 0.26f);
  float size = 1 + (OPEN_SIZE - 1) * move.open;
  float x = p.detail.x + (p.middle - p.detail.w * OPEN_SIZE / 2 - p.detail.x) * move.open, y = p.detail.y + (268 - p.detail.y) * move.open;
  if (move.open > 0.002f) {
    // The band across the screen, opening from its middle.
    float half = 298 * move.open;
    UiCanvas part = *c;
    int first = (int)((490 - half) * scale), last = (int)((490 + half) * scale);
    if (first < 0) first = 0;
    if (last > first) {
      part.pixels += (size_t)first * c->width * 4, part.height = last - first;
      lay(&part, BAND, -2, 192 - (float)first / scale, 1, move.open * leaving, 0);
    }
    if (move.open < 0.98f) hair(c, 0, 490 - half - 2, p.wide, 4, 1 - move.open), hair(c, 0, 490 + half - 2, p.wide, 4, 1 - move.open);
  }
  int hidden = drawn.state == IN_ICONS || drawn.state == IN_USE_ICON || drawn.state == IN_COPY_TO || drawn.state == IN_NEW;
  float asked = since(now, move.asked_at), kind = hidden ? 1 - ease(asked / 0.18f) : 1;
  float icon_lit = drawn.state == IN_GAME && drawn.across == 0 ? 1 : 0;
  lay_detail(c, drawn.chosen, x + (1 - came) * 160 + (1 - turned) * 46 + (1 - leaving) * 160, y, size, came * leaving * kind * (0.25f + 0.75f * turned), p.detail.w, beat, icon_lit);
  if (opened > 1.05f && moved < 0.26f && listing && move.was != drawn.chosen) lay(c, DETAIL + move.was, x - turned * 46, y, size, (1 - turned) * 0.6f, 0);

  // The question, its buttons and what else it shows, one after another.
  int question = question_of(drawn.state);
  char text[128];
  if (question >= 0 && leaving > 0) {
    UiCanvas *q = renew(QUESTION, (uint64_t)question * 8 + (uint64_t)drawn.language, 1300, 64);
    if (q) words_at(q, 650, 32, say((SelectWord)question), 40, 1280, UI_ALIGN_CENTER, WHITE, UI_RGBA(0x08, 0x18, 0x50, 0xff), 3);
    float in = ease((asked - 0.12f) / 0.22f);
    lay(c, QUESTION, p.middle - 650, 198 - 10 * (1 - in), 1, in, 0);
    const SelectWord *words;
    int count = buttons_of(drawn.state, &words);
    for (int i = 0; i < count; i++) {
      Box b = button_box(&p, count, i);
      int across = drawn.state == IN_GAME || drawn.state == IN_ICONS || drawn.state == IN_NEW ? 1 : 0;
      int lit = drawn.option == i && (drawn.across == across || (drawn.state != IN_GAME && drawn.state != IN_ICONS));
      if (drawn.state == IN_ICONS) lit = drawn.across == 1;
      draw_button(BUTTONS + i * 2 + lit, words[i], lit, b.w, b.h);
      float up = ease((asked - 0.18f - 0.05f * (float)i) / 0.22f), larger = lit ? 1 + 0.03f * beat : 1;
      lay(c, BUTTONS + i * 2 + lit, b.x - b.w * (larger - 1) / 2, b.y - b.h * (larger - 1) / 2 + 26 * (1 - up), larger, up, lit ? 0.3f * beat : 0);
    }
    if (drawn.state == IN_ICONS) {
      for (int i = 0; i < drawn.icons; i++) {
        Box b = icon_box(&p, i);
        int lit = drawn.across == 0 && drawn.option == i, number = drawn.icon_ids[i];
        if (number < 0 || number >= 16) continue;
        draw_icon(number);
        float up = ease((asked - 0.12f - 0.035f * (float)i) / 0.25f), larger = (lit ? 1.14f + 0.04f * beat : 1) * up;
        ui_fill_box(c, b.x, b.y, b.w, b.h, 16, UI_RGBA(0x3c, 0x7c, 0xf0, (uint32_t)((lit ? 0xe0 : 0x50) * up)), UI_RGBA(0x9c, 0xdc, 0xff, (uint32_t)((lit ? 0xe0 : 0x30) * up)));
        ui_line_box(c, b.x, b.y, b.w, b.h, 16, lit ? 5 : 2.5f, lit ? WHITE : UI_RGBA(0x6c, 0xa8, 0xf4, (uint32_t)(0xc0 * up)));
        float side = 156 * larger;
        if (up > 0.05f) lay(c, PICTURES + number, b.x + b.w / 2 - side / 2, b.y + b.h / 2 - side / 2, side / 230, up, 0);
      }
    } else if (drawn.state == IN_NEW) {
      for (int i = 0; i < 2; i++) {
        Box b = choice_box(&p, i);
        int on = drawn.slots[drawn.chosen].modern == !i;
        draw_choice(i, on, b.w, b.h);
        float up = ease((asked - 0.12f - 0.07f * (float)i) / 0.28f), larger = on ? 1 + 0.012f * beat : 0.96f;
        lay(c, CHOICES + i * 2 + on, b.x + b.w * (1 - larger) / 2 + (i ? 60 : -60) * (1 - up), b.y + b.h * (1 - larger) / 2, larger, up * (on ? 1 : 0.8f), on ? 0.1f * beat : 0);
      }
      if ((q = renew(NOTE, (uint64_t)drawn.language * 64 + (uint64_t)(pad_icons_style_now() * 8 + pad_icons_set(pad_icons_style_now())), 1200, 56)) != 0) {
        float wide = pad_icons_draw(q, PAD_MENU_OTHER, 0, 28, 40);
        words_at(q, wide + 12, 28, say(SELECT_CHANGE), 28, 190, UI_ALIGN_LEFT, WHITE, 0, 0);
        words_at(q, 1195, 28, say(SELECT_ONCE), 28, 940, UI_ALIGN_RIGHT, UI_RGBA(0xff, 0xdc, 0x7c, 0xff), 0, 0);
      }
      lay(c, NOTE, p.middle - 600, 616, 1, ease((asked - 0.3f) / 0.3f), 0);
    } else if (drawn.state == IN_USE_ICON) {
      float up = ease((asked - 0.1f) / 0.3f), side = 300 * (0.7f + 0.3f * up);
      if (drawn.picked >= 0 && drawn.picked < 16) draw_icon(drawn.picked), lay(c, PICTURES + drawn.picked, p.middle - side / 2, 440 - side / 2, side / 230, up, 0);
      snprintf(text, sizeof text, say(SELECT_NAME), drawn.chosen + 1);
      if ((q = renew(NAME, (uint64_t)drawn.chosen * 8 + (uint64_t)drawn.language, 800, 60)) != 0) words_at(q, 400, 30, text, 42, 780, UI_ALIGN_CENTER, WHITE, 0, 0);
      lay(c, NAME, p.middle - 400, 612, 1, up, 0);
    } else if (drawn.state == IN_COPY_TO && drawn.from >= 0 && drawn.from < SAVE_SLOTS) {
      float up = ease((asked - 0.1f) / 0.3f), left = p.middle - p.row_w / 2, slide = fmodf(since(now, move.asked_at) * 1.4f, 1);
      lay(c, BRIGHT_ROW + drawn.from, left, 312 - 30 * (1 - up), 1, up, 0);
      lay(c, (drawn.slots[drawn.chosen].empty ? DARK_ROW : BRIGHT_ROW) + drawn.chosen, left, 562 + 30 * (1 - up), 1, up, 0);
      for (int i = 0; i < 3; i++) {
        float at = 426 + 34 * (float)i, bright = 0.35f + 0.65f * fmaxf(0, 1 - fabsf(slide * 3 - (float)i));
        UiPoint arrow[] = {{p.middle - 44, at}, {p.middle + 44, at}, {p.middle, at + 34}};
        uint32_t color = UI_RGBA(0x8c, 0xd4, 0xff, (uint32_t)(255 * bright * up));
        ui_fill_shape(c, arrow, 3, 2, color, color);
      }
    }
  } else if (drawn.state == IN_WHERE) {
    Box b = progress_box(p.detail.w);
    UiCanvas *q = renew(QUESTION, (uint64_t)ASK_WHERE * 8 + (uint64_t)drawn.language, b.w, b.h);
    if (q) {
      ui_fill_box(q, 0, 0, b.w, b.h, 12, UI_RGBA(0x1c, 0x5c, 0xe8, 0xff), UI_RGBA(0x10, 0x2c, 0x98, 0xff));
      ui_line_box(q, 1, 1, b.w - 2, b.h - 2, 12, 3, WHITE);
      words_at(q, b.w / 2, b.h / 2, say(ASK_WHERE), 36, b.w - 30, UI_ALIGN_CENTER, WHITE, UI_RGBA(0x08, 0x20, 0x70, 0xff), 2);
    }
    lay(c, QUESTION, p.detail.x + b.x, p.detail.y + b.y, 1, ease((opened - 0.8f) / 0.3f), 0.15f * beat);
  }
  c->scale = scale_was;
}
