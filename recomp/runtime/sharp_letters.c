// The letters of the game's texts, sharp (sharp_letters.h).
//
// The game writes its texts with sheets of letters 256 by 256, each letter some 15 pixels high, and
// goes on doing so: which letters, where, their colors and how they come in are its own. Here only the
// sheet changes. A text's file in memory is a table of where each letter is (.fte) with the sheets right
// after it, so from a sheet's address its table is found. Which letter each is, is told by its own
// picture (sharp_letters_known.h), and it is written again with the outline of a font that comes with
// Windows, the closest to the game's of those there are, in the very place the old one had. One that
// isn't known is enlarged from its own picture.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "guest_memory.h"
#include "letter_shapes.h"
#include "menu_sprites.h"
#include "sharp_letters.h"
#include "sharp_letters_known.h"
#include "timeline.h"
#include "video_menu.h"

enum { FORMAT_IA4 = 2, LARGEST = 256, FAINT = 2, MOST_SHEETS = 8, MOST_GLYPHS = 2048, GVR_HEADER = 16 };

static int turned_off(void) {
  static int off = -1;
  if (off < 0) { const char *setting = getenv("WII_RECOMP_SHARP_LETTERS"); off = setting && !strcmp(setting, "0"); }
  return off;
}
static int wanted(void) { return !turned_off() && video_settings_modern(); }
static uint32_t times_now(void) {  // The Wii's picture is 480 lines, and a third wider than its pixels in 16:9.
  const int high = video_settings_area_height();
  return high <= 720 ? 2 : high <= 1080 ? 3 : high <= 1440 ? 4 : 6;
}

uint64_t sharp_letters_key(uint32_t address) {
  (void)address;
  return wanted() ? (uint64_t)times_now() * 0xc2b2ae3d27d4eb4full : 0;
}

