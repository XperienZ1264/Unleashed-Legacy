// The game's warnings about its controller, for the one the player chose (pad_words.h).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "guest_memory.h"
#include "pad_icons.h"
#include "pad_words.h"
#include "savestate.h"

// The warnings of every language are in one file, one_wii/font/caution_message.one: the
// texts, the table of their letters, and two images with the letters. A text is a count and a
// number for each letter, 0 for a new line. The count stays as it is, since what follows and
// the game's own list go by it: a text is made to fit by how its spaces are written, and what
// is left over is a last line of letters with no width.
enum { TEXT_BYTES = 129368, TABLE = 129376, TABLE_BOXES = 96, BOX_BYTES = 20, FIRST = 10, IMAGE = 200768 + 32, SIDE = 256, HIGH = 18 };
// The file has no number to spare: these are of letters that only its own words for the Wii's
// controllers used, and of the second letters of four Japanese words that only these warnings
// have, whose two letters lie side by side in the image and are made one. In Japanese each
// controller's name is a single wide letter, or it wouldn't fit; that also keeps the text as
// long for every controller, which the readings over its words go by. The game writes every
// space as two narrow ones; a wide one is as wide as both.
enum {
  JAPANESE_XBOX = 0xcc, JAPANESE_KEYBOARD = 0xd1, JAPANESE_PLAYSTATION = 0xd5, NEW_XBOX = 0xd7, NOTHING = 0xd9,
  JAPANESE_SWITCH = 0xda, WIDE_SPACE = 0xe2, NARROW_SPACE = 0x36,
};
static const struct { uint16_t first, second, number, freed; } pairs[] = {
  {0x5fc5, 0x8981, 0xd0, 0xd1}, {0x901a, 0x4fe1, 0xd4, 0xd5}, {0x73fe, 0x5728, 0xd6, 0xd7}, {0x8a2d, 0x5b9a, 0xd8, 0xd9},
};
enum { PAIRS = sizeof pairs / sizeof pairs[0] };
#define XBOX "\x02"
#define SWITCH_PRO "\x03"
#define PLAYSTATION "\x04"
#define KEYBOARD "\x05"

static const struct { uint16_t letter, number; } numbers[] = {
  {0x27, 0xff}, {0x2c, 0x107}, {0x2d, 0x110}, {0x2e, 0xf0}, {0x42, 0xfb}, {0x43, 0xf7}, {0x44, 0xa9}, {0x45, 0xfc}, {0x49, 0xdd}, {0x4b, 0x11c},
  {0x4c, 0x10a}, {0x4d, 0x7c}, {0x4e, 0xde}, {0x4f, 0x72}, {0x50, 0xdb}, {0x52, 0xf1}, {0x53, 0xa8}, {0x54, 0xdc}, {0x56, 0x10c}, {0x59, 0x109},
  {0x61, 0xeb}, {0x62, 0xec}, {0x63, 0xf6}, {0x64, 0xee}, {0x65, 0xe4}, {0x66, 0xf2}, {0x67, 0xef}, {0x68, 0xe3}, {0x69, 0x37}, {0x6b, 0xfd},
  {0x6c, 0xf5}, {0x6d, 0xe8}, {0x6e, 0xed}, {0x6f, 0xe9}, {0x70, 0xf3}, {0x71, 0x108}, {0x72, 0xea}, {0x73, 0xe5}, {0x74, 0xe7}, {0x75, 0xf4},
  {0x76, 0xf8}, {0x77, 0xf9}, {0x78, 0x11b}, {0x79, 0xe6}, {0x7a, 0x10d}, {0xdf, 0x121}, {0xe0, 0x11a}, {0xe4, 0x11e}, {0xe8, 0x117}, {0xe9, 0x10b},
  {0xea, 0x116}, {0xf3, 0x124}, {0xf6, 0x11d}, {0xfa, 0x125}, {0xfc, 0x11f}, {0x3002, 0x45}, {0x3044, 0x55}, {0x304c, 0x3f}, {0x304d, 0x56},
  {0x304f, 0x46}, {0x3055, 0x54}, {0x3057, 0x43}, {0x3059, 0x66}, {0x305f, 0x44}, {0x3060, 0x53}, {0x3066, 0x92}, {0x3067, 0x65}, {0x3068, 0x7e},
  {0x306e, 0x49}, {0x306f, 0x48}, {0x307e, 0x42}, {0x308b, 0x7d}, {0x308c, 0x41}, {0x3092, 0x4f}, {0x30ad, 0xcf}, {0x30b3, 0x82}, {0x30b9, 0xb5},
  {0x30c8, 0x77}, {0x30c9, 0xab}, {0x30e9, 0x5b}, {0x30ed, 0xb0}, {0x30f3, 0x83}, {0x30fc, 0x5c}, {0x4e8b, 0xe1}, {0x4fe1, 0xd5}, {0x5207, 0x99},
  {0x5728, 0xd7}, {0x5909, 0xdf}, {0x5b9a, 0xd9}, {0x5fc5, 0xd0}, {0x63a5, 0xcd}, {0x66f4, 0xe0}, {0x73fe, 0xd6}, {0x753b, 0xa6}, {0x78ba, 0x90},
  {0x7d9a, 0xce}, {0x8981, 0xd1}, {0x8a2d, 0xd8}, {0x8a8d, 0x91}, {0x901a, 0xd4}, {0x9762, 0xa7},
};

