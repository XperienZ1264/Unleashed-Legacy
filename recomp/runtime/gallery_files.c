// What the game's gallery shows (gallery_files.h).
//
// All of it is in folders packed as the disc's others (disc_pack.c). A picture of the whole screen is
// eight tiles, four across, and an illustration has the same margins in all of them, left out here.
// A text (.fco) has a group for each thing, named by its number, and is written with the letters of
// some sheets (.fte and pictures), by their places there. Which letter each is, is told by its own
// picture (gallery_letters.h), so the words can be written as sharp as the rest. Japanese has too many,
// so there, or if any isn't known, the sheets' own pictures of the letters are used.
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disc_pack.h"
#include "gallery_files.h"
#include "gallery_letters.h"
#include "menu_sprites.h"
#include "options_words.h"

const int gallery_from[GALLERY_KINDS + 1] = {0, 96, 144, 180, 216};

enum { SCREEN_WIDE = 896, SCREEN_HIGH = 512, SHEETS = 40, GLYPHS = 3000, LINE = 0xffff, FIRST_CODE = 10, MOST_CODES = 1024 };
typedef struct { uint8_t *ink[SHEETS]; int w[SHEETS], h[SHEETS], count; struct { uint8_t sheet; uint16_t x, y, w, h; const char *letter; } glyph[GLYPHS]; int glyphs, known; } Font;
typedef struct { char *words; uint16_t *codes; int count; const Font *font; } Cell;  // Its words, or if they can't be told, its places on the sheets.

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Font fonts[GALLERY_KINDS + 1];  // The last is the document's.
static Cell cells[GALLERY_ITEMS][GALLERY_TEXTS];
static GalleryPicture small[GALLERY_ITEMS];
enum { LARGE = 3 };
static struct { GalleryPicture picture; int item; unsigned used; } large[LARGE];
static GalleryPicture backdrop;
static unsigned numbers[GALLERY_ITEMS];
static int language_now = -1, page_now = -1;
static uint8_t read_texts[GALLERY_KINDS], read_sheets[GALLERY_KINDS], tried_small[GALLERY_ITEMS], tried_large[GALLERY_ITEMS], tried_page[GALLERY_ITEMS];

void gallery_files_hold(void) { pthread_mutex_lock(&lock); }
void gallery_files_release(void) { pthread_mutex_unlock(&lock); }
unsigned gallery_files_number(int kind, int item) { return numbers[gallery_from[kind] + item]; }

// ---- Pictures.

