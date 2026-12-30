// The words painted in the game's pictures, written anew (sharp_words.h).
//
// Which pictures have them, and what they say, is in sharp_words_known.h, made once by looking at them all:
// each line with where it stands, its size and the place of each letter, found by laying a font's letters over
// the game's until they matched the best. So a line keeps its length, its spacing and its look. What
// surrounds the letters, an edge or a glow, is made again from the new letters.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "letter_shapes.h"
#include "sharp_words.h"

typedef struct { uint8_t r, g, b; } Ink;
// `edge` is the color around the letters: `reach` pixels of it, that fade along `fade` more, moved by `right` and `down`.
typedef struct { uint8_t face, capitals; Ink top, bottom, edge; float reach, fade, right, down; } Style;
typedef struct { const char *text; uint16_t base, size, small; uint32_t places; } Line;  // In 32nds of a pixel; small capitals' size in 128ths of a capital's.
typedef struct { uint64_t hash; uint8_t style; uint16_t first, count; } Sheet;
#include "sharp_words_known.h"

enum { MOST_LETTERS = 96, UNIT = 32 };

static int next_letter(const char **text) {
  const uint8_t *p = (const uint8_t *)*text;
  if (*p < 0x80) { *text += *p != 0; return *p; }
  if (*p < 0xe0) { *text += 2; return (p[0] & 31) << 6 | (p[1] & 63); }
  *text += 3;
  return (p[0] & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63);
}
static int capital(int c) { return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7) ? c - 32 : c; }

// ---- Lines that stand where the game had them.

static void write_line(const Line *line, const Style *style, float k, uint8_t *cover, int wide, int high) {
  const uint16_t *place = word_places + line->places;
  for (const char *p = line->text; *p;) {
    const int asked = next_letter(&p), code = style->capitals ? capital(asked) : asked;
    if (code == ' ') continue;
    const LetterShape *shape = letter_shape(style->face, code);
    const float size = (float)line->size / UNIT * (code != asked ? (float)line->small / 128 : 1) * k, base = (float)line->base / UNIT * k;
    if (shape && shape->sum) {
      const float edge[4] = {(float)place[0] / UNIT * k, base - shape->top * size, (float)place[1] / UNIT * k, base - shape->bottom * size};
      letter_write(shape, edge, cover, 1, wide, high);
    }
    place += 2;
  }
}

// The mean of the points up to r away along each row, a few times over and then for the columns, is near a bell curve.
static void soften(uint8_t *plane, uint8_t *spare, int wide, int high, int r) {
  if (r < 1) return;
  for (int turn = 0; turn < 4; turn++) {
    const int across = turn < 2, count = across ? high : wide, length = across ? wide : high, step = across ? 1 : wide;
    const uint8_t *from = turn & 1 ? spare : plane;
    uint8_t *to = turn & 1 ? plane : spare;
    for (int i = 0; i < count; i++) {
      const uint8_t *a = from + (across ? (size_t)i * (size_t)wide : (size_t)i);
      uint8_t *b = to + (across ? (size_t)i * (size_t)wide : (size_t)i);
      int sum = 0;
      for (int j = 0; j < r && j < length; j++) sum += a[(size_t)j * (size_t)step];
      for (int j = 0; j < length; j++) {
        if (j + r < length) sum += a[(size_t)(j + r) * (size_t)step];
        if (j - r - 1 >= 0) sum -= a[(size_t)(j - r - 1) * (size_t)step];
        b[(size_t)j * (size_t)step] = (uint8_t)(sum / (2 * r + 1));
      }
    }
  }
}

