// The options menu (options_menu.h).
//
// The title calls in from the game's thread, where the menu reads the player. A thread of its own draws it, into a
// canvas of its own that the graphics side copies when it changes. Everything is placed in units
// of which the picture is 1024 high, whatever its width, so a wide screen has wider panels.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "audio.h"
#include "cpu.h"
#include "footer_words.h"
#include "gx.h"
#include "gx_backend.h"
#include "gx_between.h"
#include "guest_memory.h"
#include "input.h"
#include "key_map.h"
#include "mouse_pointer.h"
#include "pad_pictures.h"
#include "menu_scenery.h"
#include "option_samples.h"
#include "options_menu.h"
#include "options_state.h"
#include "options_words.h"
#include "save_select.h"
#include "savestate.h"
#include "texture_pack.h"
#include "timeline.h"
#include "window_options.h"

#define state options_state

// The game's settings object: its language (0 Japanese, 1 English, 3 French, 4 German, 5 Italian,
// 6 Spanish), the sound's channels (0 mono, 1 stereo, 2 surround), and vibration, all of which it keeps in its save.
enum { GAME_LANGUAGE = 0x8086f108, GAME_CHANNELS = 0x8086f10a, GAME_VIBRATION = 0x8086f10b };
enum { TABS = 4, NO_ROW = -1 };
enum { PAGE_KEYS = 1, PAGE_PACKS };
// The screen is gone once the title misses calling for this long.
static const uint64_t ALIVE_NS = 200000000ull, FADE_NS = 130000000ull, LEAVE_NS = 300000000ull, MAP_LEAVE_NS = 180000000ull, MAP_BUSY_NS = 3000000000ull, REPEAT_AFTER_NS = 380000000ull, REPEAT_NS = 90000000ull;

static const OptionRow tab_rows[TABS][24] = {
  {ROW_LANGUAGE, ROW_VOICES, ROW_SUBTITLES, OPTION_ROWS},
  {HEAD_PAD, ROW_VIBRATION, ROW_ICONS, ROW_QUICK, ROW_KEYS, HEAD_STYLE, ROW_SONIC, ROW_WEREHOG, OPTION_ROWS},
  {HEAD_VOLUME, ROW_MASTER, ROW_MUSIC, ROW_BATTLE, ROW_EFFECTS, HEAD_OUTPUT, ROW_CHANNELS, OPTION_ROWS},
  {ROW_PRESET,
#ifndef __ANDROID__  // Packs are for the computer's version alone.
   ROW_PACK,
#endif
   HEAD_SCREEN, ROW_WINDOW, ROW_MONITOR, ROW_ASPECT, ROW_SCALE, ROW_FULLSCREEN, ROW_VSYNC, ROW_FPS, ROW_BRIGHTNESS, HEAD_QUALITY, ROW_MSAA, ROW_ALPHA,
   ROW_SMOOTH, ROW_TEXTURES, HEAD_SHADOWS, ROW_SHADOWS, ROW_GI, HEAD_EFFECTS, ROW_BLUR, ROW_FILMS, OPTION_ROWS},
};
static const OptionRow extra_rows[] = {HEAD_EXTRAS, ROW_SHARPNESS, ROW_CONTRAST, ROW_SATURATION, ROW_LINES, ROW_COUNTER, ROW_RESET};
enum { EXTRAS = sizeof extra_rows / sizeof extra_rows[0], MOST_ITEMS = 72 };

typedef struct {
  uint64_t alive_at, opened_at, leaving_at;
  unsigned alive_frame;           // The game's frame at `alive_at`.
  int tab, chosen[TABS], top[TABS];
  int keys;                       // A page of its own is open over the tab: PAGE_KEYS, the keyboard's, or PAGE_PACKS, the texture packs'.
  int keys_chosen, keys_top, character;
  int listening;                  // 1 while it waits for a key, 2 until what was held then is let go.
  uint32_t keys_before, held;
  uint64_t repeat_at;
  uint64_t slid_at;               // Since when a way is held on the frames a second, which then run, and how far they have.
  int slid, unsaved;
  uint64_t slid_sound_at;
  float mouse_x, mouse_y;         // Where the mouse last was, so only moving it moves the choice.
  int mouse_seen, wheel;
  int asks[8], asks_count, asked; // What the title is to do, handed over one at a time.
  int width, height;              // The size the picture is wanted in.
  int over_map;                   // Over the world map: 1 while it is open, 2 until the buttons that closed it are let go.
  uint64_t map_at;                // When the map last took buttons.
  int map_held;                   // Start was down on the map's last frame.
  int dirty, language;
  int wanted, drawn;              // A picture is asked of the painter, and one of the menu since it opened is there.
  unsigned serial;
} Menu;
static Menu the_menu = {.language = WORDS_SPANISH, .dirty = 1};
// A thread of its own draws the picture, from a copy of the menu as it was when asked, so that
// neither the game nor its sound ever waits for the drawing. On that thread this is the copy.
static _Thread_local Menu *menu_here = &the_menu;
#define menu (*menu_here)
static UiCanvas finished;                 // The last picture finished, for the graphics side.
static UiCanvas canvas, backdrop, plain;  // The painter's. `plain` is the scenery and panels with no title on them.
static int titled = -1;                   // The language the backdrop's title is in.
static pthread_cond_t wants_picture = PTHREAD_COND_INITIALIZER;
static atomic_int over_mouse;

static void ask(int what) { if (menu.asks_count < (int)(sizeof menu.asks / sizeof menu.asks[0])) menu.asks[menu.asks_count++] = what; }

// The rows shown: the tab's, or on the keyboard's page whose keys, each action's and the row
// that puts them back.
typedef struct { OptionRow row; int action, reset, pack; } Item;  // `row` is OPTION_ROWS for a page's own: then a pack (from 1), an action, or a character's row (-1).
static int packs_count;
static int items(Item out[MOST_ITEMS]) {
  int count = 0;
  if (menu.keys == PAGE_PACKS) {
    for (; count < packs_count; count++) out[count] = (Item){OPTION_ROWS, -1, 0, count + 1};
    return count;
  }
  if (menu.keys) {
    KeyAction actions[ACTIONS];
    int actions_count = key_map_actions(menu.character, actions);
    out[count++] = (Item){OPTION_ROWS, -1, 0};
    for (int i = 0; i < actions_count; i++) out[count++] = (Item){OPTION_ROWS, (int)actions[i], 0};
    out[count++] = (Item){OPTION_ROWS, -1, 1};
    return count;
  }
  for (const OptionRow *row = tab_rows[menu.tab]; *row != OPTION_ROWS; row++) out[count++] = (Item){*row, -1, 0};
  for (int i = 0; menu.tab == TABS - 1 && i < EXTRAS; i++) out[count++] = (Item){extra_rows[i], -1, 0};
  return count;
}
static int is_heading(const Item *item) { return item->row != OPTION_ROWS && !row_words[item->row].about[WORDS_ENGLISH]; }
static int *chosen(void) { return menu.keys ? &menu.keys_chosen : &menu.chosen[menu.tab]; }
static int *top(void) { return menu.keys ? &menu.keys_top : &menu.top[menu.tab]; }

static int game_byte(uint32_t at) { return host(at) ? *(const uint8_t *)host(at) : 0; }
static int language_now(void) {
  static const int words[] = {WORDS_JAPANESE, WORDS_ENGLISH, WORDS_ENGLISH, WORDS_FRENCH, WORDS_GERMAN, WORDS_ITALIAN, WORDS_SPANISH};
  int code = game_byte(GAME_LANGUAGE);
  return code < (int)(sizeof words / sizeof words[0]) ? words[code] : WORDS_ENGLISH;
}
static const char *say(OptionSay what) { return says[what][menu.language]; }

// The languages in the order the menu goes through them, with the row each has in the game's own panel.
static const struct { int words, row; const char *name; } languages[] = {
  {WORDS_ENGLISH, 1, "ENGLISH"}, {WORDS_SPANISH, 4, "ESPAÑOL"}, {WORDS_FRENCH, 2, "FRANÇAIS"}, {WORDS_GERMAN, 3, "DEUTSCH"}, {WORDS_ITALIAN, 5, "ITALIANO"},
  {WORDS_JAPANESE, 0, "日本語"},
};
enum { LANGUAGES = sizeof languages / sizeof languages[0] };
int options_menu_language(void) { return language_now(); }
static int language_place(void) {
  for (int i = 0; i < LANGUAGES; i++) if (languages[i].words == menu.language) return i;
  return 0;
}

// Each set of button pictures there is, by its style and whether it is the older controller's.
static const struct { int style, older; const char *name; } icon_sets[] = {
  {PAD_ICONS_XBOX, 0, "XBOX"}, {PAD_ICONS_PLAYSTATION, 0, "PLAYSTATION 5"}, {PAD_ICONS_PLAYSTATION, 1, "PLAYSTATION 4"},
  {PAD_ICONS_SWITCH, 0, "NINTENDO PRO"}, {PAD_ICONS_SWITCH, 1, "WII CLASSIC"}, {PAD_ICONS_KEYBOARD, 0, 0},
};
enum { ICON_SETS = sizeof icon_sets / sizeof icon_sets[0] };
static int icons_place(void) {
  for (int i = 0; i < ICON_SETS; i++) if (icon_sets[i].style == state.icons && icon_sets[i].older == (state.older[state.icons] != 0)) return i;
  return 0;
}