static uint32_t half(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static void color_of(uint32_t v, int plain, uint8_t out[4]) {
  if (plain) out[0] = (uint8_t)((v >> 11) * 255 / 31), out[1] = (uint8_t)((v >> 5 & 63) * 255 / 63), out[2] = (uint8_t)((v & 31) * 255 / 31), out[3] = 255;
  else if (v & 0x8000) out[0] = (uint8_t)((v >> 10 & 31) * 255 / 31), out[1] = (uint8_t)((v >> 5 & 31) * 255 / 31), out[2] = (uint8_t)((v & 31) * 255 / 31), out[3] = 255;
  else out[0] = (uint8_t)((v >> 8 & 15) * 17), out[1] = (uint8_t)((v >> 4 & 15) * 17), out[2] = (uint8_t)((v & 15) * 17), out[3] = (uint8_t)((v >> 12 & 7) * 255 / 7);
}
// The start of the picture's own data in a .gvr: after "GVRT", its size, 2 of nothing, its flags and format, and its width and height.
static const uint8_t *picture_in(const uint8_t *file, uint32_t bytes, int *format, int *flags, int *w, int *h) {
  uint32_t at = 0;
  while (at + 20 <= bytes && at <= 64 && memcmp(file + at, "GVRT", 4)) at += 4;
  if (at > 64 || at + 20 > bytes) return 0;
  *flags = file[at + 10], *format = file[at + 11], *w = (int)half(file + at + 12), *h = (int)half(file + at + 14);
  return file + at + 16;
}
// Puts a picture of 16 or 256 colors in a larger one.
int gallery_decode(const uint8_t *file, uint32_t bytes, uint8_t *to, int wide, int high, int x0, int y0) {
  int format, flags, w, h;
  const uint8_t *p = picture_in(file, bytes, &format, &flags, &w, &h);
  if (!p || (format != 8 && format != 9) || !(flags & 8) || w > 1024 || h > 1024) return 0;
  const int colors = format == 8 ? 16 : 256, across = 8, down = format == 8 ? 8 : 4;
  uint8_t palette[256][4];
  if ((size_t)(p - file) + (size_t)colors * 2 + (size_t)w * (size_t)h / (format == 8 ? 2 : 1) > bytes) return 0;
  for (int i = 0; i < colors; i++) color_of(half(p + 2 * i), flags >> 4 == 1, palette[i]);
  p += 2 * colors;
  for (int by = 0; by < h; by += down) for (int bx = 0; bx < w; bx += across, p += 32) for (int i = 0; i < across * down; i++) {
    const int v = format == 8 ? p[i / 2] >> (i & 1 ? 0 : 4) & 15 : p[i], x = x0 + bx + i % across, y = y0 + by + i / across;
    if (x >= 0 && x < wide && y >= 0 && y < high) memcpy(to + ((size_t)y * (size_t)wide + (size_t)x) * 4, palette[v], 4);
  }
  return 1;
}

static void put(int item, GalleryPicture *to, GalleryPicture picture) {
  pthread_mutex_lock(&lock);
  free(to->rgba);
  *to = picture, numbers[item]++;
  pthread_mutex_unlock(&lock);
}

static GalleryPicture read_screen(const char *name, int number, int left, int top, int w, int h) {
  GalleryPicture picture = {.w = w, .h = h};
  char path[80];
  snprintf(path, sizeof path, "one_wii/gallery/texture/exbg_%s_%03d.onz", name, number);
  uint32_t bytes = 0;
  uint8_t *all = disc_unpacked(path, &bytes);
  int worked = all && (picture.rgba = malloc((size_t)picture.w * (size_t)picture.h * 4)) != 0;
  for (int i = 0; worked && i < 8; i++) {
    char ending[16];
    uint32_t size = 0;
    snprintf(ending, sizeof ending, "_%02d.gvr", i);
    const uint8_t *file = disc_inside(all, bytes, ending, &size);
    worked = file && gallery_decode(file, size, picture.rgba, picture.w, picture.h, i % 4 * 256 - left, i / 4 * 256 - top);
  }
  free(all);
  if (!worked) free(picture.rgba), picture.rgba = 0, fprintf(stderr, "gallery: %s isn't as expected, so it isn't shown\n", path);
  return picture;
}
// One of the whole screen: an illustration, or what is behind a song.
static void load_screen(int item, int is_large) {
  const int music = item >= gallery_from[GALLERY_MUSIC], number = item - gallery_from[music ? GALLERY_MUSIC : GALLERY_ART] + 1;
  GalleryPicture picture = music ? read_screen("bgm", number, 0, 0, 854, 480) : read_screen("art", number, 126, 28, 602, 424);
  if (!picture.rgba) return;
  if (!small[item].rgba && !music) {
    GalleryPicture less = {.w = picture.w / 2, .h = picture.h / 2};
    if ((less.rgba = malloc((size_t)less.w * (size_t)less.h * 4)) != 0) {
      for (int y = 0; y < less.h; y++) for (int x = 0; x < less.w; x++) for (int k = 0; k < 4; k++) {
        const uint8_t *p = picture.rgba + ((size_t)y * 2 * (size_t)picture.w + (size_t)x * 2) * 4 + k;
        less.rgba[((size_t)y * (size_t)less.w + (size_t)x) * 4 + (size_t)k] = (uint8_t)((p[0] + p[4] + p[picture.w * 4] + p[picture.w * 4 + 4] + 2) / 4);
      }
      put(item, &small[item], less);
    }
  }
  if (!is_large) { free(picture.rgba); return; }
  static unsigned used;
  int at = 0;
  for (int i = 1; i < LARGE; i++) if (large[i].used < large[at].used) at = i;
  pthread_mutex_lock(&lock);
  if (large[at].picture.rgba) tried_large[large[at].item] = 0;
  large[at].item = item, large[at].used = ++used;
  pthread_mutex_unlock(&lock);
  put(item, &large[at].picture, picture);
}

// The films' pictures, ten to a sheet, two across; and the documents', each by itself.
static void load_sheets(int kind) {
  enum { ACROSS = 128, DOWN = 51, SHEET = 256 };
  const char *path = kind == GALLERY_VIDEOS ? "one_wii/gallery/ui_media_viewer.onz" : "one_wii/gallery/ui_mv_doc.onz";
  uint32_t bytes = 0;
  uint8_t *all = disc_unpacked(path, &bytes), *sheet = malloc(SHEET * SHEET * 4);
  int sheet_now = -1, worked = all && sheet;
  for (int item = gallery_from[kind]; worked && item < gallery_from[kind + 1]; item++) {
    char ending[32];
    uint32_t size = 0;
    GalleryPicture picture = {.w = kind == GALLERY_VIDEOS ? ACROSS : 228 /* The rest is blank. */, .h = kind == GALLERY_VIDEOS ? DOWN : 128};
    if (kind == GALLERY_VIDEOS && sheet_now != item / 10) {
      snprintf(ending, sizeof ending, "ui_mv_imgset%02d.gvr", item / 10 + 1);
      const uint8_t *file = disc_inside(all, bytes, ending, &size);
      if (!file || !gallery_decode(file, size, sheet, SHEET, SHEET, 0, 0)) { worked = 0; break; }
      sheet_now = item / 10;
    }
    if (!(picture.rgba = calloc((size_t)picture.w * (size_t)picture.h, 4))) { worked = 0; break; }
    if (kind == GALLERY_VIDEOS) {
      const int place = item % 10;
      for (int y = 0; y < DOWN; y++) memcpy(picture.rgba + y * ACROSS * 4, sheet + ((place / 2 * DOWN + y) * SHEET + place % 2 * ACROSS) * 4, ACROSS * 4);
    } else {
      snprintf(ending, sizeof ending, "ui_mv_doc_img%02d.gvr", item - gallery_from[kind] + 1);
      const uint8_t *file = disc_inside(all, bytes, ending, &size);
      if (!file || !gallery_decode(file, size, picture.rgba, picture.w, picture.h, 0, 0)) { free(picture.rgba), worked = 0; break; }
    }
    put(item, &small[item], picture);
  }
  if (!worked) fprintf(stderr, "gallery: the pictures of %s aren't as expected, so they aren't shown in the list\n", path);
  free(all), free(sheet);
}

const GalleryPicture *gallery_backdrop(void) { return backdrop.rgba ? &backdrop : 0; }
const GalleryPicture *gallery_picture(int kind, int item, int is_large) {
  item += gallery_from[kind];
  for (int i = 0; is_large && i < LARGE; i++) if (large[i].item == item && large[i].picture.rgba) return &large[i].picture;
  return small[item].rgba ? &small[item] : 0;
}

// ---- Texts.

static const char *letter_of(const Font *f, int glyph) {
  const int wide = f->w[f->glyph[glyph].sheet], w = f->glyph[glyph].w, h = f->glyph[glyph].h;
  const uint8_t *from = f->ink[f->glyph[glyph].sheet] + f->glyph[glyph].y * wide + f->glyph[glyph].x;
  int left = w, right = -1, top = h, low = -1;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (from[y * wide + x] > 2) {
    if (x < left) left = x;
    if (x > right) right = x;
    if (y < top) top = y;
    low = y;
  }
  if (right < 0) return " ";
  const uint8_t size[2] = {(uint8_t)(right - left + 1), (uint8_t)(low - top + 1)};
  uint64_t hash = menu_hash(size, 2, 0xcbf29ce484222325ull);
  for (int y = top; y <= low; y++) hash = menu_hash(from + y * wide + left, size[0], hash);
  const uint32_t number = (uint32_t)(hash >> 32) ^ (uint32_t)hash;
  for (size_t i = 0; i < sizeof gallery_letters / sizeof *gallery_letters; i++)
    for (size_t j = 0; j < sizeof gallery_letters[i].pictures / sizeof *gallery_letters[i].pictures; j++) if (gallery_letters[i].pictures[j] == number) return gallery_letters[i].letter;
  return 0;
}

static void drop_font(Font *f) { for (int i = 0; i < f->count; i++) free(f->ink[i]); memset(f, 0, sizeof *f); }

static int read_font(Font *f, const uint8_t *all, uint32_t bytes, int japanese) {
  uint32_t size = 0, at = 12;
  const uint8_t *table = disc_inside(all, bytes, ".fte", &size);
  if (!table || size < 16) return 0;
  const uint32_t sheets = disc_big(table + 8);
  if (sheets > SHEETS) return 0;
  for (uint32_t i = 0; i < sheets; i++) {
    char ending[80];
    if (at + 4 > size) return 0;
    const uint32_t letters = disc_big(table + at);
    if (letters > 60 || at + 4 + letters + 12 > size) return 0;
    snprintf(ending, sizeof ending, "%.*s", (int)letters, (const char *)table + at + 4);
    at += 4 + (letters + 3) / 4 * 4 + 8;
    char *dot = strrchr(ending, '.');
    snprintf(dot ? dot : ending + strlen(ending), 8, ".gvr");
    uint32_t much = 0;
    int format = 0, flags, w = 0, h = 0;
    const uint8_t *file = disc_inside(all, bytes, ending, &much), *p = file ? picture_in(file, much, &format, &flags, &w, &h) : 0;
    if (!p || format != 2 || (size_t)(p - file) + (size_t)w * (size_t)h > much || !(f->ink[i] = malloc((size_t)w * (size_t)h))) return 0;
    f->w[i] = w, f->h[i] = h, f->count = (int)i + 1;
    for (int by = 0; by < h; by += 4) for (int bx = 0; bx < w; bx += 8, p += 32) for (int j = 0; j < 32; j++) f->ink[i][(by + j / 8) * w + bx + j % 8] = p[j] >> 4;
  }
  if (at + 4 > size) return 0;
  const uint32_t count = disc_big(table + at);
  at += 4;
  if (count > GLYPHS || count * 20 > size - at) return 0;
  f->glyphs = (int)count, f->known = !japanese;
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t *box = table + at + i * 20;
    float place[4];
    for (int j = 0; j < 4; j++) { const uint32_t bits = disc_big(box + 4 + 4 * j); memcpy(&place[j], &bits, 4); if (!(place[j] >= 0 && place[j] <= 1)) return 0; }
    const uint32_t sheet = disc_big(box);
    const int blank = place[3] - place[1] < 0.001f;
    if (sheet >= sheets) { if (!blank) return 0; f->glyph[i].letter = " ", f->glyph[i].w = 8; continue; }
    const int x = (int)lrintf(place[0] * (float)f->w[sheet]), y = (int)lrintf(place[1] * (float)f->h[sheet]), r = (int)lrintf(place[2] * (float)f->w[sheet]), u = (int)lrintf(place[3] * (float)f->h[sheet]);
    f->glyph[i].sheet = (uint8_t)sheet, f->glyph[i].x = (uint16_t)x, f->glyph[i].y = (uint16_t)y, f->glyph[i].w = (uint16_t)(r > x ? r - x : 0), f->glyph[i].h = (uint16_t)(blank || u < y ? 0 : u - y);
    f->glyph[i].letter = blank ? " " : f->known ? letter_of(f, (int)i) : 0;
    if (f->known && !f->glyph[i].letter) f->known = 0, fprintf(stderr, "gallery: a letter of its texts isn't known, so their own pictures are shown\n");
  }
  return 1;
}