static uint32_t big(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static float real(const uint8_t *p) { const uint32_t bits = big(p); float v; memcpy(&v, &bits, 4); return v; }

// ---- The sheets.

typedef struct {
  int x, y, w, h;                   // Its place on the sheet,
  int left, top, right, bottom;     // and what is inked of it there.
  float edge[4];                    // The same edges, by how much of the last pixels is covered.
  const LetterShape *outline;
  float cell;                       // How high its place is.
} Letter;

static const uint8_t *in_memory(uint32_t address, uint32_t bytes) {  // Its main memory and its second one.
  return (address >= 0x4000u && address + bytes <= 0x01800000u) || (address >= 0x10000000u && address + bytes <= 0x14000000u) ? GUEST_BASE + address : 0;
}

// Fills in the places on the sheet whose pixels are at an address. Returns how many, or 0 when it isn't one.
static int places_on(uint32_t address, Letter *out, int most, uint32_t width, uint32_t height) {
  enum { TABLE_MOST = 64 << 10, SHEET_MOST = 0x10100 };
  const uint8_t *picture = in_memory(address - GVR_HEADER, GVR_HEADER);
  if (!picture || memcmp(picture, "GVRT", 4) || picture[11] != FORMAT_IA4) return 0;
  // Back to the table's start: a 4, a 0, how many sheets, and the first one's name, which ends in _000.
  uint32_t at = (address - GVR_HEADER) & ~3u, name = 0, sheets = 0;
  const uint32_t stop = at > TABLE_MOST + MOST_SHEETS * SHEET_MOST ? at - TABLE_MOST - MOST_SHEETS * SHEET_MOST : 0;
  for (at -= 16;; at -= 4) {
    const uint8_t *p = at > stop ? in_memory(at, 80) : 0;
    if (!p) return 0;
    if (p[3] != 4 || p[0] | p[1] | p[2] || big(p + 4) || !(sheets = big(p + 8)) || sheets > MOST_SHEETS || (name = big(p + 12)) < 5 || name > 60) continue;
    if (!memcmp(p + 16 + name - 4, "_000", 4)) break;
  }
  const uint32_t start = at;
  at += 12;
  for (uint32_t i = 0; i < sheets; i++) {
    const uint8_t *p = in_memory(at, 80);
    if (!p || (name = big(p)) > 60) return 0;
    at += 4 + (name + 3) / 4 * 4 + 8;
  }
  const uint8_t *p = in_memory(at, 4);
  const uint32_t count = p ? big(p) : 0;
  if (!count || count > MOST_GLYPHS || !(p = in_memory(at + 4, count * 20))) return 0;
  // Which of its sheets this is: how many there are from the table on.
  uint32_t which = 0;
  for (uint32_t q = at + 4 + count * 20; q < address - GVR_HEADER; q += 4) if (!memcmp(GUEST_BASE + q, "GVRT", 4)) which++;
  if (which >= sheets || address - start > TABLE_MOST + MOST_SHEETS * SHEET_MOST) return 0;
  int found = 0;
  for (uint32_t i = 0; i < count && found < most; i++, p += 20) {
    if (big(p) != which) continue;
    const float l = real(p + 4), t = real(p + 8), r = real(p + 12), b = real(p + 16);
    if (!(l >= 0 && t >= 0 && r <= 1 && b <= 1 && r > l && b > t)) continue;
    Letter *o = &out[found];
    memset(o, 0, sizeof *o);
    o->x = (int)lrintf(l * (float)width), o->y = (int)lrintf(t * (float)height), o->w = (int)lrintf(r * (float)width) - o->x, o->h = (int)lrintf(b * (float)height) - o->y;
    o->cell = (b - t) * (float)height;
    found += o->w > 0 && o->h > 0;
  }
  return found;
}

static int known_letter(uint32_t picture) {
  int low = 0, high = (int)(sizeof sharp_letters / sizeof *sharp_letters) - 1;
  while (low <= high) {
    const int middle = (low + high) / 2;
    if (sharp_letters[middle].picture == picture) return sharp_letters[middle].letter;
    if (sharp_letters[middle].picture < picture) low = middle + 1; else high = middle - 1;
  }
  return 0;
}

// What is inked in its place, and which letter that is.
static int read_letter(Letter *o, const uint8_t *rgba, uint32_t width) {
#define COVER(x, y) (rgba[((size_t)(y) * width + (size_t)(x)) * 4 + 3] / 17)
  o->left = o->x + o->w, o->top = o->y + o->h, o->right = o->bottom = -1;
  for (int y = o->y; y < o->y + o->h; y++) for (int x = o->x; x < o->x + o->w; x++) if (COVER(x, y) > FAINT) {
    if (x < o->left) o->left = x;
    if (x >= o->right) o->right = x + 1;
    if (y < o->top) o->top = y;
    o->bottom = y + 1;
  }
  if (o->right < 0) return 0;
  uint8_t row[LARGEST] = {(uint8_t)(o->right - o->left), (uint8_t)(o->bottom - o->top)};
  uint64_t hash = menu_hash(row, 2, 0xcbf29ce484222325ull);
  int most[4] = {0};
  for (int y = o->top; y < o->bottom; y++) {
    for (int x = o->left; x < o->right; x++) {
      const uint8_t c = (uint8_t)COVER(x, y);
      row[x - o->left] = c;
      if (x == o->left && c > most[0]) most[0] = c;
      if (y == o->top && c > most[1]) most[1] = c;
      if (x == o->right - 1 && c > most[2]) most[2] = c;
      if (y == o->bottom - 1 && c > most[3]) most[3] = c;
    }
    hash = menu_hash(row, (size_t)(o->right - o->left), hash);
  }
#undef COVER
  o->edge[0] = (float)o->left + 1 - (float)most[0] / 15, o->edge[1] = (float)o->top + 1 - (float)most[1] / 15;
  o->edge[2] = (float)o->right - 1 + (float)most[2] / 15, o->edge[3] = (float)o->bottom - 1 + (float)most[3] / 15;
  if (o->edge[2] - o->edge[0] < 0.4f) o->edge[0] = (float)o->left, o->edge[2] = (float)o->right;
  if (o->edge[3] - o->edge[1] < 0.4f) o->edge[1] = (float)o->top, o->edge[3] = (float)o->bottom;
  const int code = known_letter((uint32_t)(hash >> 32) ^ (uint32_t)hash);
  o->outline = code ? letter_shape(FACE_PLAIN, code) : 0;
  return 1;
}

// All the letters of a size stand on one line and have one height, which their few pixels tell only
// roughly each: the best for all of them, by least squares, so none is a little off from its neighbor.
static void line_up(Letter *all, int count) {
  for (int i = 0; i < count; i++) {
    if (all[i].cell <= 0) continue;
    const float cell = all[i].cell;
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
#define SAME(o) ((o).outline && fabsf((o).cell - cell) < 0.05f)
    for (int j = i; j < count; j++) if (SAME(all[j])) for (int e = 0; e < 2; e++) {
      const double x = e ? all[j].outline->bottom : all[j].outline->top, y = all[j].edge[e ? 3 : 1] - (float)all[j].y;
      n++, sx += x, sy += y, sxx += x * x, sxy += x * y;
    }
    const double under = n * sxx - sx * sx, slope = n > 5 && under > 1e-6 ? (n * sxy - sx * sy) / under : 0, line = n ? (sy - slope * sx) / n : 0;
    for (int j = i; j < count; j++) {
      if (fabsf(all[j].cell - cell) >= 0.05f) continue;
      if (all[j].outline && slope < 0) {
        const float top = (float)all[j].y + (float)(line + slope * all[j].outline->top), bottom = (float)all[j].y + (float)(line + slope * all[j].outline->bottom);
        // One that differs by more than its pixels can hide has another shape in this font.
        if (fabsf(top - all[j].edge[1]) < 0.75f && fabsf(bottom - all[j].edge[3]) < 0.75f) all[j].edge[1] = top, all[j].edge[3] = bottom;
      }
      if (j != i) all[j].cell = -cell;
    }
    all[i].cell = -cell;
#undef SAME
  }
}

// From its own picture: a smooth curve through its pixels, with the slope at its edges made steeper.
static void enlarge_letter(const Letter *o, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, uint8_t *out) {
  const int k = (int)times;
  for (int y = o->top * k - k; y < (o->bottom + 1) * k; y++) for (int x = o->left * k - k; x < (o->right + 1) * k; x++) {
    if (x < 0 || y < 0 || x >= (int)width * k || y >= (int)height * k) continue;
    const float u = ((float)x + 0.5f) / (float)k - 0.5f, v = ((float)y + 0.5f) / (float)k - 0.5f;
    const int i = (int)floorf(u), j = (int)floorf(v);
    float sum = 0;
    for (int b = -1; b <= 2; b++) for (int a = -1; a <= 2; a++) {
      const int px = i + a, py = j + b;
      if (px < o->left || py < o->top || px >= o->right || py >= o->bottom) continue;
      float weight = 1;
      for (int c = 0; c < 2; c++) {
        const float d = fabsf(c ? v - (float)py : u - (float)px);
        weight *= d < 1 ? 1 - 2.5f * d * d + 1.5f * d * d * d : d < 2 ? 2 - 4 * d + 2.5f * d * d - 0.5f * d * d * d : 0;
      }
      sum += weight * (float)rgba[((size_t)py * width + (size_t)px) * 4 + 3];
    }
    const float cover = (sum / 255 - 0.45f) * (0.6f + 0.55f * (float)k) + 0.5f;
    uint8_t *p = out + ((size_t)y * width * times + (size_t)x) * 4 + 3;
    const int value = cover <= 0 ? 0 : cover >= 1 ? 255 : (int)(cover * 255 + 0.5f);
    if (value > *p) *p = (uint8_t)value;
  }
}

int sharp_letters_enlarge(uint32_t address, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, uint8_t *out) {
  static Letter letters[MOST_GLYPHS];
  if (!wanted() || width > LARGEST || height > LARGEST) return 0;
  const uint64_t start = host_nanoseconds();
  int count = places_on(address, letters, MOST_GLYPHS, width, height), known = 0, inked = 0;
  if (!count) return 0;
  for (int i = 0; i < count; i++) {
    if (!read_letter(&letters[i], rgba, width)) { letters[i--] = letters[--count]; continue; }
    known += letters[i].outline != 0, inked++;
  }
  line_up(letters, count);
  const uint32_t wide = width * times, high = height * times;
  for (size_t i = 0; i < (size_t)wide * high; i++) memcpy(out + i * 4, "\xff\xff\xff", 4);
  for (int i = 0; i < count; i++) {
    if (letters[i].outline) {
      const float k = (float)times, *e = letters[i].edge, edge[4] = {e[0] * k, e[1] * k, e[2] * k, e[3] * k};
      letter_write(letters[i].outline, edge, out + 3, 4, (int)wide, (int)high);
    }
    else enlarge_letter(&letters[i], rgba, width, height, times, out);
  }
  static int says = -1;
  if (says < 0) says = getenv("WII_RECOMP_LETTERS_LOG") != 0;
  if (says) fprintf(stderr, "letters: %08x %ux%u, %d places, %d known, %.2f ms\n", address, width, height, inked, known, (double)(host_nanoseconds() - start) / 1e6);
  return 1;
}

int sharp_letters_dress(uint32_t address, int format, uint8_t **rgba, uint32_t *width, uint32_t *height) {
  static uint8_t *large;
  static size_t large_size;
  if (format != FORMAT_IA4 || !wanted() || *width > LARGEST || *height > LARGEST || *width < 64 || *height < 64) return 0;
  const uint32_t times = times_now();
  const size_t size = (size_t)*width * *height * times * times * 4;
  if (size > large_size) {
    uint8_t *more = realloc(large, size);
    if (!more) return 0;
    large = more, large_size = size;
  }
  if (!sharp_letters_enlarge(address, *rgba, *width, *height, times, large)) return 0;
  *rgba = large, *width *= times, *height *= times;
  return 1;
}