// Every point takes the most there is up to `reach` from it.
static void grow(const uint8_t *from, uint8_t *to, int wide, int high, float reach) {
  const int r = (int)ceilf(reach);
  memset(to, 0, (size_t)wide * (size_t)high);
  for (int dy = -r; dy <= r; dy++) {
    const float left = reach * reach - (float)(dy * dy);
    if (left < 0) continue;
    const int side = (int)(sqrtf(left) + 0.5f);
    for (int y = dy < 0 ? -dy : 0; y < high && y + dy < high; y++) {
      const uint8_t *a = from + (size_t)(y + dy) * (size_t)wide;
      uint8_t *b = to + (size_t)y * (size_t)wide;
      for (int x = 0; x < wide; x++) {
        const uint8_t most = a[x];
        if (!most) continue;
        // In the middle of a stroke its neighbors do the work.
        if (x && x + 1 < wide && a[x - 1] == most && a[x + 1] == most) { if (b[x] < most) b[x] = most; continue; }
        for (int i = x - side < 0 ? 0 : x - side, end = x + side >= wide ? wide - 1 : x + side; i <= end; i++) if (b[i] < most) b[i] = most;
      }
    }
  }
}

static int write_sheet(const Sheet *sheet, uint32_t width, uint32_t height, uint32_t times, uint8_t *out) {
  const int wide = (int)(width * times), high = (int)(height * times);
  const float k = (float)times;
  const Style *style = &word_styles[sheet->style];
  const size_t size = (size_t)wide * (size_t)high;
  uint8_t *cover = calloc(size, 3), *around = cover ? cover + size : 0, *spare = cover ? cover + size * 2 : 0;
  if (!cover) return 0;
  for (int i = 0; i < sheet->count; i++) write_line(&word_lines[sheet->first + i], style, k, cover, wide, high);
  grow(cover, around, wide, high, style->reach * k);
  soften(around, spare, wide, high, (int)lrintf(style->fade * k / 2));
  const int right = (int)lrintf(style->right * k), down = (int)lrintf(style->down * k);
  // The letters' color goes from their tops to the line they stand on.
  for (int i = 0; i < sheet->count; i++) {
    const Line *line = &word_lines[sheet->first + i], *after = i + 1 < sheet->count ? line + 1 : 0, *before = i ? line - 1 : 0;
    const float base = (float)line->base / UNIT * k, top = base - (float)line->size / UNIT * k * 0.75f;
    const int start = before ? (int)((float)before->base / UNIT * k + ((base - (float)line->size / UNIT * k) - (float)before->base / UNIT * k) / 2 + (float)before->size / UNIT * k * 0.12f) : 0;
    const int end = after ? (int)(base + (((float)after->base - (float)after->size) / UNIT * k - base) / 2 + (float)line->size / UNIT * k * 0.12f) : high;
    for (int y = start < 0 ? 0 : start; y < end && y < high; y++) {
      const float t = ((float)y - top) / (base - top), part = t < 0 ? 0 : t > 1 ? 1 : t;
      const float r = style->top.r + (style->bottom.r - style->top.r) * part, g = style->top.g + (style->bottom.g - style->top.g) * part, b = style->top.b + (style->bottom.b - style->top.b) * part;
      for (int x = 0; x < wide; x++) {
        const size_t at = (size_t)y * (size_t)wide + (size_t)x;
        const int sx = x - right, sy = y - down;
        const int c = cover[at], halo = sx < 0 || sy < 0 || sx >= wide || sy >= high ? 0 : around[(size_t)sy * (size_t)wide + (size_t)sx];
        const int a = c + halo * (255 - c) / 255;
        uint8_t *p = out + at * 4;
        const float f = a ? (float)c / (float)a : 0;
        p[0] = (uint8_t)(style->edge.r + (r - style->edge.r) * f + 0.5f), p[1] = (uint8_t)(style->edge.g + (g - style->edge.g) * f + 0.5f), p[2] = (uint8_t)(style->edge.b + (b - style->edge.b) * f + 0.5f), p[3] = (uint8_t)a;
      }
    }
  }
  free(cover);
  return 1;
}

static const Sheet *sheet_of(uint64_t hash) {
  for (size_t i = 0; i < sizeof word_sheets / sizeof *word_sheets; i++) if (word_sheets[i].hash == hash) return &word_sheets[i];
  return 0;
}