static int is_letter(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }
static int is_capital(unsigned char c) { return c >= 'A' && c <= 'Z'; }
// Some sheets have the same picture for l and I, and for i and an exclamation upside down: which it
// is, is told by what it is beside.
static void mend(char *text, size_t size, int language) {
  for (char *p = text; *p; p++) {
    const int inverted = p - text >= 2 && !memcmp(p - 2, "¡", 2);
    const unsigned char before = p > text && !inverted ? (unsigned char)p[-1] : ' ', next = (unsigned char)p[1], after = next ? (unsigned char)p[2] : 0;
    if (is_letter(before) && !(is_capital(before) && is_capital(next) && *p == 'l')) continue;
    if (language == WORDS_SPANISH && *p == 'i' && (is_capital(next) || next == 'l' || next == 'i') && strlen(text) + 2 < size) {
      memmove(p + 2, p + 1, strlen(p + 1) + 1), memcpy(p, "¡", 2), p++;
      if (p[1] == 'i') p[1] = 'I';
      continue;
    }
    if (*p != 'l') continue;
    if (next == 'l' && !is_letter(after)) { *p = 'I'; if (language != WORDS_ITALIAN) p[1] = 'I'; }
    else if (is_capital(before) || (is_letter(next) && next < 0x80 && !strchr("aeiouylAEIOU", next)) || (next == 's' && after == 'l')) *p = 'I';
  }
}