// The lines of each warning, by pad_icons.h's styles: %s is `with`, `lost` or `connect`.
// The one at start-up leaves out the game's line asking to check the controller's connection.
typedef struct {
  const char *section;
  const char *settings, *with[PAD_ICONS_STYLES], *change;
  const char *lost, *from[PAD_ICONS_STYLES];
  const char *connect, *to[PAD_ICONS_STYLES], *in_options;
  const char *needed;  // Japanese asks for the GameCube one in other words, and has a reading for them.
} Words;
#define ENGLISH "Your current controller settings are for\n%s.\n", \
  {[PAD_ICONS_XBOX] = "Xbox Controller", [PAD_ICONS_SWITCH] = "Switch Pro Controller", [PAD_ICONS_PLAYSTATION] = "PlayStation Controller", [PAD_ICONS_KEYBOARD] = "Keyboard and Mouse"}, \
  "Controller settings can be\nchanged on the Options Screen.", \
  "Connection with the\n%s has been interrupted.", \
  {[PAD_ICONS_XBOX] = "Xbox Controller", [PAD_ICONS_SWITCH] = "Switch Pro Controller", [PAD_ICONS_PLAYSTATION] = "PlayStation Controller", [PAD_ICONS_KEYBOARD] = "keyboard and mouse"}, \
  "Please connect the\n%s.", \
  {[PAD_ICONS_XBOX] = "Xbox Controller", [PAD_ICONS_SWITCH] = "Switch Pro Controller", [PAD_ICONS_PLAYSTATION] = "PlayStation Controller", [PAD_ICONS_KEYBOARD] = "keyboard and mouse"}, \
  "\nController Settings can be changed\nin the Options menu."