static const int formats[] = {VIDEO_FORMAT_WHOLE, VIDEO_FORMAT_4_3, VIDEO_FORMAT_ORIGINAL, VIDEO_FORMAT_16_9};
enum { FORMATS = sizeof formats / sizeof formats[0], MOST_TEXTURES = 4, PERCENT_STEP = 25, LEAST_PERCENT = 50, MOST_PERCENT = 200 };
static int format_place(void) {
  for (int i = 0; i < FORMATS; i++) if (formats[i] == state.format) return i;
  return 0;
}

// The percentage of the window the picture has: the one picked, or the nearest to what it is.
static int percent_now(void) {
  if (state.scale_percent) return state.scale_percent;
  int height = video_settings_drawn_height(), numerator, denominator;
  numerator = state.scale_numerator ? state.scale_numerator : gx_scale_numerator;
  denominator = state.scale_numerator ? state.scale_denominator : gx_scale_denominator;
  if (!height || !denominator) return 100;
  return (int)lrint(456.0 * numerator / denominator * 100 / height);
}

// Whether a row can be changed yet, or now.
static int row_ready(OptionRow row) {
  switch (row) {
  case ROW_MSAA: return gx_samples_most > 1;
  case ROW_ALPHA: return gx_samples_most > 1 && state.samples;
  case ROW_MONITOR: return window_monitors() > 1;
  case ROW_BLUR: return state.modern_sonic;
  case ROW_BATTLE: return state.werehog;
  case ROW_SONIC: case ROW_WEREHOG: return !save_select_mode_locked(menu.over_map);  // Chosen as a game is created.
  default: return 1;
  }
}

static void show_chosen(const Item *all, int count);
typedef struct { char text[64]; int check, level; } Value;  // `check` is 0 or 1 for a box to tick, `level` 0 to 100 for a bar, or -1.

// A pack's name without what its file ends in, and no longer than there is room for.
static void pack_name(const char *name, char *out, size_t size) {
  size_t length = strlen(name);
  if (length > 4 && (!strcasecmp(name + length - 4, ".zip") || !strcasecmp(name + length - 4, ".rar"))) length -= 4;
  const int cut = length > 44;
  if (cut) for (length = 42; (name[length] & 0xc0) == 0x80;) length--;  // Not in the middle of a letter.
  snprintf(out, size, "%.*s%s", (int)length, name, cut ? "..." : "");
}

// The packs: the ones in use first, in the order they go before each other, and then the rest there are.
static char packs[TEXTURE_PACKS_MOST][TEXTURE_PACK_NAME];
static int packs_used;
static void find_packs(void) {
#ifndef __ANDROID__
  static char there[TEXTURE_PACKS_MOST][TEXTURE_PACK_NAME];
  const int count = texture_pack_list(there, TEXTURE_PACKS_MOST);
  packs_count = 0;
  for (const char *from = state.pack; *from && packs_count < TEXTURE_PACKS_USED;) {
    size_t length = strcspn(from, (char[]){TEXTURE_PACK_BETWEEN, 0});
    if (length && length < TEXTURE_PACK_NAME) snprintf(packs[packs_count++], TEXTURE_PACK_NAME, "%.*s", (int)length, from);
    from += length + (from[length] != 0);
  }
  packs_used = packs_count;
  for (int i = 0; i < count && packs_count < TEXTURE_PACKS_MOST; i++) {
    int used = 0;
    for (int k = 0; k < packs_used; k++) used |= !strcmp(packs[k], there[i]);
    if (!used) memcpy(packs[packs_count++], there[i], TEXTURE_PACK_NAME);
  }
#endif
}

// A press of A puts a pack in use, before all the others, or out of it. To the sides one in use
// goes up or down a place, and the choice with it.
static int use_pack(int at, int step) {
  char moved[TEXTURE_PACK_NAME];
  int to = at;
  if (at < packs_used && step) {
    to = at + step;
    if (to < 0 || to >= packs_used) return 0;
  } else if (at < packs_used) to = --packs_used;
  else if (packs_used == TEXTURE_PACKS_USED) return 0;
  else to = 0, packs_used++;
  memcpy(moved, packs[at], sizeof moved);
  if (to < at) memmove(packs[to + 1], packs[to], (size_t)(at - to) * sizeof packs[0]);
  else memmove(packs[at], packs[at + 1], (size_t)(to - at) * sizeof packs[0]);
  memcpy(packs[to], moved, sizeof moved);
  size_t length = 0;
  *state.pack = 0;
  for (int i = 0; i < packs_used; i++) length += (size_t)snprintf(state.pack + length, sizeof state.pack - length, "%s%s", i ? (char[]){TEXTURE_PACK_BETWEEN, 0} : "", packs[i]);
  state.pack_on = packs_used > 0;
  options_pack_changed(), options_save();
  Item all[MOST_ITEMS];
  menu.keys_chosen = to;
  show_chosen(all, items(all));
  return 1;
}

static Value value_of(const Item *item) {
  Value v = {.check = -1, .level = -1};
  const char *plain = 0;
  if (item->row == OPTION_ROWS) {
    static const OptionSay who[KEY_MAP_CHARACTERS] = {SAY_SONIC, SAY_WEREHOG, SAY_MENUS};
    if (item->pack) { if (item->pack <= packs_used) snprintf(v.text, sizeof v.text, "%d", item->pack); else snprintf(v.text, sizeof v.text, "%s", say(SAY_NO)); }
    else if (item->reset) plain = "OK";
    else if (item->action < 0) plain = say(who[menu.character]);
    else key_map_name(key_map_bound(menu.character, (KeyAction)item->action), menu.language, v.text, sizeof v.text);
    if (plain) snprintf(v.text, sizeof v.text, "%s", plain);
    return v;
  }
  switch (item->row) {
  case ROW_LANGUAGE: plain = languages[language_place()].name; break;
  case ROW_VOICES: plain = state.japanese_voices ? "日本語" : "ENGLISH"; break;
  case ROW_SUBTITLES: v.check = !state.no_subtitles; break;
  case ROW_VIBRATION: v.check = game_byte(GAME_VIBRATION) == 1; break;
  case ROW_ICONS: plain = icon_sets[icons_place()].name; if (!plain) plain = say(SAY_KEYBOARD); break;
  case ROW_QUICK: plain = state.quick_ps2 ? "PLAYSTATION 2" : "WII"; break;
  case ROW_KEYS: plain = say(SAY_CONFIGURE); break;
  case ROW_SONIC: plain = say(state.modern_sonic ? SAY_MODERN : SAY_ORIGINAL); break;
  case ROW_WEREHOG: plain = say(state.werehog ? SAY_MODERN : SAY_ORIGINAL); break;
  case ROW_MASTER: v.level = state.volume * 10; break;
  case ROW_MUSIC: v.level = state.music * 10; break;
  case ROW_BATTLE: v.check = state.battle_music || !state.werehog; break;
  case ROW_EFFECTS: v.level = state.effects * 10; break;
  case ROW_CHANNELS: plain = game_byte(GAME_CHANNELS) ? say(game_byte(GAME_CHANNELS) != 2 ? SAY_STEREO : state.headphones ? SAY_HEADPHONES : SAY_SURROUND) : "MONO"; break;
  case ROW_PRESET: plain = state.preset == PRESET_WII ? "WII" : state.preset == PRESET_ULTRA ? "ULTRA" : say(SAY_PRESET_CUSTOM); break;
  case ROW_WINDOW: {
    int width, height;
    if (window_fullscreen()) window_full_size(state.full_height, &width, &height);
    else window_size_now(&width, &height);
    snprintf(v.text, sizeof v.text, "%dx%d", width, height);
    break;
  }
  case ROW_MONITOR: snprintf(v.text, sizeof v.text, "%d", window_monitor_now() + 1); break;
  case ROW_ASPECT: plain = state.format == VIDEO_FORMAT_WHOLE ? say(SAY_AUTO) : state.format == VIDEO_FORMAT_ORIGINAL ? say(SAY_ORIGINAL) : state.format == VIDEO_FORMAT_4_3 ? "4:3" : "16:9"; break;
  case ROW_SCALE: snprintf(v.text, sizeof v.text, "%d%%", percent_now()); break;
  case ROW_FULLSCREEN: v.check = window_fullscreen(); break;
  case ROW_VSYNC: v.check = state.vsync; break;
  case ROW_FPS:
    v.level = (state.frame_rate - OPTIONS_LEAST_FPS) * 100 / (OPTIONS_MOST_FPS - OPTIONS_LEAST_FPS);
    snprintf(v.text, sizeof v.text, "%d", state.frame_rate);
    return v;
  case ROW_BRIGHTNESS: snprintf(v.text, sizeof v.text, "%d%%", state.brightness * 10); break;
  case ROW_MSAA: if (state.samples) snprintf(v.text, sizeof v.text, "%dx", 1 << state.samples); else plain = say(SAY_NO); break;
  case ROW_ALPHA: v.check = state.samples && state.samples_alpha; break;
  case ROW_SMOOTH: v.check = state.smooth; break;
  case ROW_TEXTURES: if (state.textures) snprintf(v.text, sizeof v.text, "%dx", 1 << state.textures); else plain = say(SAY_ORIGINAL); break;
  case ROW_PACK: if (state.pack_on && packs_used > 1) snprintf(v.text, sizeof v.text, "%d PACKS", packs_used); else if (state.pack_on && packs_used) pack_name(packs[0], v.text, sizeof v.text); else plain = say(SAY_NO); break;
  case ROW_SHADOWS: if (state.shadows) snprintf(v.text, sizeof v.text, "%d", options_shadow_size(state.shadows)); else plain = say(SAY_ORIGINAL); break;
  case ROW_GI: plain = say(state.light ? SAY_BICUBIC : SAY_BILINEAR); break;
  case ROW_BLUR: plain = say(state.blur && state.modern_sonic ? SAY_IMPROVED : SAY_ORIGINAL); break;
  case ROW_FILMS: plain = say(state.films ? SAY_FILMS_IMPROVED : SAY_ORIGINAL); break;
  case ROW_SHARPNESS: v.level = state.sharpness * 10; break;
  case ROW_CONTRAST: snprintf(v.text, sizeof v.text, "%d%%", state.contrast * 10); break;
  case ROW_SATURATION: snprintf(v.text, sizeof v.text, "%d%%", state.saturation * 10); break;
  case ROW_LINES: v.level = state.lines * 10; break;
  case ROW_COUNTER: v.check = state.counter; break;
  default: plain = "OK"; break;
  }
  if (plain) snprintf(v.text, sizeof v.text, "%s", plain);
  else if (v.check >= 0) snprintf(v.text, sizeof v.text, "%s", say(v.check ? SAY_YES : SAY_NO));
  else if (v.level >= 0) snprintf(v.text, sizeof v.text, "%d%%", v.level);
  return v;
}