// Keeps some of a text's codes: its words when they can be told.
static void set_cell(Cell *cell, const Font *font, const uint16_t *codes, int count, int language) {
  char text[2048];
  size_t used = 0;
  while (count && (codes[0] == LINE || font->glyph[codes[0]].h == 0)) codes++, count--;
  while (count && (codes[count - 1] == LINE || font->glyph[codes[count - 1]].h == 0)) count--;
  Cell now = {.font = font, .count = count};
  if (font->known) {
    for (int i = 0; i < count && used + 8 < sizeof text; i++) {
      const char *letter = codes[i] == LINE ? "\n" : font->glyph[codes[i]].letter;
      const int gap = *letter == ' ' || *letter == '\n';
      if (gap && used && (text[used - 1] == ' ' || text[used - 1] == '\n')) { if (*letter == '\n') text[used - 1] = '\n'; continue; }
      used += (size_t)snprintf(text + used, sizeof text - used, "%s", letter);
    }
    text[used] = 0;
    // The dashes around a name, and "????".
    mend(text, sizeof text, language);
    now.words = strdup(text);
  } else if (count && (now.codes = malloc((size_t)count * sizeof *codes)) != 0) memcpy(now.codes, codes, (size_t)count * sizeof *codes);
  free(cell->words), free(cell->codes);
  *cell = now;
}
static void trim_dashes(Cell *cell) {
  char *text = cell->words;
  if (!text) return;
  size_t from = strspn(text, "- "), to = strlen(text);
  while (to > from && strchr("- ", text[to - 1])) to--;
  memmove(text, text + from, to - from), text[to - from] = 0;
}