static const Words words[] = {
  {"Remocon_lpn",
   "現在のコントローラの設定は\n%sです。\n",
   {[PAD_ICONS_XBOX] = XBOX, [PAD_ICONS_SWITCH] = SWITCH_PRO, [PAD_ICONS_PLAYSTATION] = PLAYSTATION, [PAD_ICONS_KEYBOARD] = KEYBOARD},
   "コントローラは OPTION 画面で\n変更する事ができます。",
   "%sの通信が切れました。",
   {[PAD_ICONS_XBOX] = XBOX, [PAD_ICONS_SWITCH] = SWITCH_PRO, [PAD_ICONS_PLAYSTATION] = PLAYSTATION, [PAD_ICONS_KEYBOARD] = KEYBOARD},
   "%sを\n接続してください。",
   {[PAD_ICONS_XBOX] = XBOX, [PAD_ICONS_SWITCH] = SWITCH_PRO, [PAD_ICONS_PLAYSTATION] = PLAYSTATION, [PAD_ICONS_KEYBOARD] = KEYBOARD},
   "", "%sが\n必要です。"},
  {"Remocon_eng", ENGLISH},
  {"Remocon_uk", ENGLISH},
  {"Remocon_fre",
   "Les paramètres manette actuels sont\nréglés sur %s.\n",
   {[PAD_ICONS_XBOX] = "manette Xbox", [PAD_ICONS_SWITCH] = "manette Switch Pro", [PAD_ICONS_PLAYSTATION] = "manette PlayStation", [PAD_ICONS_KEYBOARD] = "clavier et souris"},
   "Vous pouvez modifier les paramètres\nmanette à partir de l'écran des options.",
   "La connexion avec %s a été interrompue.",
   {[PAD_ICONS_XBOX] = "la manette\nXbox", [PAD_ICONS_SWITCH] = "la manette\nSwitch Pro", [PAD_ICONS_PLAYSTATION] = "la manette\nPlayStation", [PAD_ICONS_KEYBOARD] = "le clavier\net la souris"},
   "Veuillez connecter %s.",
   {[PAD_ICONS_XBOX] = "la manette Xbox", [PAD_ICONS_SWITCH] = "la manette\nSwitch Pro", [PAD_ICONS_PLAYSTATION] = "la manette\nPlayStation", [PAD_ICONS_KEYBOARD] = "le clavier\net la souris"},
   "\nLes paramètres manette peuvent être\nchangés depuis le menu des options."},
  {"Remocon_ger",
   "Momentane Controller-Einstellung für\n%s.\n",
   {[PAD_ICONS_XBOX] = "Xbox-Controller", [PAD_ICONS_SWITCH] = "Switch Pro Controller", [PAD_ICONS_PLAYSTATION] = "PlayStation-Controller", [PAD_ICONS_KEYBOARD] = "Tastatur und Maus"},
   "Einstellungen können im\nOptionsbildschirm geändert werden.",
   "Die Verbindung %s\nwurde unterbrochen.",
   {[PAD_ICONS_XBOX] = "zum Xbox-Controller", [PAD_ICONS_SWITCH] = "zum Switch Pro Controller", [PAD_ICONS_PLAYSTATION] = "zum PlayStation-Controller", [PAD_ICONS_KEYBOARD] = "zu Tastatur und Maus"},
   "Bitte schließe %s an.",
   {[PAD_ICONS_XBOX] = "den Xbox-Controller", [PAD_ICONS_SWITCH] = "den\nSwitch Pro Controller", [PAD_ICONS_PLAYSTATION] = "den\nPlayStation-Controller", [PAD_ICONS_KEYBOARD] = "Tastatur und Maus"},
   "\nController-Einstellungen können im\nOptionsmenü geändert werden."},
  {"Remocon_ita",
   "Le Impostazioni controller attuali valgono\nper %s.\n",
   {[PAD_ICONS_XBOX] = "il controller Xbox", [PAD_ICONS_SWITCH] = "il controller Switch Pro", [PAD_ICONS_PLAYSTATION] = "il controller PlayStation", [PAD_ICONS_KEYBOARD] = "la tastiera e il mouse"},
   "Puoi modificare le Impostazioni controller\ntramite la schermata Opzioni.",
   "Il collegamento con %s si è interrotto.",
   {[PAD_ICONS_XBOX] = "il controller\nXbox", [PAD_ICONS_SWITCH] = "il controller\nSwitch Pro", [PAD_ICONS_PLAYSTATION] = "il controller\nPlayStation", [PAD_ICONS_KEYBOARD] = "la tastiera\ne il mouse"},
   "Collega %s.",
   {[PAD_ICONS_XBOX] = "il controller Xbox", [PAD_ICONS_SWITCH] = "il controller Switch Pro", [PAD_ICONS_PLAYSTATION] = "il controller PlayStation", [PAD_ICONS_KEYBOARD] = "la tastiera e il mouse"},
   "\nLe impostazioni del controller\npossono essere modificate nel\nmenu delle opzioni."},
  {"Remocon_spa",
   "Tu configuración de mandos actual es para\n%s.\n",
   {[PAD_ICONS_XBOX] = "el mando de Xbox", [PAD_ICONS_SWITCH] = "el mando Switch Pro", [PAD_ICONS_PLAYSTATION] = "el mando de PlayStation", [PAD_ICONS_KEYBOARD] = "el teclado y el ratón"},
   "La configuración de los mandos se\npuede cambiar en la pantalla de opciones.",
   "Se ha interrumpido la conexión\ncon %s.",
   {[PAD_ICONS_XBOX] = "el mando de Xbox", [PAD_ICONS_SWITCH] = "el mando Switch Pro", [PAD_ICONS_PLAYSTATION] = "el mando de PlayStation", [PAD_ICONS_KEYBOARD] = "el teclado y el ratón"},
   "Conecta %s.",
   {[PAD_ICONS_XBOX] = "el mando de Xbox", [PAD_ICONS_SWITCH] = "el mando Switch Pro", [PAD_ICONS_PLAYSTATION] = "el mando de PlayStation", [PAD_ICONS_KEYBOARD] = "el teclado y el ratón"},
   "\nLa configuración de los mandos\nse puede cambiar en el\nmenú de Opciones."},
};

static void wr_big(uint8_t *at, uint32_t value) { at[0] = (uint8_t)(value >> 24), at[1] = (uint8_t)(value >> 16), at[2] = (uint8_t)(value >> 8), at[3] = (uint8_t)value; }
static uint32_t rd_big(const uint8_t *at) { return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3]; }

static uint32_t decode(const char **text) {
  const uint8_t *at = (const uint8_t *)*text;
  int more = at[0] < 0x80 ? 0 : at[0] < 0xe0 ? 1 : 2;
  uint32_t code = more == 0 ? at[0] : more == 1 ? at[0] & 31u : at[0] & 15u;
  for (int i = 1; i <= more; i++) code = code << 6 | (at[i] & 63u);
  *text += more + 1;
  return code;
}

