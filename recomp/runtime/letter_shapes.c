// The letters of Windows' fonts as shapes (letter_shapes.h).
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "letter_shapes.h"

#ifdef _WIN32
#include <windows.h>

// Georgia's numbers go up and down like small letters, and the game's are all as high as a capital: those are Cambria's.
enum { NUMBERS = FACES, NUMBERS_LEANING, MADE_WITH };
enum { EM = 160, KEPT = 4096, FULL = 128 };  // Letters are drawn once at this size, and FULL is a pixel all ink.
typedef struct { uint32_t key; LetterShape shape; } Kept;

// Faces in every Windows 10 and 11, chosen by comparing them with the game's letters. `out` moves their
// edges out by that part of a pixel, for the game's that are a little heavier.
static const struct { const wchar_t *name; int weight, leaning; float out; } faces[MADE_WITH] = {
  [FACE_PLAIN] = {L"Yu Gothic Medium", FW_NORMAL, 0, 0.5f},
  [FACE_SPORT] = {L"Bahnschrift", FW_BOLD, 0, 1},
  [FACE_SPORT_LEANING] = {L"Bahnschrift", FW_BOLD, 1, 1},
  [FACE_SERIF] = {L"Georgia", FW_BOLD, 0, 0},
  [FACE_SERIF_LEANING] = {L"Georgia", FW_BOLD, 1, 0},
  [NUMBERS] = {L"Cambria", FW_BOLD, 0, 0},
  [NUMBERS_LEANING] = {L"Cambria", FW_BOLD, 1, 0}};

static HDC face_dc(int face) {
  static HDC kept[MADE_WITH];
  if (kept[face]) return kept[face];
  kept[face] = CreateCompatibleDC(0);
  SelectObject(kept[face], CreateFontW(-EM, 0, 0, 0, faces[face].weight, (DWORD)faces[face].leaning, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       ANTIALIASED_QUALITY, DEFAULT_PITCH, faces[face].name));
  return kept[face];
}