typedef void Take(int item, const char *name, const Font *font, const uint16_t *codes, int count, int language);
static void take_index(int item, const char *name, const Font *font, const uint16_t *codes, int count, int language) {
  if (item < 1 || item > GALLERY_ITEMS) return;
  Cell *cell = cells[item - 1];
  if (!strcmp(name, "title_on")) set_cell(&cell[GALLERY_NUMBER], font, codes, count, language);
  else if (!strcmp(name, "off")) set_cell(&cell[GALLERY_WHERE], font, codes, count, language);
  else if (!strcmp(name, "on")) {
    int line = 0;
    while (line < count && codes[line] != LINE) line++;
    const int music = item > gallery_from[GALLERY_MUSIC] && item <= gallery_from[GALLERY_VIDEOS];
    if ((music || item <= gallery_from[GALLERY_MUSIC]) && line < count) {  // Two texts in one: "- Day stage -" and the song, or the illustration's name and what it is.
      set_cell(&cell[music ? GALLERY_ABOUT : GALLERY_NAME], font, codes, line, language), trim_dashes(&cell[music ? GALLERY_ABOUT : GALLERY_NAME]);
      set_cell(&cell[music ? GALLERY_NAME : GALLERY_ABOUT], font, codes + line + 1, count - line - 1, language);
    } else set_cell(&cell[GALLERY_NAME], font, codes, count, language);
  }
}
static void take_page(int item, const char *name, const Font *font, const uint16_t *codes, int count, int language) {
  if (item < 1 || item > gallery_from[GALLERY_DOCUMENTS + 1] - gallery_from[GALLERY_DOCUMENTS]) return;
  Cell *cell = cells[gallery_from[GALLERY_DOCUMENTS] + item - 1];
  if (!strcmp(name, "title")) set_cell(&cell[GALLERY_TITLE], font, codes, count, language);
  else if (!strcmp(name, "sub_title")) set_cell(&cell[GALLERY_SUBTITLE], font, codes, count, language);
  else if (!strcmp(name, "comment")) set_cell(&cell[GALLERY_PAGE], font, codes, count, language);
}