// The next letter of a text: 1 for the whole of "Xbox", since the file has no X.
static uint32_t next_letter(const char **text) {
  if (!strncmp(*text, "Xbox", 4)) { *text += 4; return 1; }
  uint32_t code = decode(text);
  for (int i = 0; i < PAIRS; i++) {
    const char *after = *text;
    if (code == pairs[i].first && *after && decode(&after) == pairs[i].second) *text = after;
  }
  return code;
}

static uint32_t number_of(uint32_t letter) {
  switch (letter) {
    case '\n': return 0;
    case ' ': return WIDE_SPACE;
    case 1: return NEW_XBOX;
    case 2: return JAPANESE_XBOX;
    case 3: return JAPANESE_SWITCH;
    case 4: return JAPANESE_PLAYSTATION;
    case 5: return JAPANESE_KEYBOARD;
  }
  for (size_t i = 0; i < sizeof numbers / sizeof numbers[0]; i++) if (numbers[i].letter == letter) return numbers[i].number;
  fprintf(stderr, "pad words: no letter for U+%04x\n", letter);
  return NOTHING;
}

// Writes a text over one of `count` letters. 0 when it doesn't fit.
static int put_text(uint8_t *letters, uint32_t count, const char *text) {
  uint32_t length = 0, spaces = 0;
  for (const char *at = text; *at; length++) spaces += next_letter(&at) == ' ';
  if (length > count) return 0;
  uint32_t doubled = count - length < spaces ? count - length : spaces, i = 0;
  while (*text) {
    uint32_t number = number_of(next_letter(&text));
    int twice = number == WIDE_SPACE && doubled > 0;
    if (twice) doubled--, number = NARROW_SPACE;
    for (int n = 0; n <= twice; n++) wr_big(letters + i++ * 4, number);
  }
  // On a line of their own: letters are set closer than they are wide, so even these would move the last one.
  if (i < count) wr_big(letters + i++ * 4, 0);
  while (i < count) wr_big(letters + i++ * 4, NOTHING);
  return 1;
}

// Writes %s into a line of the table above.
static void add(char *text, size_t size, const char *line, const char *with) {
  size_t length = strlen(text);
  if (strstr(line, "%s")) snprintf(text + length, size - length, line, with);
  else snprintf(text + length, size - length, "%s", line);
}

// A name in the file, padded with @ to four bytes: where it ends, 0 when it isn't there.
static uint8_t *after_name(uint8_t *from, const uint8_t *end, const char *name) {
  uint8_t key[20] = {0};
  size_t length = strlen(name), padded = (length + 3) & ~(size_t)3;
  key[3] = (uint8_t)length;
  memset(key + 4, '@', padded);
  memcpy(key + 4, name, length);
  for (uint8_t *at = from; at + 4 + padded + 4 <= end; at += 4) if (!memcmp(at, key, 4 + padded)) return at + 4 + padded;
  return 0;
}

// The letters the file lacks, how much of each pixel they cover, from 0 to f, and how wide their
// boxes are. The file's own have some 4 pixels clear on each side, which the X has too: its
// picture starts `in` pixels into its box.
typedef struct { uint32_t letter; int wide, in; const char *rows[15]; } Drawn;
static const Drawn drawn[] = {
  {'X', 18, 2, {"", "..5f5.....5f5..", "...cd.....dc...", "...3f7...7f3...", "....9f2.2f9....", ".....e9.9e.....", ".....5f9f5.....",
           "......afa......", ".....5f9f5.....", ".....e9.9e.....", "....9f2.2f9....", "...3f7...7f3...", "...cd.....dc...", "..5f5.....5f5.."}},
  {0x30dc, 22, 0, {"..........7f.3d.f7....", "..........7f..f7.f5...", "..........7f..5f.7f...", "...7777777ff77779.....", "...ffffffffffffffd....", "..........7f..........",
            "..........7f..........", ".....7d...7f...f5.....", ".....f3...7f...9f.....", "....dd....7f....f5....", "...7f.....7f....7f....", "..3f7.....7f.....f3...",
            "...b....fffd.....5....", "........5b93.........."}},
  {0x30de, 22, 0, {"", "..799999999999999.....", "..7ffffffffffffff.....", "..............3fd3....", ".............3fd......", "............3fd.......", ".....5.....3fd........",
            "....9fd3..3fd.........", "......3fdffd3.........", "........3ffd..........", "..........df7.........", "...........df5........", "............b.........", ""}},
  {0x30a6, 22, 0, {"..........7f..........", "..........7f..........", "....777777df777775....", "....ffffffffffffff....", "....f3..........3f....", "....f3..........5f....",
           "....f3..........9d....", "....f3.........3f7....", "....73.........9f3....", "..............3fb.....", ".............3fd......", "...........9ff3.......", "........dffd5.........", "........b73..........."}},
};
// How much closer than their boxes letters are set, in the images' pixels: 5 of 20 for every 18, and 6 of 33 in Japanese.
#define CLOSER 4.5f
#define CLOSER_JAPANESE 3.3f