// Moves a value by a step within its ends, or round them when it was a press of A. Returns whether it moved.
static int stepped(int *value, int step, int least, int most, int round) {
  int to = *value + step;
  if (to > most) to = round ? least : most;
  if (to < least) to = round && step < 0 ? most : least;
  if (to == *value) return 0;
  *value = to;
  return 1;
}

static int change_scale(int step, int round) {
  int height = video_settings_drawn_height(), to = percent_now(), quarters, now;
  if (!height) return 0;
  // To the next step that draws the picture at another size, as the ends are the Wii's own size and five times it.
  video_settings_scale_for(to, height, &now);
  to = step > 0 ? to / PERCENT_STEP * PERCENT_STEP + PERCENT_STEP : (to + PERCENT_STEP - 1) / PERCENT_STEP * PERCENT_STEP - PERCENT_STEP;
  int fits = to <= MOST_PERCENT && video_settings_scale_for(to, height, &quarters);
  if (step > 0 && !fits) {
    if (!round) return 0;
    to = LEAST_PERCENT;
  }
  if (to < LEAST_PERCENT) return 0;
  video_settings_scale_for(to, height, &quarters);
  state.scale_percent = to;
  state.scale_numerator = quarters, state.scale_denominator = 4;
  if (quarters != now) options_scale_changed();
  return 1;
}

// The resolution in full screen: how finely the game is drawn, as the picture still fills the
// screen. The scale is a percentage of it: the one picked, or all of it.
static int change_full_size(int step, int round) {
  int to = window_full_step(state.full_height, step, round), quarters;
  if (to < 0) return 0;
  int percent = state.scale_percent ? state.scale_percent : 100;
  state.scale_percent = percent, state.full_height = to;
  video_settings_scale_for(percent, video_settings_drawn_height(), &quarters);
  if (state.scale_numerator * 4 != quarters * state.scale_denominator) {
    state.scale_numerator = quarters, state.scale_denominator = 4;
    options_scale_changed();
  }
  return 1;
}

// Whether changing a row by hand leaves the ready-made graphics for the player's own. In full
// screen the resolution is how finely the game is drawn; in a window it is only the window's size.
static int in_preset(OptionRow row) {
  if (row == ROW_WINDOW) return window_fullscreen();
  return row >= ROW_ASPECT && row <= ROW_RESET && row != ROW_PACK && row != ROW_FULLSCREEN && row != ROW_VSYNC && row != ROW_COUNTER;
}

// Changes a row by a step, left (-1) or right (+1), and puts it into effect. A press of A is a
// step on that goes round. Returns whether anything changed.
static int change(OptionRow row, int step, int round) {
  int to;
  if (!row_ready(row)) return 0;
  switch (row) {
  case ROW_LANGUAGE:
    to = (language_place() + step + LANGUAGES) % LANGUAGES;
    ask(OPTIONS_ASKS_LANGUAGE + languages[to].row);
    return 1;
  case ROW_VOICES: state.japanese_voices = !state.japanese_voices; break;
  case ROW_SUBTITLES: state.no_subtitles = !state.no_subtitles; break;
  case ROW_VIBRATION: ask(OPTIONS_ASKS_VIBRATION + (game_byte(GAME_VIBRATION) == 1)); return 1;
  case ROW_ICONS:
    to = (icons_place() + step + ICON_SETS) % ICON_SETS;
    options_icons_picked();
    state.icons = icon_sets[to].style, state.older[state.icons] = icon_sets[to].older;
    pad_icons_older(state.icons, state.older[state.icons]);
    pad_icons_style(state.icons);
    break;
  case ROW_KEYS:
    if (!round) return 0;
    menu.keys = PAGE_KEYS, menu.keys_chosen = menu.keys_top = 0;
    return 1;
  case ROW_SONIC:  // The modern one can, once that is earned, change into Super Sonic.
    to = state.modern_sonic ? SONIC_ORIGINAL : save_select_super() ? SONIC_SUPER : SONIC_MODERN;
    options_modern_set(to), save_select_mode_changed(state.modern_sonic, state.werehog); break;
  case ROW_WEREHOG: state.werehog = !state.werehog, save_select_mode_changed(state.modern_sonic, state.werehog); break;
  case ROW_MASTER: if (!stepped(&state.volume, step, 0, 10, round)) return 0; audio_set_volume(state.volume * 10); break;
  case ROW_MUSIC: if (!stepped(&state.music, step, 0, 10, round)) return 0; break;
  case ROW_BATTLE: state.battle_music = !state.battle_music; break;
  case ROW_EFFECTS: if (!stepped(&state.effects, step, 0, 10, round)) return 0; break;
  case ROW_CHANNELS: {  // Stereo, surround, and surround for headphones, which is the game's surround as well.
    int surround = game_byte(GAME_CHANNELS) == 2;
    to = ((surround ? 1 + state.headphones : 0) + step + 3) % 3;
    state.headphones = to == 2;
    if ((to != 0) != surround) ask(OPTIONS_ASKS_CHANNELS + (to ? 2 : 1));
    break;
  }
  case ROW_PRESET:  // Shown in the order Wii, Ultra, the player's own.
    to = (state.preset + PRESETS - 1) % PRESETS;
    if (!stepped(&to, step, 0, PRESETS - 1, round)) return 0;
    options_preset_set((to + 1) % PRESETS);
    break;
  case ROW_WINDOW:
    if (window_fullscreen()) { if (!change_full_size(step, round)) return 0; break; }
    if (!(to = window_size_step(step, round))) return 0; state.window_height = to;
    break;
  case ROW_MONITOR:
    to = window_monitor_now();
    if (!stepped(&to, step, 0, window_monitors() - 1, round)) return 0;
    state.monitor = to + 1;
    window_request_monitor(to);
    break;
  case ROW_ASPECT: to = format_place(); if (!stepped(&to, step, 0, FORMATS - 1, round)) return 0; state.format = formats[to]; break;
  case ROW_SCALE: if (!change_scale(step, round)) return 0; break;
  case ROW_FULLSCREEN: state.fullscreen = !window_fullscreen(); window_request_fullscreen(state.fullscreen); break;
  case ROW_VSYNC: state.vsync = !state.vsync; options_vsync_changed(); break;
  case ROW_FPS:
    if (round) {  // A press of A goes from one end to the other.
      state.frame_rate = state.frame_rate < OPTIONS_MOST_FPS ? OPTIONS_MOST_FPS : OPTIONS_LEAST_FPS;
    } else if (!stepped(&state.frame_rate, step, OPTIONS_LEAST_FPS, OPTIONS_MOST_FPS, 0)) return 0;
    options_frame_rate_changed();
    break;
  case ROW_BRIGHTNESS: if (!stepped(&state.brightness, step, 5, 15, round)) return 0; break;
  case ROW_MSAA:
    for (to = 0; 2 << to <= gx_samples_most;) to++;  // The highest step the card can do.
    if (!stepped(&state.samples, step, 0, to, round)) return 0;
    gx_samples_wanted = 1 << state.samples;
    break;
  case ROW_ALPHA: state.samples_alpha = !state.samples_alpha; gx_samples_alpha = state.samples_alpha; break;
  case ROW_SMOOTH: state.smooth = !state.smooth; break;
  case ROW_TEXTURES: if (!stepped(&state.textures, step, 0, MOST_TEXTURES, round)) return 0; break;
  case ROW_PACK:  // A press of A opens the list. To the sides they go off and on, as with their key.
    if (round) {
      find_packs();
      if (!packs_count) return 0;
      menu.keys = PAGE_PACKS, menu.keys_chosen = menu.keys_top = 0;
      return 1;
    }
    if (!packs_used) return 0;
    state.pack_on = !state.pack_on, options_pack_changed();
    break;
  case ROW_SHADOWS: if (!stepped(&state.shadows, step, 0, MOST_SHADOWS, round)) return 0; gx_copy_shadow_size(options_shadow_size(state.shadows)); break;
  case ROW_GI: state.light = !state.light; gx_light_bicubic = state.light; break;
  case ROW_BLUR: state.blur = !state.blur; break;
  case ROW_FILMS: state.films = !state.films; gx_film_improved = state.films; break;
  case ROW_SHARPNESS: if (!stepped(&state.sharpness, step, 0, 10, round)) return 0; break;
  case ROW_CONTRAST: if (!stepped(&state.contrast, step, 5, 15, round)) return 0; break;
  case ROW_SATURATION: if (!stepped(&state.saturation, step, 0, 20, round)) return 0; break;
  case ROW_LINES: if (!stepped(&state.lines, step, 0, 10, round)) return 0; break;
  case ROW_QUICK: state.quick_ps2 = !state.quick_ps2; break;
  case ROW_COUNTER: state.counter = !state.counter; break;
  case ROW_RESET:
    if (!round) return 0;  // Only by pressing A.
    state.format = state.smooth = state.textures = state.sharpness = state.lines = state.shadows = state.samples = state.samples_alpha = state.light = 0;
    state.brightness = state.contrast = state.saturation = 10;
    state.blur = state.films = gx_film_improved = 1;
    gx_copy_shadow_size(0);
    state.pack_on = 0, options_pack_changed();
    gx_samples_wanted = 1, gx_samples_alpha = gx_light_bicubic = 0;
    break;
  default: return 0;
  }
  if (in_preset(row)) state.preset = PRESET_CUSTOM;
  options_save();
  fprintf(stderr, "options: %s changed\n", row_words[row].name[WORDS_ENGLISH]);
  return 1;
}