static int name_at(const uint8_t *text, uint32_t size, uint32_t *at, char out[64]) {
  if (*at + 4 > size) return 0;
  const uint32_t letters = disc_big(text + *at);
  if (letters > 63 || *at + 4 + letters > size) return 0;
  memcpy(out, text + *at + 4, letters), out[letters] = 0;
  *at += 4 + (letters + 3) / 4 * 4;
  return 1;
}
// Reads as far as it goes: the last words of some files are missing.
static int read_text(const uint8_t *all, uint32_t bytes, const Font *font, Take *take, int language) {
  uint32_t size = 0, at = 12;
  const uint8_t *text = disc_inside(all, bytes, ".fco", &size);
  int found = 0;
  if (!text || size < 16) return 0;
  for (uint32_t groups = disc_big(text + 8); groups; groups--) {
    char group[64], name[64];
    if (!name_at(text, size, &at, group) || at + 4 > size) return found;
    const char *number = strrchr(group, '_');
    const int item = number ? atoi(number + 1) : 0;
    uint32_t count = disc_big(text + at);
    for (at += 4; count; count--) {
      static uint16_t codes[MOST_CODES];
      if (!name_at(text, size, &at, name) || at + 4 > size) return found;
      const uint32_t many = disc_big(text + at);
      at += 4;
      if (many > MOST_CODES || at + many * 4 > size) return found;
      for (uint32_t i = 0; i < many; i++) {
        const uint32_t code = disc_big(text + at + i * 4);
        if (code && (code < FIRST_CODE || code - FIRST_CODE >= (uint32_t)font->glyphs)) return found;
        codes[i] = code ? (uint16_t)(code - FIRST_CODE) : LINE;
      }
      take(item, name, font, codes, (int)many, language), found++;
      at += (many + 19) * 4;
      if (at > size) return found;
      for (uint32_t readings = disc_big(text + at - 4); readings; readings--) {
        if (at + 12 > size || disc_big(text + at + 8) > 256) return found;
        at += 12 + disc_big(text + at + 8) * 4;
      }
    }
  }
  return found;
}

static void load_text(const char *file, Font *font, Take *take, int language, int from, int to) {
  char path[96];
  uint32_t bytes = 0;
  snprintf(path, sizeof path, "%s/gallery/font/%s.onz", disc_folder(language), file);
  uint8_t *all = disc_unpacked(path, &bytes);
  pthread_mutex_lock(&lock);
  if (take == take_page) for (int i = gallery_from[GALLERY_DOCUMENTS]; i < GALLERY_ITEMS; i++) for (int j = GALLERY_TITLE; j <= GALLERY_PAGE; j++) free(cells[i][j].words), free(cells[i][j].codes), memset(&cells[i][j], 0, sizeof cells[i][j]);
  drop_font(font);
  const int worked = all && read_font(font, all, bytes, language == WORDS_JAPANESE) && read_text(all, bytes, font, take, language) > 0;
  for (int i = from; i < to; i++) numbers[i]++;
  pthread_mutex_unlock(&lock);
  if (!worked) fprintf(stderr, "gallery: the texts of %s aren't as expected, so they aren't shown\n", path);
  free(all);
}