// The names, put together from the file's own letters and those, in the free lower half of the
// second image.
static const struct { uint32_t number; const char *name; int top, left; float closer; } names[] = {
  {JAPANESE_XBOX, "Xboxコントローラー", 160, 0, CLOSER_JAPANESE}, {JAPANESE_SWITCH, "Switch Proコントローラー", 179, 0, CLOSER_JAPANESE}, {JAPANESE_PLAYSTATION, "PlayStationコントローラー", 198, 0, CLOSER_JAPANESE},
  {JAPANESE_KEYBOARD, "キーボードとマウス", 217, 0, CLOSER_JAPANESE}, {NEW_XBOX, "Xbox", 160, 196, CLOSER},
};
enum { PAIRS_TOP = 236, PAIRS_APART = 44 };
// The images keep a byte a pixel, half how solid it is and half how light, in tiles of 8 by 4.
static uint8_t *pixel(uint8_t *file, int page, int x, int y) {
  return file + IMAGE - (page ? 0 : 65600) + (y / 4 * (SIDE / 8) + x / 8) * 32 + y % 4 * 8 + x % 8;
}

static float edge_of(const uint8_t *file, uint32_t number, int edge) {
  uint32_t bits = rd_big(file + TABLE + TABLE_BOXES + (number - FIRST) * BOX_BYTES + 4 + (uint32_t)edge * 4);
  float value;
  memcpy(&value, &bits, 4);
  return value * SIDE;
}

static void set_box(uint8_t *file, uint32_t number, float left, float top, float right, float bottom) {
  uint8_t *box = file + TABLE + TABLE_BOXES + (number - FIRST) * BOX_BYTES;
  const float edges[4] = {left, top, right, bottom};
  wr_big(box, 1);  // Its image: the second, whose lower half is free.
  for (int i = 0; i < 4; i++) {
    float share = edges[i] / SIDE;
    uint32_t bits;
    memcpy(&bits, &share, 4);
    wr_big(box + 4 + i * 4, bits);
  }
}

// Boxes don't start at whole pixels, so how far a letter goes is rounded once, not where it was
// and where it goes: that would set some a pixel nearer each other than others.
static void copy_letter(uint8_t *file, int page, float left, float top, float right, float to, int down) {
  int from = (int)lroundf(left), across = (int)lroundf(to - left);
  for (int y = 0; y < HIGH; y++) {
    for (int x = from; x < (int)lroundf(right); x++) {
      if (x + across < 0 || x + across >= SIDE) continue;
      uint8_t with = *pixel(file, page, x, (int)floorf(top) + y), *out = pixel(file, 1, x + across, down + y);
      if (with >> 4 > *out >> 4) *out = with;
    }
  }
}

// Copies a letter into a name, and returns how wide it is.
static float paint_letter(uint8_t *file, uint32_t letter, float to, int down) {
  for (size_t d = 0; d < sizeof drawn / sizeof drawn[0]; d++) {
    if (drawn[d].letter != letter) continue;
    for (int y = 0; y < 15; y++) {
      const char *row = drawn[d].rows[y];
      for (int x = 0; row && row[x]; x++) if (row[x] != '.') *pixel(file, 1, (int)lroundf(to) + drawn[d].in + x, down + y) = (uint8_t)((row[x] <= '9' ? row[x] - '0' : row[x] - 'a' + 10) << 4 | 15);
    }
    return (float)drawn[d].wide;
  }
  uint32_t number = number_of(letter);
  float left = edge_of(file, number, 0), right = edge_of(file, number, 2);
  copy_letter(file, (int)rd_big(file + TABLE + TABLE_BOXES + (number - FIRST) * BOX_BYTES), left, edge_of(file, number, 1), right, to, down);
  return right - left;
}

// The boxes add_letters changes, the wide space's last, as they were and as they are.
static const uint8_t changed_boxes[] = {JAPANESE_XBOX, 0xd0, JAPANESE_KEYBOARD, 0xd4, JAPANESE_PLAYSTATION, 0xd6, NEW_XBOX, 0xd8, NOTHING, JAPANESE_SWITCH, WIDE_SPACE};
enum { CHANGED_BOXES = sizeof changed_boxes };
static uint8_t boxes_were[CHANGED_BOXES][BOX_BYTES], boxes_are[CHANGED_BOXES][BOX_BYTES];