// Where things are, in the menu's units.
enum { HIGH = 1024, PITCH = 64, SHOWN = 7 };
static const float PANEL_Y = 177, PANEL_H = 606, TABS_Y = 195, TABS_H = 68, ROWS_Y = 277, EDGE = 35, FOOT_Y = 912;
typedef struct { float x, y, w, h; } Area;
static float wide(void) { return menu.height ? (float)HIGH * (float)menu.width / (float)menu.height : HIGH * 16.0f / 9; }
static Area left_panel(void) { return (Area){EDGE, PANEL_Y, (wide() - 2 * EDGE - 20) * 0.66f, PANEL_H}; }
static Area right_panel(void) { Area l = left_panel(); return (Area){l.x + l.w + 20, PANEL_Y, wide() - EDGE - (l.x + l.w + 20), PANEL_H}; }
static Area tab_area(int tab) { Area l = left_panel(); float w = (l.w - 34) / TABS; return (Area){l.x + 17 + w * (float)tab, TABS_Y, w, TABS_H}; }
static Area row_area(int shown) { Area l = left_panel(); return (Area){l.x + 28, ROWS_Y + PITCH * (float)shown, l.w - 98, PITCH}; }
static Area value_area(int shown) { Area r = row_area(shown); float w = r.w * 0.36f; return (Area){r.x + r.w - w - 20, r.y + 9, w, PITCH - 18}; }
static int within(Area a, float x, float y) { return x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h; }

static void show_chosen(const Item *all, int count) {
  int at = *chosen();
  if (*top() > at) *top() = at;
  if (*top() < at - SHOWN + 1) *top() = at - SHOWN + 1;
  if (*top() == 1 && is_heading(&all[0]) && at < SHOWN) *top() = 0;  // The first heading comes back with its first row.
  if (*top() > count - SHOWN) *top() = count - SHOWN;
  if (*top() < 0) *top() = 0;
}

// Moves the choice, over headings and round the ends when `round`.
static int move(int by, int round) {
  Item all[MOST_ITEMS];
  int count = items(all), at = *chosen(), from = at;
  do {
    at += by;
    if (at < 0 || at >= count) { if (!round) { at = from; break; } at = at < 0 ? count - 1 : 0; }
  } while (is_heading(&all[at]) && at != from);
  *chosen() = at;
  show_chosen(all, count);
  return at != from;
}

static void go_to_tab(int tab) {
  menu.tab = (tab + TABS) % TABS, menu.keys = 0;
  Item all[MOST_ITEMS];
  items(all);
  if (is_heading(&all[*chosen()])) move(1, 1);
}

static void stop_listening(void) { menu.listening = 0; key_map_stop_listening(); input_mask_game(menu.over_map); }

// While it waits for a key the game and the menu are shown no buttons, so the one pressed does
// nothing else; a press on the controller gives up.
static void keep_listening(uint32_t buttons, uint32_t pressed) {
  if (menu.listening == 1) {
    if (pressed) key_map_stop_listening();
    if (key_map_listening()) return;
    menu.listening = 2, menu.dirty = 1;
    if (key_map_serial() != menu.keys_before) { options_save(); ask(OPTIONS_ASKS_ACCEPTED); }
  }
  if (!buttons) stop_listening();
}

static void use(int step, int accept) {
  Item all[MOST_ITEMS];
  items(all);
  const Item *item = &all[*chosen()];
  int did = 0;
  if (item->pack) did = use_pack(item->pack - 1, step);
  else if (item->row != OPTION_ROWS) did = change(item->row, step ? step : 1, !step);
  else if (item->reset) { if (accept) key_map_defaults(menu.character), options_save(), did = 1; }
  else if (item->action < 0) menu.character = (menu.character + (step ? step : 1) + KEY_MAP_CHARACTERS) % KEY_MAP_CHARACTERS, did = 1;
  else if (accept) {
    menu.listening = 1, menu.keys_before = key_map_serial();
    key_map_listen(menu.character, (KeyAction)item->action);
    input_mask_game(1);
    did = 1;
  }
  if (did) ask(OPTIONS_ASKS_ACCEPTED), menu.dirty = 1;
}

// The mouse: what it moves over is chosen, a press on a tab opens it and on a value's side steps it.
static int mouse_uses(int accept) {
  float x, y;
  int in_use = mouse_pointer_at(&x, &y);
  atomic_store(&over_mouse, in_use);
  if (!in_use) { menu.mouse_seen = 0; return 0; }
  x = x / 640 * wide(), y = y / 480 * HIGH;
  int moved = !menu.mouse_seen || fabsf(x - menu.mouse_x) > 1 || fabsf(y - menu.mouse_y) > 1;
  menu.mouse_x = x, menu.mouse_y = y, menu.mouse_seen = 1;
  Item all[MOST_ITEMS];
  int count = items(all), over = NO_ROW;
  for (int i = 0; i < SHOWN && *top() + i < count; i++) if (within(row_area(i), x, y) && !is_heading(&all[*top() + i])) over = *top() + i;
  if (moved && over != NO_ROW && over != *chosen()) *chosen() = over, menu.dirty = 1, ask(OPTIONS_ASKS_MOVED);
  if (!accept) return 0;
  for (int i = 0; i < TABS; i++) if (within(tab_area(i), x, y)) {
    if (i != menu.tab || menu.keys) go_to_tab(i), menu.dirty = 1, ask(OPTIONS_ASKS_ACCEPTED);
    return 1;
  }
  if (over == NO_ROW) return 1;  // On nothing: the press isn't the chosen row's.
  *chosen() = over;
  Area value = value_area(over - *top());
  if (x >= value.x - 44 && all[over].action < 0 && all[over].row != ROW_KEYS && all[over].row != ROW_PACK && !all[over].reset && all[over].row != ROW_RESET)
    use(x < value.x + value.w / 2 ? -1 : 1, 0);
  else use(0, 1);
  return 1;
}

// The frames a second, while a way is held on them: slowly at first and then faster and faster,
// so the whole of it takes a little over a second and any one number can still be picked.
static int slide_frame_rate(uint64_t now, int way) {
  const double START = 8, FASTER = 14;  // Steps a second as it begins, and how it grows.
  double held = (double)(now - menu.slid_at) / 1e9;
  int far = (int)(START * held + FASTER * held * held), step = far - menu.slid;
  if (step <= 0) return 0;
  menu.slid = far;
  if (!stepped(&state.frame_rate, way * step, OPTIONS_LEAST_FPS, OPTIONS_MOST_FPS, 0)) return 0;
  state.preset = PRESET_CUSTOM;
  options_frame_rate_changed();
  menu.dirty = menu.unsaved = 1;
  if (now - menu.slid_sound_at >= REPEAT_NS) menu.slid_sound_at = now, ask(OPTIONS_ASKS_ACCEPTED);
  return 1;
}

static int on_frame_rate(void) {
  Item all[MOST_ITEMS];
  items(all);
  return all[*chosen()].row == ROW_FPS;
}