static int make_shape(int face, int code, LetterShape *out) {
  const MAT2 same = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
  GLYPHMETRICS m;
  if (code >= '0' && code <= '9' && (face == FACE_SERIF || face == FACE_SERIF_LEANING)) face = face == FACE_SERIF ? NUMBERS : NUMBERS_LEANING;
  HDC dc = face_dc(face);
  const wchar_t letter = (wchar_t)code;
  WORD number = 0xffff;
  if (GetGlyphIndicesW(dc, &letter, 1, &number, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR || number == 0xffff) return 0;
  const DWORD size = GetGlyphOutlineW(dc, (UINT)code, GGO_GRAY8_BITMAP, &m, 0, 0, &same);
  if (size == GDI_ERROR) return 0;
  out->advance = (float)m.gmCellIncX / EM;
  if (!size) return 1;
  uint8_t *ink = malloc(size);
  const int stride = ((int)m.gmBlackBoxX + 3) & ~3, w = (int)m.gmBlackBoxX + 2, h = (int)m.gmBlackBoxY + 2;
  uint32_t *sum = calloc((size_t)(w + 1) * (size_t)(h + 1), sizeof *sum);
  if (!ink || !sum || GetGlyphOutlineW(dc, (UINT)code, GGO_GRAY8_BITMAP, &m, size, ink, &same) == GDI_ERROR) { free(ink), free(sum); return 0; }
#define INK(x, y) ((x) < 0 || (y) < 0 || (x) >= w - 2 || (y) >= h - 2 ? 0 : ink[(y) * stride + (x)])
  const int more = (int)(faces[face].out * 64);
  for (int y = 0; y < h; y++) {
    uint32_t row = 0;
    for (int x = 0; x < w; x++) {
      const int here = INK(x - 1, y - 1), a = INK(x - 2, y - 1), b = INK(x, y - 1), c = INK(x - 1, y - 2), d = INK(x - 1, y);
      int most = a > b ? a : b;
      most = c > most ? c : most, most = d > most ? d : most;
      row += (uint32_t)(here * 2 + (most > here ? (most - here) * more / 32 : 0));
      sum[(size_t)(y + 1) * (size_t)(w + 1) + (size_t)x + 1] = sum[(size_t)y * (size_t)(w + 1) + (size_t)x + 1] + row;
    }
  }
#undef INK
  free(ink);
  // The empty edge around it is only as wide as the ink that was moved out.
  const float edge = faces[face].out;
  out->w = w, out->h = h, out->sum = sum;
  out->left = ((float)m.gmptGlyphOrigin.x - edge) / EM, out->right = ((float)m.gmptGlyphOrigin.x + (float)m.gmBlackBoxX + edge) / EM;
  out->top = ((float)m.gmptGlyphOrigin.y + edge) / EM, out->bottom = ((float)m.gmptGlyphOrigin.y - (float)m.gmBlackBoxY - edge) / EM;
  return 1;
}

const LetterShape *letter_shape(int face, int code) {
  static Kept kept[KEPT];
  static int count;
  static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  const uint32_t key = (uint32_t)(face + 1) << 24 | (uint32_t)code;
  if (code <= 0 || code > 0xffff) return 0;
  pthread_mutex_lock(&lock);
  uint32_t at = key * 2654435761u >> 20;
  while (kept[at].key && kept[at].key != key) at = (at + 1) % KEPT;
  if (!kept[at].key && count < KEPT * 3 / 4) {
    if (!make_shape(face, code, &kept[at].shape)) kept[at].shape.advance = -1;
    kept[at].key = key, count++;
  }
  const LetterShape *shape = kept[at].key && kept[at].shape.advance >= 0 ? &kept[at].shape : 0;
  pthread_mutex_unlock(&lock);
  return shape;
}
#else
const LetterShape *letter_shape(int face, int code) { (void)face; (void)code; return 0; }  // Only written on Windows for now (ui_canvas.c).
enum { FULL = 128 };
#endif

static float ink_before(const LetterShape *o, float x, float y) {
  x = x < 0 ? 0 : x > (float)o->w ? (float)o->w : x, y = y < 0 ? 0 : y > (float)o->h ? (float)o->h : y;
  int i = (int)x, j = (int)y;
  if (i >= o->w) i = o->w - 1;
  if (j >= o->h) j = o->h - 1;
  const float u = x - (float)i, v = y - (float)j;
  const uint32_t *above = o->sum + (size_t)j * (size_t)(o->w + 1) + i, *under = above + o->w + 1;
  return ((float)above[0] * (1 - u) + (float)above[1] * u) * (1 - v) + ((float)under[0] * (1 - u) + (float)under[1] * u) * v;
}

void letter_write(const LetterShape *o, const float edge[4], uint8_t *plane, int step, int wide, int high) {
  if (!o || !o->sum || edge[2] <= edge[0] || edge[3] <= edge[1]) return;
  const float sx = (float)o->w / (edge[2] - edge[0]), sy = (float)o->h / (edge[3] - edge[1]), whole = 1 / (FULL * sx * sy);
  const int first = (int)floorf(edge[0]), end = (int)ceilf(edge[2]), low = (int)ceilf(edge[3]);
  for (int y = (int)floorf(edge[1]); y < low; y++) {
    if (y < 0 || y >= high) continue;
    const float above = ((float)y - edge[1]) * sy, under = above + sy;
    float before = 0;
    for (int x = first; x < end; x++) {
      const float next = ((float)x + 1 - edge[0]) * sx, now = ink_before(o, next, under) - ink_before(o, next, above), cover = (now - before) * whole;
      before = now;
      if (x < 0 || x >= wide || cover <= 0) continue;
      uint8_t *p = plane + ((size_t)y * (size_t)wide + (size_t)x) * (size_t)step;
      const int value = cover >= 1 ? 255 : (int)(cover * 255 + 0.5f);
      if (value > *p) *p = (uint8_t)value;
    }
  }
}