static uint8_t *box_of(uint8_t *file, uint32_t number) { return file + TABLE + TABLE_BOXES + (number - FIRST) * BOX_BYTES; }

static void add_letters(uint8_t *file) {
  for (size_t n = 0; n < sizeof names / sizeof names[0]; n++) {
    float pen = (float)names[n].left;
    for (const char *at = names[n].name; *at;) {
      uint32_t letter = decode(&at);
      pen += (letter == ' ' ? 16 - names[n].closer : paint_letter(file, letter, pen, names[n].top)) - names[n].closer;
    }
    set_box(file, names[n].number, (float)names[n].left, names[n].top + 0.4f, pen + names[n].closer, names[n].top + HIGH + 0.4f);
  }
  // The two letters of each pair, as close as the game sets them.
  for (int i = 0; i < PAIRS; i++) {
    float left = edge_of(file, pairs[i].number, 0), top = edge_of(file, pairs[i].number, 1), wide = edge_of(file, pairs[i].number, 2) - left;
    if (top >= PAIRS_TOP) continue;  // Done when the file was seen before.
    float at = (float)(i * PAIRS_APART), second = at + wide - CLOSER_JAPANESE;
    copy_letter(file, 1, left, top, left + wide, at, PAIRS_TOP);
    copy_letter(file, 1, left + wide, top, left + 2 * wide, second, PAIRS_TOP);
    set_box(file, pairs[i].number, at, PAIRS_TOP + 0.4f, second + wide, PAIRS_TOP + HIGH + 0.4f);
  }
  // The game sets letters closer than they are wide, by as much for each, so a wide space
  // needs that much less than two narrow ones of 8.
  set_box(file, WIDE_SPACE, 0, 0, 16 - CLOSER, 0);
  set_box(file, NOTHING, 250, 254, 250, 254);
}

// What a warning says, by the number in its name. 0 when it speaks of no controller.
static int warning(const Words *w, int which, int style, int brief, char *text, size_t size) {
  text[0] = 0;
  if (which == 3) return 0;  // The batteries'.
  if (which < 3) {
    add(text, size, which == 2 && w->needed ? w->needed : w->connect, w->to[style]);
    if (!brief) add(text, size, w->in_options, "");
  } else if (which == 4) {
    add(text, size, w->lost, w->from[style]);
  } else {
    add(text, size, w->settings, w->with[style]);
    add(text, size, w->change, "");
  }
  return 1;
}

enum { LANGUAGES = sizeof words / sizeof words[0], KINDS = 8, WARNINGS = LANGUAGES * KINDS, MOST_LETTERS = 320 };
// Every warning in every style as the file keeps it, made when the file is first seen, and
// last as the file had it, which a state saved before these words were changed still has.
enum { AS_IT_WAS = PAD_ICONS_STYLES, VERSIONS };
static uint32_t counts[WARNINGS];
static uint8_t made[VERSIONS][WARNINGS][MOST_LETTERS * 4];

static uint8_t *find_warning(uint8_t *file, int l, int which, uint32_t *count) {
  char name[] = "Remocon00";
  name[8] = (char)('0' + which);
  uint8_t *section = after_name(file, file + TEXT_BYTES, words[l].section), *at = section ? after_name(section, file + TEXT_BYTES, name) : 0;
  *count = at ? rd_big(at) : 0;
  return *count && *count <= MOST_LETTERS && at + 4 + *count * 4 <= file + TEXT_BYTES ? at + 4 : 0;
}

// Small letters over the Japanese words say how they are read. After a text come 18 numbers
// about its look, then how many readings, and for each its word's first and last letter, how
// many letters it has, and those. Each goes over the same word in the new text; one whose word
// was left out gets letters with no width.
static int skipped(uint32_t number) {
  for (int i = 0; i < PAIRS; i++) if (number == pairs[i].freed) return 1;
  return number == NARROW_SPACE || number == WIDE_SPACE;
}

// Where the word at `first` to `last` of a text ends in another that has it at `from`, or -1.
static int same_word(const uint8_t *letters, uint32_t first, uint32_t last, const uint8_t *text, uint32_t count, uint32_t from) {
  uint32_t here = from;
  for (uint32_t k = first; k <= last; k++) {
    uint32_t number = rd_big(letters + k * 4);
    if (skipped(number)) continue;
    while (here > from && here < count && skipped(rd_big(text + here * 4))) here++;
    if (here >= count || rd_big(text + here * 4) != number) return -1;
    here++;
  }
  return (int)here - 1;
}