static void read_player(uint64_t now) {
  PlayerState player;
  input_snapshot_unmasked(0, &player);
  uint32_t buttons = player.buttons;
  if (player.sticks[0] < -0.6f) buttons |= BUTTON_LEFT;
  if (player.sticks[0] > 0.6f) buttons |= BUTTON_RIGHT;
  if (player.sticks[1] > 0.6f) buttons |= BUTTON_UP;
  if (player.sticks[1] < -0.6f) buttons |= BUTTON_DOWN;
  enum { WAYS = BUTTON_LEFT | BUTTON_RIGHT | BUTTON_UP | BUTTON_DOWN };
  uint32_t pressed = buttons & ~menu.held, ways = pressed & WAYS;
  if (menu.listening) { menu.held = buttons; keep_listening(buttons, pressed); return; }
  uint32_t across = buttons & (BUTTON_LEFT | BUTTON_RIGHT);
  int sliding = across && (buttons & WAYS) == (menu.held & WAYS) && now >= menu.repeat_at && on_frame_rate();
  if (!sliding) {
    menu.slid_at = now, menu.slid = 0;
    if (menu.unsaved && !across) menu.unsaved = 0, options_save(), fprintf(stderr, "options: %d frames a second\n", state.frame_rate);
  }
  if (ways) menu.repeat_at = now + REPEAT_AFTER_NS;
  else if (sliding) slide_frame_rate(now, across & BUTTON_LEFT ? -1 : 1);
  else if ((buttons & WAYS) && (buttons & WAYS) == (menu.held & WAYS) && now >= menu.repeat_at) ways = buttons & WAYS, menu.repeat_at = now + REPEAT_NS;
  menu.held = buttons;
  int by = menu.wheel;
  menu.wheel = 0;
  if (by && move(by > 0 ? -1 : 1, 0)) menu.dirty = 1, ask(OPTIONS_ASKS_MOVED);
  if (mouse_uses((pressed & BUTTON_A) != 0)) return;
  if (pressed & BUTTON_B) {
    if (menu.keys) menu.keys = 0, menu.dirty = 1, ask(OPTIONS_ASKS_BACK);
    else menu.leaving_at = now, ask(OPTIONS_ASKS_LEAVE);
    return;
  }
  int turn = (pressed & (BUTTON_CLASSIC_R | BUTTON_CLASSIC_ZR)) ? 1 : (pressed & (BUTTON_CLASSIC_L | BUTTON_CLASSIC_ZL)) ? -1 : 0;
  if (turn) go_to_tab(menu.tab + turn), menu.dirty = 1, ask(OPTIONS_ASKS_ACCEPTED);
  else if (ways & (BUTTON_UP | BUTTON_DOWN)) { if (move(ways & BUTTON_UP ? -1 : 1, (pressed & WAYS) != 0)) menu.dirty = 1, ask(OPTIONS_ASKS_MOVED); }
  else if (ways) use(ways & BUTTON_LEFT ? -1 : 1, 0);
  else if (pressed & BUTTON_A) use(0, 1);
}

// Drawing.

static const uint32_t CYAN = UI_RGBA(0x4f, 0xe0, 0xe8, 0xff), GLOW = UI_RGBA(0x3a, 0xd8, 0xe4, 0x30), PALE = UI_RGBA(0xb8, 0xcc, 0xdc, 0xff), WHITE = UI_RGBA(0xff, 0xff, 0xff, 0xff);
static const uint32_t FAINT = UI_RGBA(0x5c, 0x74, 0x84, 0xff), DARK = UI_RGBA(0x00, 0x1c, 0x28, 0xff);

// Text no wider than its room: smaller when it doesn't fit.
static float words(UiCanvas *c, float x, float y, float room, float size, int bold, uint32_t color, uint32_t edge, int align, const char *text) {
  int japanese = 0;
  for (const char *p = text; *p; p++) if ((uint8_t)*p >= 0xe3) japanese = 1;
  UiTextStyle style = {.size = size * c->scale, .bold = bold, .color = color, .align = align, .japanese = japanese};
  float width = ui_text_width(text, &style) / c->scale;
  if (width > room) size *= room / width;
  style.size = size, style.outline = edge, style.outline_width = edge ? 2.4f : 0;
  return ui_text(c, x, y, text, &style);
}

static void framed(UiCanvas *c, Area a, float round, uint32_t top_color, uint32_t bottom_color) {
  for (int i = 3; i > 0; i--) ui_line_box(c, a.x - (float)i * 2, a.y - (float)i * 2, a.w + (float)i * 4, a.h + (float)i * 4, round + (float)i * 2, 4 + (float)i * 4, GLOW);
  ui_fill_box(c, a.x, a.y, a.w, a.h, round, top_color, bottom_color);
  ui_line_box(c, a.x, a.y, a.w, a.h, round, 3.5f, CYAN);
}

// What changes only with the window: the scenery and the panels.
static void draw_plain(void) {
  UiCanvas *c = &plain;
  ui_canvas_size(c, menu.width, menu.height);
  c->scale = (float)menu.height / HIGH;
  if (!c->pixels) return;
  menu_scenery(c, "");
  framed(c, left_panel(), 14, UI_RGBA(0x00, 0x12, 0x1c, 0xff), UI_RGBA(0x00, 0x26, 0x34, 0xff));
  framed(c, right_panel(), 14, UI_RGBA(0x00, 0x12, 0x1c, 0xff), UI_RGBA(0x00, 0x30, 0x40, 0xff));
  Area l = left_panel(), r = right_panel();
  Area strip = {l.x + 17, TABS_Y, l.w - 34, TABS_H};
  ui_fill_box(c, strip.x, strip.y, strip.w, strip.h, 10, UI_RGBA(0x04, 0x2c, 0x44, 0xff), UI_RGBA(0x06, 0x48, 0x66, 0xff));
  ui_line_box(c, strip.x, strip.y, strip.w, strip.h, 10, 2.5f, UI_RGBA(0x2c, 0x86, 0xa8, 0xff));
  ui_fill_box(c, r.x + 15, r.y + 22, r.w - 30, 238, 10, UI_RGBA(0x00, 0x0c, 0x14, 0xff), UI_RGBA(0x00, 0x20, 0x2c, 0xff));
  ui_line_box(c, r.x + 15, r.y + 22, r.w - 30, 238, 10, 2, UI_RGBA(0x10, 0x48, 0x5a, 0xff));
}

// The title is put on a copy: drawing all the scenery again for each language held the game up.
static void draw_backdrop(void) {
  static const char *const titles[WORDS_LANGUAGES] = {"オプション", "OPTIONS", "OPTIONS", "OPTIONEN", "OPZIONI", "OPCIONES"};
  if (plain.width != menu.width || plain.height != menu.height) draw_plain();
  if (backdrop.width != menu.width || backdrop.height != menu.height) ui_canvas_size(&backdrop, menu.width, menu.height);
  if (!plain.pixels || !backdrop.pixels) return;
  backdrop.scale = plain.scale;
  memcpy(backdrop.pixels, plain.pixels, (size_t)menu.width * menu.height * 4);
  if (!menu_scenery_title(&backdrop, titles[menu.language])) fprintf(stderr, "options: the title could not be drawn\n");
  titled = menu.language;
}

static void draw_value(UiCanvas *c, Area a, const Value *v, int chosen_row, int ready) {
  uint32_t ink = !ready ? FAINT : chosen_row ? UI_RGBA(0xc8, 0xff, 0xff, 0xff) : CYAN;
  if (chosen_row && ready) {
    ui_line_box(c, a.x - 3, a.y - 3, a.w + 6, a.h + 6, 12, 7, UI_RGBA(0x3a, 0xe0, 0xe8, 0x50));
    ui_fill_box(c, a.x, a.y, a.w, a.h, 9, UI_RGBA(0x06, 0x4c, 0x5c, 0xff), UI_RGBA(0x0a, 0x70, 0x80, 0xff));
    ui_line_box(c, a.x, a.y, a.w, a.h, 9, 4, UI_RGBA(0x8a, 0xf4, 0xf8, 0xff));
    float middle = a.y + a.h / 2;
    const UiPoint left[3] = {{a.x - 34, middle - 16}, {a.x - 34, middle + 16}, {a.x - 9, middle}}, right[3] = {{a.x + a.w + 34, middle - 16}, {a.x + a.w + 34, middle + 16}, {a.x + a.w + 9, middle}};
    ui_fill_shape(c, left, 3, 1, UI_RGBA(0x90, 0xf8, 0xfc, 0xff), CYAN);
    ui_fill_shape(c, right, 3, 1, UI_RGBA(0x90, 0xf8, 0xfc, 0xff), CYAN);
  } else {
    ui_fill_box(c, a.x, a.y, a.w, a.h, 9, UI_RGBA(0x02, 0x26, 0x36, 0xff), UI_RGBA(0x04, 0x36, 0x46, 0xff));
    ui_line_box(c, a.x, a.y, a.w, a.h, 9, 2, UI_RGBA(0x12, 0x56, 0x6a, 0xff));
  }
  if (v->level > 0) {
    float w = (a.w - 12) * (float)v->level / 100;
    ui_fill_box(c, a.x + 6, a.y + a.h - 13, w, 6, 3, ink, ink);
  }
  if (v->check >= 0) {
    float s = 22, x = a.x + 28, y = a.y + (a.h - s) / 2;
    if (v->check) ui_line_box(c, x - 4, y - 4, s + 8, s + 8, 5, 8, UI_RGBA(0x3a, 0xe0, 0xe8, 0x48)), ui_fill_box(c, x, y, s, s, 3, ready ? WHITE : FAINT, ready ? UI_RGBA(0xd0, 0xff, 0xff, 0xff) : FAINT);
    else ui_line_box(c, x, y, s, s, 2, 2.5f, ink);
  }
  words(c, a.x + a.w / 2 + (v->check >= 0 ? 12 : 0), a.y + a.h / 2 - (v->level >= 0 ? 4 : 0), a.w - (v->check >= 0 ? 120 : 20), 30, 1, ink, 0, UI_ALIGN_CENTER, v->text);
}