void gallery_files_load(int language, int kind, int chosen, int still, const uint8_t *open) {
  static const char *const files[GALLERY_KINDS] = {"Gallery_mv_illust", "Gallery_mv_bgm", "Gallery_mv_movie", "Gallery_mv_doc"};
  const int item = gallery_from[kind] + chosen, count = gallery_from[kind + 1] - gallery_from[kind];
  if (language != language_now) {
    pthread_mutex_lock(&lock);
    for (int i = 0; i < GALLERY_ITEMS; i++) for (int j = 0; j < GALLERY_TEXTS; j++) free(cells[i][j].words), free(cells[i][j].codes), memset(&cells[i][j], 0, sizeof cells[i][j]);
    pthread_mutex_unlock(&lock);
    language_now = language, page_now = -1;
    memset(read_texts, 0, sizeof read_texts), memset(tried_page, 0, sizeof tried_page);
  }
  if (!read_texts[kind]) { read_texts[kind] = 1, load_text(files[kind], &fonts[kind], take_index, language, gallery_from[kind], gallery_from[kind + 1]); return; }
  if (kind >= GALLERY_VIDEOS && !read_sheets[kind]) { read_sheets[kind] = 1, load_sheets(kind); return; }
  static int tried_backdrop;
  if (kind == GALLERY_DOCUMENTS && !tried_backdrop) { tried_backdrop = 1, put(item, &backdrop, read_screen("doc", 1, 0, 0, 854, 480)); return; }
  if (kind == GALLERY_DOCUMENTS && still && open[chosen] && page_now != item && !tried_page[item]) {
    char file[24];
    if (page_now >= 0) tried_page[page_now] = 0;
    page_now = item, tried_page[item] = 1;
    snprintf(file, sizeof file, "Gallery_doc_%02d", chosen + 1);
    load_text(file, &fonts[GALLERY_KINDS], take_page, language, item, item + 1);
    return;
  }
  if (kind <= GALLERY_MUSIC && still && open[chosen] && !tried_large[item]) { tried_large[item] = 1, load_screen(item, 1); return; }
  if (kind == GALLERY_ART) for (int away = 0; away < count; away++) for (int side = -1; side < 2; side += 2) {
    const int at = chosen + side * away;
    if (at < 0 || at >= count || !open[at] || tried_small[at] || small[at].rgba) continue;
    tried_small[at] = 1, load_screen(at, 0);
    return;
  }
  for (int i = 0; i < GALLERY_KINDS; i++) if (!read_texts[i]) { read_texts[i] = 1, load_text(files[i], &fonts[i], take_index, language, gallery_from[i], gallery_from[i + 1]); return; }
}

// ---- Writing them.

int gallery_has(int kind, int item, GalleryText what) { const Cell *cell = &cells[gallery_from[kind] + item][what]; return (cell->words && cell->words[0]) || cell->codes; }

static int is_japanese(void) { return language_now == WORDS_JAPANESE; }

// A line of the letters' own pictures.
enum { INK_HIGH = 28 };
static float ink_width(const Cell *cell, int from, int to) {
  int wide = 0;
  for (int i = from; i < to; i++) if (cell->codes[i] != LINE) wide += cell->font->glyph[cell->codes[i]].w;
  return (float)wide;
}
static float ink_line(UiCanvas *c, const Cell *cell, int from, int to, float x, float y, float size, float most, int align, uint32_t color) {
  const int wide = (int)ink_width(cell, from, to);
  float k = size / 21;
  if (!wide) return 0;
  if (most > 0 && (float)wide * k > most) k = most / (float)wide;
  uint8_t *rgba = calloc((size_t)wide * INK_HIGH, 4);
  if (!rgba) return 0;
  for (int i = from, left = 0; i < to; i++) {
    if (cell->codes[i] == LINE) continue;
    const Font *f = cell->font;
    const int g = cell->codes[i], w = f->glyph[g].w, h = f->glyph[g].h, s = f->glyph[g].sheet;
    for (int py = 0; py < INK_HIGH; py++) for (int px = 0; px < w; px++) {
      uint8_t *out = rgba + ((size_t)py * (size_t)wide + (size_t)(left + px)) * 4;
      out[0] = (uint8_t)(color >> 24), out[1] = (uint8_t)(color >> 16), out[2] = (uint8_t)(color >> 8);
      out[3] = py < h ? (uint8_t)(f->ink[s][(f->glyph[g].y + py) * f->w[s] + f->glyph[g].x + px] * 17 * (color & 255) / 255) : 0;
    }
    left += w;
  }
  const float w = (float)wide * k, h = INK_HIGH * k, at = align == UI_ALIGN_CENTER ? x - w / 2 : align == UI_ALIGN_RIGHT ? x - w : x;
  ui_picture_fitted(c, rgba, wide, INK_HIGH, at, y - h * 0.42f, w, h);
  free(rgba);
  return w;
}