static void move_readings(uint8_t *letters, uint32_t count, const uint8_t *text) {
  enum { LOOK = 18, MOST_READINGS = 16, MOST_SMALL = 16 };
  uint8_t *at = letters + (count + LOOK) * 4;
  uint32_t readings = rd_big(at), from = 0;
  at += 4;
  for (uint32_t r = 0; r < readings && readings <= MOST_READINGS; r++) {
    uint32_t first = rd_big(at), last = rd_big(at + 4), small = rd_big(at + 8);
    if (first > last || last >= count || small > MOST_SMALL) { fprintf(stderr, "pad words: reading %u of a warning of %u letters isn't as expected\n", r, count); return; }
    uint32_t hidden = 0, word = from;
    while (hidden < small && rd_big(at + (3 + hidden) * 4) == NOTHING) hidden++;
    int end = -1;
    if (hidden < small) while (word < count && (end = same_word(letters, first, last, text, count, word)) < 0) word++;
    if (end >= 0) {
      wr_big(at, word), wr_big(at + 4, (uint32_t)end);
      from = (uint32_t)end + 1;
    } else {
      wr_big(at, count - 1), wr_big(at + 4, count - 1);
      for (uint32_t k = 0; k < small; k++) wr_big(at + (3 + k) * 4, NOTHING);
    }
    at += (3 + small) * 4;
  }
}

static int write_file(uint8_t *file, int style) {
  int written = 0;
  for (int i = 0; i < WARNINGS; i++) {
    const Words *w = &words[i / KINDS];
    char text[400];
    uint32_t count;
    if (!warning(w, i % KINDS, style, 0, text, sizeof text)) continue;
    uint8_t *letters = find_warning(file, i / KINDS, i % KINDS, &count);
    if (!letters) {
      fprintf(stderr, "pad words: %s's warning %d isn't in the file\n", w->section, i % KINDS);
      continue;
    }
    if (counts[i] != count) {
      int fits = 1;
      for (int s = 0; s < PAD_ICONS_STYLES; s++) {
        warning(w, i % KINDS, s, 0, text, sizeof text);
        // One of the English ones has no room for where the controller is changed.
        if (put_text(made[s][i], count, text)) continue;
        fits &= warning(w, i % KINDS, s, 1, text, sizeof text) && put_text(made[s][i], count, text);
      }
      memcpy(made[AS_IT_WAS][i], letters, count * 4);
      counts[i] = fits ? count : 0;
      if (!fits) fprintf(stderr, "pad words: %s's warning %d has no room for its new words\n", w->section, i % KINDS);
    }
    if (!counts[i]) continue;
    move_readings(letters, count, made[style][i]);
    memcpy(letters, made[style][i], count * 4);
    written++;
  }
  return written;
}

enum { SCAN_FROM = 0x90000000, SCAN_TO = 0x93f00000, FIRST_LETTERS = 0x126 };
// The game waits while its memory is looked through, so nearly every place is passed by for its first four bytes alone.
static inline int begin_alike(const void *a, const void *b) { uint32_t x, y; memcpy(&x, a, 4), memcpy(&y, b, 4); return x == y; }

// The game keeps the boxes apart too, each 128 bytes after the one before. A state saved before
// these words were changed has them as they were: they are changed there when every one is where
// it should be. Returns 0 when some aren't, and then its warnings stay as they were too.
static int write_kept_boxes(void) {
  enum { APART = 128, BOX_NUMBERS = WIDE_SPACE };
  int whole = 1, space = CHANGED_BOXES - 1;
  for (uint32_t at = SCAN_FROM + BOX_NUMBERS * APART; at < SCAN_TO; at += 16) {
    // The wide space's box is like no other.
    if (!begin_alike(host(at), boxes_were[space]) || memcmp(host(at), boxes_were[space], BOX_BYTES)) continue;
    int same = 0;
    for (int b = 0; b < CHANGED_BOXES; b++) same += !memcmp(host(at - (WIDE_SPACE - changed_boxes[b]) * APART), boxes_were[b], BOX_BYTES);
    if (same < CHANGED_BOXES) whole = 0;
    for (int b = 0; b < CHANGED_BOXES && same == CHANGED_BOXES; b++) memcpy(host(at - (WIDE_SPACE - changed_boxes[b]) * APART), boxes_are[b], BOX_BYTES);
  }
  if (!whole) fprintf(stderr, "pad words: a saved state's letters aren't where they should be, so its warnings stay as they were\n");
  return whole;
}