// The picture beside the row's words: a screen, a loudspeaker, a controller or a balloon, with what the row says.
static void draw_screen(UiCanvas *c, float x, float y, float s, const char *text, float shape) {
  const uint32_t line = UI_RGBA(0x30, 0x9c, 0xb0, 0xa0), top_color = UI_RGBA(0x5c, 0xe8, 0xf0, 0xff), bottom_color = UI_RGBA(0x1c, 0xa8, 0xc0, 0xff);
  for (int i = -3; i <= 3; i++) ui_line(c, x + (float)i * 42 * s, y + 42 * s, x + (float)i * 78 * s, y + 104 * s, 1.6f, line);
  for (int i = 0; i < 4; i++) { float at = (float[]){44, 58, 78, 104}[i], half = 130 + at * 1.05f; ui_line(c, x - half * s, y + at * s, x + half * s, y + at * s, 1.6f, line); }
  const UiPoint foot[4] = {{x - 24 * s, y + 58 * s}, {x + 24 * s, y + 58 * s}, {x + 84 * s, y + 94 * s}, {x - 84 * s, y + 94 * s}};
  ui_fill_shape(c, foot, 4, 3 * s, top_color, bottom_color);
  ui_line_box(c, x - 138 * s, y - 102 * s, 276 * s, 166 * s, 14 * s, 8 * s, UI_RGBA(0x3a, 0xe0, 0xe8, 0x50));
  ui_fill_box(c, x - 134 * s, y - 98 * s, 268 * s, 158 * s, 12 * s, top_color, bottom_color);
  ui_fill_box(c, x - 104 * s, y - 84 * s, 208 * s, 130 * s, 3 * s, UI_RGBA(0x02, 0x2c, 0x30, 0xff), UI_RGBA(0x04, 0x48, 0x48, 0xff));
  if (shape > 0) {  // The picture's shape inside the screen.
    float w = 200 * s, h = w / shape;
    if (h > 120 * s) h = 120 * s, w = h * shape;
    ui_line_box(c, x - w / 2, y - 19 * s - h / 2, w, h, 3 * s, 3 * s, top_color);
  }
  if (text) words(c, x, y - 19 * s, 184 * s, 62 * s, 1, top_color, 0, UI_ALIGN_CENTER, text);
}

static void draw_speaker(UiCanvas *c, float x, float y, float s, int waves) {
  const uint32_t a = UI_RGBA(0x5c, 0xe8, 0xf0, 0xff), b = UI_RGBA(0x1c, 0xa8, 0xc0, 0xff);
  const UiPoint cone[6] = {{x - 96 * s, y - 28 * s}, {x - 58 * s, y - 28 * s}, {x - 8 * s, y - 70 * s}, {x - 8 * s, y + 70 * s}, {x - 58 * s, y + 28 * s}, {x - 96 * s, y + 28 * s}};
  ui_fill_shape(c, cone, 6, 6 * s, a, b);
  for (int i = 0; i < 3; i++) {
    float r = (34 + (float)i * 32) * s;
    for (int k = -6; k < 6; k++) {
      float from = (float)k * 0.14f, to = from + 0.14f;
      ui_line(c, x + 4 * s + r * cosf(from), y + r * sinf(from), x + 4 * s + r * cosf(to), y + r * sinf(to), 9 * s, i < waves ? a : UI_RGBA(0x10, 0x48, 0x5a, 0xff));
    }
  }
}

static void draw_controller(UiCanvas *c, float x, float y, float s) {
  const uint32_t a = UI_RGBA(0x5c, 0xe8, 0xf0, 0xff), b = UI_RGBA(0x1c, 0xa8, 0xc0, 0xff), hole = UI_RGBA(0x02, 0x34, 0x40, 0xff);
  static const float outline[][2] = {{-78, -50}, {-30, -50}, {-20, -40}, {20, -40}, {30, -50}, {78, -50}, {104, -22}, {124, 50}, {112, 70}, {92, 68}, {52, 26},
                                     {-52, 26}, {-92, 68}, {-112, 70}, {-124, 50}, {-104, -22}};
  UiPoint body[16];
  for (int i = 0; i < 16; i++) body[i] = (UiPoint){x + outline[i][0] * s, y + outline[i][1] * s};
  ui_fill_shape(c, body, 16, 12 * s, a, b);
  ui_fill_box(c, x - 88 * s, y - 27 * s, 44 * s, 13 * s, 2, hole, hole), ui_fill_box(c, x - 72.5f * s, y - 42.5f * s, 13 * s, 44 * s, 2, hole, hole);
  static const float at[4][2] = {{66, -38}, {84, -20}, {48, -20}, {66, -2}};
  for (int i = 0; i < 4; i++) ui_fill_box(c, x + (at[i][0] - 7.5f) * s, y + (at[i][1] - 7.5f) * s, 15 * s, 15 * s, 7.5f * s, hole, hole);
  for (int i = -1; i <= 1; i += 2) ui_fill_box(c, x + ((float)i * 34 - 15) * s, y - 4 * s, 30 * s, 30 * s, 15 * s, hole, hole);
}

static void draw_balloon(UiCanvas *c, float x, float y, float s, const char *text) {
  const uint32_t a = UI_RGBA(0x5c, 0xe8, 0xf0, 0xff), b = UI_RGBA(0x1c, 0xa8, 0xc0, 0xff);
  const UiPoint tail[3] = {{x - 60 * s, y + 40 * s}, {x - 10 * s, y + 40 * s}, {x - 66 * s, y + 88 * s}};
  ui_fill_shape(c, tail, 3, 4 * s, b, b);
  ui_fill_box(c, x - 134 * s, y - 80 * s, 268 * s, 132 * s, 30 * s, a, b);
  words(c, x, y - 14 * s, 230 * s, 50 * s, 1, UI_RGBA(0x02, 0x34, 0x40, 0xff), 0, UI_ALIGN_CENTER, text);
}

static void draw_figure(UiCanvas *c, const Item *item, const Value *v) {
  Area r = right_panel();
  float x = r.x + r.w / 2, y = r.y + 22 + 119, s = 1;
  if (item->row == OPTION_ROWS) { draw_balloon(c, x, y, s, menu.listening == 1 ? "?" : v->text); return; }
  if (item->row <= ROW_SUBTITLES) { draw_balloon(c, x, y, s, item->row == ROW_SUBTITLES ? "ABC..." : v->text); return; }
  if (item->row == ROW_ICONS) {
    int width, height;
    const uint8_t *picture = pad_pictures_of(pad_icons_set(pad_icons_style_now()), &width, &height);
    if (picture) { ui_picture_fitted(c, picture, width, height, r.x + 30, r.y + 22 + 12, r.w - 60, 238 - 24); return; }
  }
  if (item->row < HEAD_VOLUME) { draw_controller(c, x, y, 1.2f); return; }
  if (item->row < HEAD_SCREEN) {
    int level = v->level >= 0 ? v->level : 100;
    draw_speaker(c, x, y, 1.15f, level > 66 ? 3 : level > 33 ? 2 : level > 0 ? 1 : 0);
    return;
  }
  if (option_samples_draw(c, item->row, video_settings_area_height() ? percent_now() * video_settings_drawn_height() / video_settings_area_height() : percent_now(), r.x + 17, r.y + 24, r.w - 34, 234)) {
    ui_line_box(c, r.x + 15, r.y + 22, r.w - 30, 238, 6, 2.5f, UI_RGBA(0x2c, 0x86, 0xa8, 0xff));
    return;
  }
  float shape = item->row != ROW_ASPECT ? 0 : state.format == VIDEO_FORMAT_4_3 ? 4.0f / 3 : 16.0f / 9;
  int texts = v->check < 0 && item->row != ROW_RESET;
  draw_screen(c, x, y - 4, s, item->row == ROW_COUNTER ? "60" : texts ? v->text : item->row == ROW_FULLSCREEN ? "[  ]" : 0, shape);
}

// Words on lines as wide as the panel. Japanese has no spaces, and breaks anywhere between its letters.
static float paragraph(UiCanvas *c, float x, float y, float room, float size, uint32_t color, const char *text) {
  UiTextStyle style = {.size = size * c->scale, .color = color, .japanese = menu.language == WORDS_JAPANESE};
  char line[256];
  while (*text) {
    size_t length = 0, good = 0;
    for (;;) {
      size_t next = length + 1;
      while ((text[next] & 0xc0) == 0x80) next++;
      if (!text[length] || next >= sizeof line) { good = length; break; }
      memcpy(line, text, next), line[next] = 0;
      if (ui_text_width(line, &style) / c->scale > room) break;
      length = next;
      if (!text[length] || text[length] == ' ' || (uint8_t)text[length] >= 0xe3) good = length;
      // A line doesn't begin with a Japanese full stop or comma.
      if (!strncmp(text + length, "。", 3) || !strncmp(text + length, "、", 3)) good = length + 3;
    }
    if (!good) good = length ? length : 1;
    memcpy(line, text, good), line[good] = 0;
    UiTextStyle plain = style;
    plain.size = size;
    ui_text(c, x, y, line, &plain);
    y += size * 1.24f;
    text += good;
    while (*text == ' ') text++;
  }
  return y;
}