int sharp_words_write(uint64_t hash, uint32_t width, uint32_t height, uint32_t times, uint8_t *out) {
  const Sheet *sheet = sheet_of(hash);
  return sheet && letter_shape(FACE_SERIF, 'A') && write_sheet(sheet, width, height, times, out);
}

// ---- The word over the star of a record beaten at night: its letters are five pixels high, too few to tell what
// they are once redrawn from the picture. Its place is empty but for it.

enum { STAR_LEFT = 176, STAR_RIGHT = 232, STAR_HEIGHT = 12 };
static const struct { uint64_t hash; const char *text; float left, right, top, base; } star_words[] = {
  {0x9a12523b1df47c63ull, "!CLEAR!", 184.8f, 224.8f, 2.8f, 8.2f}, {0xd1bd468e62822421ull, "!CLEAR!", 184.8f, 224.8f, 2.8f, 8.2f},
  {0x34513ee07d8d1a45ull, "\u00a1SUPERADO", 184, 227.2f, 2.8f, 8.2f}, {0xc5a8e0793d5e5cc3ull, "TERMIN\u00c9", 183.2f, 226, 2.8f, 8.2f},
  {0x53bb7e2c5e6191ecull, "GESCHAFFT", 182, 228, 2.8f, 8.2f}, {0x44b41674ec40d426ull, "SUPERATO", 183, 227.2f, 2.8f, 8.2f}};

void sharp_words_star(uint64_t hash, uint32_t width, uint32_t times, uint8_t *out) {
  const float CAPITAL = 0.7f, GAP = 0.09f;  // By the letters' size: how high a capital is, and what is left between two.
  for (size_t i = 0; i < sizeof star_words / sizeof *star_words; i++) if (star_words[i].hash == hash) {
    const int wide = (STAR_RIGHT - STAR_LEFT) * (int)times, high = STAR_HEIGHT * (int)times;
    const float k = (float)times, base = star_words[i].base * k, size = (star_words[i].base - star_words[i].top) * k / CAPITAL;
    const size_t area = (size_t)wide * (size_t)high;
    uint8_t *cover = calloc(area, 3);
    if (!cover) return;
    uint8_t *around = cover + area;
    float length = -GAP;
    for (const char *p = star_words[i].text; *p;) {
      const LetterShape *shape = letter_shape(FACE_SPORT, next_letter(&p));
      if (!shape) { free(cover); return; }
      length += shape->right - shape->left + GAP;
    }
    const float across = (star_words[i].right - star_words[i].left) * k / length;
    float pen = (star_words[i].left - STAR_LEFT) * k;
    for (const char *p = star_words[i].text; *p;) {
      const LetterShape *shape = letter_shape(FACE_SPORT, next_letter(&p));
      const float end = pen + (shape->right - shape->left) * across, edge[4] = {pen, base - shape->top * size, end, base - shape->bottom * size};
      letter_write(shape, edge, cover, 1, wide, high);
      pen = end + GAP * across;
    }
    grow(cover, around, wide, high, 0.9f * k);
    soften(around, cover + area * 2, wide, high, (int)times / 4);
    for (int y = 0; y < high; y++) for (int x = 0; x < wide; x++) {
      const int c = cover[(size_t)y * (size_t)wide + (size_t)x], halo = around[(size_t)y * (size_t)wide + (size_t)x], a = c + halo * (255 - c) / 255;
      const float part = ((float)y - star_words[i].top * k) / (base - star_words[i].top * k), t = part < 0 ? 0 : part > 1 ? 1 : part, f = a ? (float)c / (float)a : 0;
      uint8_t *to = out + ((size_t)y * width * times + STAR_LEFT * times + (size_t)x) * 4;
      to[0] = (uint8_t)(104 + (255 - 27 * t - 104) * f), to[1] = (uint8_t)(66 + (244 - 58 * t - 66) * f), to[2] = (uint8_t)((150 - 150 * t) * f), to[3] = (uint8_t)a;
    }
    free(cover);
  }
}