// The game reads the file once and keeps the letters of its own language's texts apart. When
// another controller was chosen since then, or a saved state brought another's, those change.
static int write_kept(int style, int versions) {
  int changed = 0;
  static uint8_t begins[FIRST_LETTERS][FIRST_LETTERS];  // The two letters some warning begins with.
  memset(begins, 0, sizeof begins);
  for (int i = 0; i < WARNINGS; i++) {
    for (int s = 0; counts[i] > 1 && s < versions; s++) {
      const uint32_t first = rd_big(made[s][i]), second = rd_big(made[s][i] + 4);
      if (first < FIRST_LETTERS && second < FIRST_LETTERS) begins[first][second] = 1;
    }
  }
  for (uint32_t at = SCAN_FROM; at < SCAN_TO; at += 16) {
    uint8_t *kept = host(at);
    const uint32_t first = rd_big(kept), second = rd_big(kept + 4);
    if (!first || first >= FIRST_LETTERS || second >= FIRST_LETTERS || !begins[first][second]) continue;
    for (int i = 0; i < WARNINGS; i++) {
      for (int s = 0; counts[i] && s < versions; s++) {
        if (s == style || memcmp(kept, made[s][i], counts[i] * 4) || !memcmp(kept, made[style][i], counts[i] * 4)) continue;
        memcpy(kept, made[style][i], counts[i] * 4);
        changed++;
        break;
      }
    }
  }
  return changed;
}

// The file with each controller's words, all made from the one the game loaded, which is last.
enum { FILE_BYTES = IMAGE + SIDE * SIDE };
static uint8_t *whole[VERSIONS];

static int make_whole(const uint8_t *file) {
  for (int v = 0; v < VERSIONS; v++) {
    if (!(whole[v] = malloc(FILE_BYTES))) return 0;
    memcpy(whole[v], file, FILE_BYTES);
  }
  for (int b = 0; b < CHANGED_BOXES; b++) memcpy(boxes_were[b], box_of(whole[AS_IT_WAS], changed_boxes[b]), BOX_BYTES);
  for (int s = 0; s < PAD_ICONS_STYLES; s++) {
    add_letters(whole[s]);
    if (!write_file(whole[s], s)) fprintf(stderr, "pad words: the file has no warnings to change\n");
  }
  for (int b = 0; b < CHANGED_BOXES; b++) memcpy(boxes_are[b], box_of(whole[0], changed_boxes[b]), BOX_BYTES);
  return 1;
}

// Once the game lets go of the file, other things are kept where it was, while its beginning may
// stay. Only a file that is whole is written: the words once went over a stage's list of areas,
// and its cameras looked for Sonic in another part of the stage.
static int is_whole(const uint8_t *file) {
  for (int v = 0; v < VERSIONS; v++) if (!memcmp(file, whole[v], FILE_BYTES)) return 1;
  return 0;
}

// A state saved after that has the areas' numbers wrong. The game numbers them once, from 0.
static void mend_areas(void) {
  enum { AREAS = 9, APART = 144, NUMBER = 64, LAST = AREAS * APART };
  uint32_t areas = rd32(0x8086eaa8u);
  if (areas < SCAN_FROM || areas >= SCAN_TO || areas & 3 || rd32(areas + LAST) != AREAS - 1) return;
  int right = 0;
  for (uint32_t n = 0; n < AREAS; n++) right += rd32(areas + n * APART + NUMBER) == n;
  if (right < 5) return;  // Something else is there.
  for (uint32_t n = 0; n < AREAS; n++) {
    uint32_t at = areas + n * APART + NUMBER, number = rd32(at);
    if (number == n) continue;
    fprintf(stderr, "pad words: area %u of the saved state was numbered %u\n", n, number);
    wr32(at, n);
  }
}
STATE_KEEP(pad_words) { state_after_load(mend_areas); }

void pad_words_write(void) {
  static const uint8_t start[] = {0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 28, 0, 0, 0, 10, 'S', 'a', 'v', 'e', '0', '1', '_', 'l', 'p', 'n'};
  static const uint8_t table[] = {0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 26, 'C', 'a', 'u', 't', 'i', 'o', 'n'};
  int style = pad_icons_chosen(), found = 0;
  static int seen;
  int leftovers = 0;
  for (uint32_t at = SCAN_FROM; at < SCAN_TO; at += 16) {
    uint8_t *file = host(at);
    if (!begin_alike(file, start) || memcmp(file, start, sizeof start) || memcmp(file + TABLE, table, sizeof table) || memcmp(file + IMAGE - 16, "GVRT", 4)) continue;
    if (!seen && !(seen = make_whole(file))) return;
    if (!is_whole(file)) { leftovers++; continue; }
    memcpy(file, whole[style], FILE_BYTES);
    found++;
  }
  if (!seen) return;  // Called before the game has loaded it.
  int kept = write_kept(style, write_kept_boxes() ? VERSIONS : PAD_ICONS_STYLES);
  fprintf(stderr, "pad words: the warnings say %s, in %d files and %d texts already read, %d leftovers passed by\n", pad_icons_style_name(style), found, kept, leftovers);
}