static void draw_footer(UiCanvas *c) {
  float middle = wide() / 2, reach = wide() * 0.30f;
  static const struct { int button; OptionSay say; } foot[] = {{PAD_MENU_ACCEPT, SAY_SELECT}, {PAD_MENU_BACK, SAY_BACK}};
  float x = middle - reach, w = pad_icons_draw(c, PAD_MENU_PREVIOUS, x, FOOT_Y, 46) + 18;
  w += words(c, x + w, FOOT_Y, 260, 32, 0, WHITE, 0, UI_ALIGN_LEFT, say(SAY_CHANGE)) + 18;
  pad_icons_draw(c, PAD_MENU_NEXT, x + w, FOOT_Y, 46);
  x = middle + wide() * 0.05f;
  for (int i = 0; i < 2; i++) {
    x += pad_icons_draw(c, foot[i].button, x, FOOT_Y, 46) + 16;
    x += words(c, x, FOOT_Y, 230, 32, 0, WHITE, 0, UI_ALIGN_LEFT, say(foot[i].say)) + 52;
  }
}

static int draw(void) {
  UiCanvas *c = &canvas;
  if (backdrop.width != menu.width || backdrop.height != menu.height || titled != menu.language) draw_backdrop();
  if (c->width != menu.width || c->height != menu.height) ui_canvas_size(c, menu.width, menu.height);
  c->scale = (float)menu.height / HIGH;
  if (!c->pixels || !backdrop.pixels) return 0;
  memcpy(c->pixels, backdrop.pixels, (size_t)menu.width * menu.height * 4);
  for (int i = 0; i < TABS; i++) {
    Area a = tab_area(i);
    if (i == menu.tab) {
      ui_line_box(c, a.x - 4, a.y - 4, a.w + 8, a.h + 8, 14, 8, UI_RGBA(0x8a, 0xf0, 0xf8, 0x40));
      ui_fill_box(c, a.x, a.y, a.w, a.h, 10, UI_RGBA(0x7c, 0xc4, 0xd0, 0xff), UI_RGBA(0x28, 0x80, 0x98, 0xff));
      ui_line_box(c, a.x, a.y, a.w, a.h, 10, 3.5f, UI_RGBA(0xd8, 0xf8, 0xfc, 0xff));
    }
    words(c, a.x + a.w / 2, a.y + a.h / 2, a.w - 30, 38, 1, i == menu.tab ? WHITE : UI_RGBA(0xa4, 0xc8, 0xdc, 0xff), DARK, UI_ALIGN_CENTER, say((OptionSay)(SAY_SYSTEM + i)));
  }
  Item all[MOST_ITEMS];
  int count = items(all);
  for (int i = 0; i < SHOWN && *top() + i < count; i++) {
    int at = *top() + i, on = at == *chosen();
    const Item *item = &all[at];
    Area r = row_area(i), v = value_area(i);
    float middle = r.y + r.h / 2;
    if (is_heading(item)) {
      float w = words(c, r.x + 6, middle + 4, r.w - 40, 27, 1, UI_RGBA(0x3c, 0xb8, 0xd0, 0xff), 0, UI_ALIGN_LEFT, row_words[item->row].name[menu.language]);
      ui_line(c, r.x + w + 26, middle + 5, r.x + r.w - 20, middle + 5, 2, UI_RGBA(0x1c, 0x6c, 0x84, 0xff));
      continue;
    }
    Value value = value_of(item);
    if (on && menu.listening == 1) snprintf(value.text, sizeof value.text, "%s", say(SAY_PRESS));
    int ready = item->row == OPTION_ROWS || row_ready(item->row);
    char pack[64];
    if (item->pack) pack_name(packs[item->pack - 1], pack, sizeof pack);
    const char *name = item->pack ? pack : item->row == ROW_WINDOW && window_fullscreen() ? say(SAY_RESOLUTION) : item->row != OPTION_ROWS ? row_words[item->row].name[menu.language] : item->reset ? say(SAY_KEYS_RESET) : item->action < 0 ? say(SAY_KEYS_FOR) : key_action_words[menu.language][item->action];
    float room = v.x - 60 - (r.x + 20);
    if (on) {
      float w = v.x - 46 - r.x;
      ui_line_box(c, r.x - 4, r.y - 5, w + 8, r.h + 10, 14, 8, UI_RGBA(0x8a, 0xf0, 0xf8, 0x38));
      ui_fill_box(c, r.x, r.y - 1, w, r.h + 2, 10, UI_RGBA(0x78, 0xc0, 0xcc, 0xff), UI_RGBA(0x26, 0x7c, 0x94, 0xff));
      ui_line_box(c, r.x, r.y - 1, w, r.h + 2, 10, 3.5f, UI_RGBA(0xd8, 0xf8, 0xfc, 0xff));
    } else if (at + 1 != *chosen() && i + 1 < SHOWN && at + 1 < count) {
      ui_line(c, r.x + 14, r.y + r.h, v.x + v.w, r.y + r.h, 1.6f, UI_RGBA(0x10, 0x44, 0x56, 0xff));
    }
    words(c, r.x + 20, middle, room, 34, 1, on ? WHITE : ready ? PALE : FAINT, on ? DARK : 0, UI_ALIGN_LEFT, name);
    draw_value(c, v, &value, on, ready);
    if (!on) continue;
    draw_figure(c, item, &value);
    Area p = right_panel();
    float y = p.y + 296;
    const char *about = item->row == ROW_PRESET && state.preset != PRESET_CUSTOM ? say(state.preset == PRESET_WII ? SAY_PRESET_WII_ABOUT : SAY_PRESET_ULTRA_ABOUT) : item->row == ROW_WINDOW && window_fullscreen() ? say(SAY_RESOLUTION_ABOUT) : item->row != OPTION_ROWS ? row_words[item->row].about[menu.language] : item->pack ? say(SAY_PACKS_ABOUT) : menu.listening == 1 ? say(SAY_PRESS_ABOUT) : item->reset ? say(SAY_KEYS_RESET_ABOUT) : say(SAY_KEYS_ABOUT);
    y = paragraph(c, p.x + 28, y, p.w - 56, 30, WHITE, about);
    if (item->row == ROW_PACK || item->pack) {
      static const OptionSay what[] = {[TEXTURE_PACK_READING] = SAY_PACK_READING, [TEXTURE_PACK_READY] = SAY_PACK_COUNT, [TEXTURE_PACK_EMPTY] = SAY_PACK_EMPTY, [TEXTURE_PACK_MISSING] = SAY_PACK_MISSING, [TEXTURE_PACK_UNREADABLE] = SAY_PACK_UNREADABLE};
      const int used = item->pack ? item->pack <= packs_used : packs_used > 0;
      int pictures = 0;
      TexturePackStatus status = state.pack_on && used ? texture_pack_status(item->pack ? packs[item->pack - 1] : 0, &pictures) : TEXTURE_PACK_OFF;
      char line[160] = "";
      if (status != TEXTURE_PACK_OFF) snprintf(line, sizeof line, say(what[status]), pictures);
      else if (!packs_count) snprintf(line, sizeof line, "%s", say(SAY_PACK_NONE));
      else if (used && !state.pack_on) snprintf(line, sizeof line, "%s", say(SAY_PACKS_OFF));
      if (*line) paragraph(c, p.x + 28, y + 14, p.w - 56, 30, status == TEXTURE_PACK_READY ? CYAN : UI_RGBA(0xff, 0xd0, 0x60, 0xff), line);
    }
    if (item->row == ROW_MSAA && !ready) paragraph(c, p.x + 28, y + 14, p.w - 56, 30, UI_RGBA(0xff, 0xd0, 0x60, 0xff), say(SAY_LATER));
    if ((item->row == ROW_SONIC || item->row == ROW_WEREHOG) && !ready) paragraph(c, p.x + 28, y + 14, p.w - 56, 30, UI_RGBA(0xff, 0xd0, 0x60, 0xff), say(SAY_SONIC_LOCKED));
  }
  if (count > SHOWN) {
    Area l = left_panel();
    float x = l.x + l.w - 34, h = PITCH * SHOWN - 14, part = h * SHOWN / (float)count;
    ui_fill_box(c, x + 3, ROWS_Y + 8, 6, h, 3, UI_RGBA(0x06, 0x36, 0x46, 0xff), UI_RGBA(0x06, 0x36, 0x46, 0xff));
    ui_fill_box(c, x, ROWS_Y + 8 + (h - part) * (float)*top() / (float)(count - SHOWN), 12, part, 6, UI_RGBA(0x7c, 0xf4, 0xf8, 0xff), CYAN);
  }
  draw_footer(c);
  return 1;
}

// The first Japanese letters take Windows a tenth of a second to bring: they are asked for before they're needed.
static void warm_letters(void) {
  UiCanvas small = {0};
  ui_canvas_size(&small, 8, 8);
  if (!small.pixels) return;
  for (int bold = 0; bold < 2; bold++) ui_text(&small, 0, 0, "言語オプション", &(UiTextStyle){.size = 30, .bold = bold, .color = WHITE, .japanese = 1});
  free(small.pixels);
}