// Takes a text's lines as one: a word cut in two by the end of a line is whole again.
static void joined(const char *text, char *out, size_t size) {
  size_t used = 0;
  for (const char *p = text; *p && used + 1 < size; p++) {
    if (*p != '\n') { out[used++] = *p; continue; }
    if (used > 1 && out[used - 1] == '-' && is_letter((unsigned char)out[used - 2]) && is_letter((unsigned char)p[1]) && !is_capital((unsigned char)p[1])) used--;
    else out[used++] = ' ';
  }
  out[used] = 0;
}

float gallery_line(UiCanvas *c, int kind, int item, GalleryText what, float x, float y, float size, float most, int align, uint32_t color, uint32_t outline) {
  const Cell *cell = &cells[gallery_from[kind] + item][what];
  if (cell->codes) return ink_line(c, cell, 0, cell->count, x, y, size, most, align, color);
  if (!cell->words) return 0;
  char text[2048];
  joined(cell->words, text, sizeof text);
  return menu_words(c, x, y, text, size, most, align, color, outline, outline ? size * 0.075f : 0, is_japanese());
}

float gallery_paragraph(UiCanvas *c, int kind, int item, GalleryText what, float x, float y, float w, float high, float size, int align, uint32_t color) {
  enum { STEP = 125, LINES = 24 };  // From line to line, in hundredths of the letters' size.
  const Cell *cell = &cells[gallery_from[kind] + item][what];
  if (cell->codes) {
    int lines = 1;
    float widest = 1;
    for (int i = 0, from = 0; i <= cell->count; i++) if (i == cell->count || cell->codes[i] == LINE) { widest = fmaxf(widest, ink_width(cell, from, i)), lines += i < cell->count, from = i + 1; }
    size = fminf(size, fminf(w / widest * 21, high / (float)lines * 100 / STEP));
    y += size * STEP / 200;
    for (int i = 0, from = 0; i <= cell->count; i++) if (i == cell->count || cell->codes[i] == LINE) ink_line(c, cell, from, i, x, y, size, 0, align, color), y += size * STEP / 100, from = i + 1;
    return y - size * STEP / 200;
  }
  if (!cell->words || !cell->words[0]) return y;
  char text[2048], line[LINES][256];
  int count = 0;
  joined(cell->words, text, sizeof text);
  for (;; size *= 0.94f) {
    UiTextStyle style = {.size = size, .bold = 1, .japanese = is_japanese()};
    count = 0, line[0][0] = 0;
    char copy[2048];
    memcpy(copy, text, sizeof copy);
    int fits = 1;
    for (char *word = copy; word && *word;) {
      char *gap = strchr(word, ' '), longer[256];
      if (gap) *gap = 0;
      snprintf(longer, sizeof longer, "%s%s%s", line[count], line[count][0] ? " " : "", word);
      if (line[count][0] && ui_text_width(longer, &style) > w) { if (++count >= LINES) { count = LINES - 1, fits = 0; break; } snprintf(line[count], sizeof line[count], "%s", word); }
      else memcpy(line[count], longer, sizeof longer);
      word = gap ? gap + 1 : 0;
    }
    if ((fits && (float)(count + 1) * size * STEP / 100 <= high) || size < 12) break;
  }
  y += size * STEP / 200;
  for (int i = 0; i <= count; i++) menu_words(c, x, y, line[i], size, w, align, color, 0, 0, is_japanese()), y += size * STEP / 100;
  return y - size * STEP / 200;
}