static void *paint_pictures(void *nothing) {
  static Menu copy;
  menu_here = &copy;
  for (int first = 1;; first = 0) {
    pthread_mutex_lock(&options_lock);
    while (!the_menu.wanted) pthread_cond_wait(&wants_picture, &options_lock);
    the_menu.wanted = 0, copy = the_menu;
    pthread_mutex_unlock(&options_lock);
    if (!draw()) continue;
    pthread_mutex_lock(&options_lock);
    const UiCanvas before = finished;
    finished = canvas, canvas = before;
    the_menu.serial++;
    if (copy.opened_at == the_menu.opened_at) the_menu.drawn = 1;
    pthread_mutex_unlock(&options_lock);
    if (first) warm_letters();
  }
  return nothing;
}

// With the lock held.
static void want_picture(void) {
  static int painter;
  pthread_t thread;
  if (!painter && !(painter = !pthread_create(&thread, 0, paint_pictures, 0))) { fprintf(stderr, "options: no thread to draw the menu\n"); return; }
  menu.dirty = 0, menu.wanted = 1;
  pthread_cond_signal(&wants_picture);
}

// The title's side.

// Whether the screen is still the one that was open. A change that makes the graphics or the window
// again holds the whole game up, for longer than ALIVE_NS: the menu is open as long as the game made
// no frames without it.
static int alive(uint64_t now) {
  enum { ALIVE_FRAMES = 12 };
  return menu.alive_at && (now - menu.alive_at <= ALIVE_NS || (!menu.leaving_at && gx_frame_number() - menu.alive_frame < ALIVE_FRAMES));
}
int options_menu_subtitles(void) { return !state.no_subtitles; }
int options_menu_on(void) { return video_menu_ready(); }

// A layout is a tree of nodes, each with scenes and other nodes by name (words 0 and 3 count
// them); a scene has groups (words 9 and 10) of casts, whose second word is what they draw, 0 for
// nothing. The options screen's list of categories draws nothing, but it is there and moves, as
// the game waits for it to have gone before it closes the screen. Nor do its arcs and title,
// which the menu draws itself (menu_scenery.c).
static void draw_nothing(uint32_t node) {
  for (uint32_t i = 0; i < rd32(node); i++) {
    uint32_t scene = rd32(rd32(node + 4) + i * 4), groups = rd32(scene + 40);
    for (uint32_t g = 0; g < rd32(scene + 36); g++) {
      uint32_t casts = rd32(groups + g * 16 + 4);
      for (uint32_t c = 0; c < rd32(groups + g * 16); c++) wr32(rd32(casts + c * 4) + 4, 0);
    }
  }
}

void options_menu_layout(uint32_t project) {
  uint32_t root = video_menu_ready() && host(project) ? rd32(project) : 0;
  if (!root || !host(root) || !rd32(root + 12) || rd32(root + 12) > 16) return;
  uint32_t nodes = rd32(root + 16), names = rd32(root + 20), list = 0, windows = 0, front = 0;
  for (uint32_t i = 0; i < rd32(root + 12); i++) {
    const char *name = (const char *)host(rd32(names + i * 8));
    uint32_t node = nodes + rd32(names + i * 8 + 4) * 24;
    if (name && !strcmp(name, "index_set")) list = node;
    if (name && !strcmp(name, "window_set")) windows = node;
    if (name && !strcmp(name, "front_set")) front = node;
  }
  if (!list || !windows || !host(list)) return;
  draw_nothing(list);
  if (front && host(front)) draw_nothing(front);
  else fprintf(stderr, "options: the screen's own arcs weren't found, and show as the menu opens\n");
  fprintf(stderr, "options: the menu takes the place of the screen's list\n");
}

static void run(void) {
  uint64_t now = host_nanoseconds();
  if (!alive(now)) {  // It just opened. What is held from before doesn't count.
    PlayerState player;
    input_snapshot_unmasked(0, &player);
    menu.held = player.buttons, menu.opened_at = now, menu.leaving_at = 0, menu.keys = 0, menu.mouse_seen = 0, menu.dirty = 1, menu.drawn = 0;
    memset(menu.chosen, 0, sizeof menu.chosen), memset(menu.top, 0, sizeof menu.top);
    if (menu.listening) stop_listening();
    find_packs();
    go_to_tab(0);
  }
  menu.alive_at = now, menu.alive_frame = gx_frame_number();
  if (language_now() != menu.language) menu.language = language_now(), menu.dirty = 1;
  // What changes by itself: a window asked for that has come, the buttons' pictures as the keyboard is used, the keys.
  static uint32_t seen;
  int width, height;
  window_size_now(&width, &height);
  uint32_t looks = (uint32_t)(width * 7919 + height * 31 + window_fullscreen() * 3 + window_monitor_now() * 5 + percent_now() * 131 + state.full_height * 29 + game_byte(GAME_VIBRATION) * 17 +
                              game_byte(GAME_CHANNELS) * 19 + state.headphones * 23 + (int)(texture_pack_serial() * 37)) ^ (uint32_t)pad_icons_style_now() << 20 ^ (uint32_t)state.icons << 24 ^ key_map_serial() << 8;
  if (looks != seen) seen = looks, menu.dirty = 1;
  if (!menu.leaving_at) read_player(now);
  if (menu.dirty && menu.width > 0) want_picture();
}

int options_menu_between_frames(void) {
  pthread_mutex_lock(&options_lock);
  static unsigned told;
  if (!menu.asks_count) run();
  int something = menu.asks_count > 0 || menu.serial != told || menu.leaving_at;
  told = menu.serial;
  pthread_mutex_unlock(&options_lock);
  return something;
}

int options_menu_ask(void) {
  pthread_mutex_lock(&options_lock);
  if (!menu.asks_count) run();
  int what = menu.asked < menu.asks_count ? menu.asks[menu.asked++] : OPTIONS_ASKS_NOTHING;
  if (what == OPTIONS_ASKS_NOTHING) menu.asked = menu.asks_count = 0;
  pthread_mutex_unlock(&options_lock);
  return what;
}

int options_menu_map_ask(int busy) {
  footer_words_step();
  if (!menu.over_map) return OPTIONS_ASKS_NOTHING;
  if (menu.over_map == 2) {
    PlayerState player;
    input_snapshot_unmasked(0, &player);
    const uint64_t since = host_nanoseconds() - menu.leaving_at;
    if (!player.buttons && since >= MAP_LEAVE_NS && (!busy || since >= MAP_BUSY_NS)) menu.over_map = 0, menu.map_held = 1, input_mask_game(0);
    return OPTIONS_ASKS_NOTHING;
  }
  int what = options_menu_ask();
  if (what == OPTIONS_ASKS_LEAVE) menu.over_map = 2;
  return what;
}

static int lined;  // The map's line of buttons is the one with the options.
void options_menu_map_lined(void) { lined = 1; }
int options_menu_map_line(void) { return !lined && menu.map_at && host_nanoseconds() - menu.map_at < ALIVE_NS && options_menu_on(); }

// A save state was loaded: the game is elsewhere, and its line may be from before.
static void state_loaded(void) {
  lined = 0, menu.map_at = 0;
  if (!menu.over_map) return;
  menu.over_map = 0, menu.alive_at = 0, menu.leaving_at = 0;
  if (menu.listening) stop_listening();
  input_mask_game(0);
}
STATE_KEEP(options_menu) { state_after_load(state_loaded); }

int options_menu_map_start(void) {
  menu.map_at = host_nanoseconds();
  int down = (input_buttons(0) & BUTTON_PLUS) != 0, pressed = down && !menu.map_held;
  menu.map_held = down;
  if (!pressed || menu.over_map || !options_menu_on()) return 0;
  menu.over_map = 1, menu.alive_at = 0;
  input_mask_game(1);
  return 1;
}

// The graphics side, which holds the lock as it asks and copies.
const UiCanvas *options_menu_picture(int width, int height, float *opacity, unsigned *serial) {
  uint64_t now = host_nanoseconds();
  int there = alive(now);
  if (!there && menu.listening) stop_listening();  // The screen went away: the game gets its controller back.
  if (width != menu.width || height != menu.height) menu.width = width, menu.height = height, menu.dirty = 1;
  // The game's own screen fades as this does; the map is there at once.
  const uint64_t leave = menu.over_map ? MAP_LEAVE_NS : LEAVE_NS;
  if (menu.leaving_at && now - menu.leaving_at >= leave) return 0;
  if ((!there && !menu.leaving_at) || !menu.drawn || !finished.pixels) return 0;
  // The one of another size goes on until the new one is drawn, if it has the window's shape.
  if (abs(finished.width * height - width * finished.height) > 2 * (width + height)) return 0;
  float shown = menu.leaving_at ? 1 - (float)(now - menu.leaving_at) / (float)leave : (float)(now - menu.opened_at) / (float)FADE_NS;
  *opacity = shown < 0 ? 0 : shown > 1 ? 1 : shown;
  *serial = menu.serial;
  return &finished;
}

int options_menu_over_map(void) { return menu.over_map != 0; }
int options_menu_showing(void) { return alive(host_nanoseconds()) && !menu.leaving_at; }
int options_menu_mouse(void) { return options_menu_showing() && atomic_load(&over_mouse); }

int options_menu_wheel(int up) {
  if (!options_menu_showing()) return 0;
  pthread_mutex_lock(&options_lock);
  menu.wheel = up ? 1 : -1;
  pthread_mutex_unlock(&options_lock);
  return 1;
}
