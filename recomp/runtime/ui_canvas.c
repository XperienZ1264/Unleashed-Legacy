// Drawing the console's own picture (ui_canvas.h). Shapes are worked out per pixel from
// their distance to the edge, which smooths their edges without a graphics library. Text
// comes from the system's fonts: on Windows, GDI draws each string in grey levels and
// that becomes how much of the color covers each pixel.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_canvas.h"

#ifdef _WIN32
#include <windows.h>
#endif

void ui_canvas_size(UiCanvas *canvas, int width, int height) {
  if (width != canvas->width || height != canvas->height || !canvas->pixels) {
    free(canvas->pixels);
    canvas->width = width;
    canvas->height = height;
    canvas->pixels = malloc((size_t)width * height * 4);
  }
  ui_canvas_clear(canvas);
}

void ui_canvas_clear(UiCanvas *canvas) {
  if (canvas->pixels) memset(canvas->pixels, 0, (size_t)canvas->width * canvas->height * 4);
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// Lays `color` over a pixel, with `cover` (0 to 1) of it showing.
static void blend(UiCanvas *canvas, int x, int y, uint32_t color, float cover) {
  if (x < 0 || y < 0 || x >= canvas->width || y >= canvas->height) return;
  float alpha = (float)(color & 0xff) / 255.0f * cover;
  if (alpha <= 0) return;
  uint8_t *p = canvas->pixels + ((size_t)y * canvas->width + x) * 4;
  float keep = 1 - alpha;
  p[0] = (uint8_t)lrintf((float)(color >> 24) * alpha + p[0] * keep);
  p[1] = (uint8_t)lrintf((float)(color >> 16 & 0xff) * alpha + p[1] * keep);
  p[2] = (uint8_t)lrintf((float)(color >> 8 & 0xff) * alpha + p[2] * keep);
  p[3] = (uint8_t)lrintf(255.0f * alpha + p[3] * keep);
}

static uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    float va = (float)(a >> shift & 0xff), vb = (float)(b >> shift & 0xff);
    out |= (uint32_t)lrintf(va + (vb - va) * t) << shift;
  }
  return out;
}

// How far a pixel's middle is outside a rounded box: negative inside.
static float box_distance(float px, float py, float x, float y, float width, float height, float radius) {
  float cx = x + width / 2, cy = y + height / 2;
  float qx = fabsf(px - cx) - (width / 2 - radius), qy = fabsf(py - cy) - (height / 2 - radius);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float inside = qx > qy ? qx : qy;
  return sqrtf(ox * ox + oy * oy) + (inside < 0 ? inside : 0) - radius;
}

static float scale_of(const UiCanvas *canvas) { return canvas->scale > 0 ? canvas->scale : 1; }

void ui_fill_box(UiCanvas *canvas, float x, float y, float width, float height, float radius, uint32_t top, uint32_t bottom) {
  float k = scale_of(canvas);
  x *= k, y *= k, width *= k, height *= k, radius *= k;
  if (radius > width / 2) radius = width / 2;
  if (radius > height / 2) radius = height / 2;
  for (int py = (int)floorf(y) - 1; py <= (int)ceilf(y + height) + 1; py++) {
    uint32_t color = mix(top, bottom, clamp01(((float)py + 0.5f - y) / height));
    for (int px = (int)floorf(x) - 1; px <= (int)ceilf(x + width) + 1; px++) {
      float d = box_distance((float)px + 0.5f, (float)py + 0.5f, x, y, width, height, radius);
      blend(canvas, px, py, color, clamp01(0.5f - d));
    }
  }
}

void ui_line_box(UiCanvas *canvas, float x, float y, float width, float height, float radius, float thickness, uint32_t color) {
  float k = scale_of(canvas);
  x *= k, y *= k, width *= k, height *= k, radius *= k, thickness *= k;
  if (radius > width / 2) radius = width / 2;
  if (radius > height / 2) radius = height / 2;
  for (int py = (int)floorf(y) - 1; py <= (int)ceilf(y + height) + 1; py++) {
    for (int px = (int)floorf(x) - 1; px <= (int)ceilf(x + width) + 1; px++) {
      float d = box_distance((float)px + 0.5f, (float)py + 0.5f, x, y, width, height, radius);
      float cover = clamp01(0.5f - d) - clamp01(0.5f - (d + thickness));
      blend(canvas, px, py, color, cover);
    }
  }
}

void ui_line(UiCanvas *canvas, float x0, float y0, float x1, float y1, float thickness, uint32_t color) {
  float k = scale_of(canvas);
  x0 *= k, y0 *= k, x1 *= k, y1 *= k, thickness *= k;
  float half = thickness / 2, dx = x1 - x0, dy = y1 - y0, length2 = dx * dx + dy * dy;
  int left = (int)floorf(fminf(x0, x1) - half) - 1, right = (int)ceilf(fmaxf(x0, x1) + half) + 1;
  int top = (int)floorf(fminf(y0, y1) - half) - 1, bottom = (int)ceilf(fmaxf(y0, y1) + half) + 1;
  for (int py = top; py <= bottom; py++) {
    for (int px = left; px <= right; px++) {
      float qx = (float)px + 0.5f - x0, qy = (float)py + 0.5f - y0;
      float t = length2 > 0 ? clamp01((qx * dx + qy * dy) / length2) : 0;
      float ex = qx - t * dx, ey = qy - t * dy;
      blend(canvas, px, py, color, clamp01(half + 0.5f - sqrtf(ex * ex + ey * ey)));
    }
  }
}

void ui_fill_shape(UiCanvas *canvas, const UiPoint *points, int count, float radius, uint32_t top, uint32_t bottom) {
  enum { MOST = 16 };
  UiPoint at[MOST];
  float k = scale_of(canvas), left = 1e9f, right = -1e9f, high = 1e9f, low = -1e9f;
  if (count > MOST) return;
  radius *= k;
  for (int i = 0; i < count; i++) {
    at[i] = (UiPoint){points[i].x * k, points[i].y * k};
    left = fminf(left, at[i].x - radius), right = fmaxf(right, at[i].x + radius);
    high = fminf(high, at[i].y - radius), low = fmaxf(low, at[i].y + radius);
  }
  for (int py = (int)floorf(high) - 1; py <= (int)ceilf(low) + 1; py++) {
    uint32_t color = mix(top, bottom, clamp01(((float)py + 0.5f - high) / (low - high)));
    for (int px = (int)floorf(left) - 1; px <= (int)ceilf(right) + 1; px++) {
      float x = (float)px + 0.5f, y = (float)py + 0.5f, nearest = 1e9f;
      int inside = 0;
      for (int i = 0, j = count - 1; i < count; j = i++) {
        float dx = at[i].x - at[j].x, dy = at[i].y - at[j].y, length2 = dx * dx + dy * dy;
        float t = length2 > 0 ? clamp01(((x - at[j].x) * dx + (y - at[j].y) * dy) / length2) : 0;
        nearest = fminf(nearest, hypotf(x - at[j].x - t * dx, y - at[j].y - t * dy));
        if ((at[j].y > y) != (at[i].y > y) && x < at[j].x + (y - at[j].y) / dy * dx) inside = !inside;
      }
      blend(canvas, px, py, color, clamp01(0.5f - (inside ? -nearest : nearest) + radius));
    }
  }
}

void ui_picture(UiCanvas *canvas, const uint8_t *rgba, int from_width, int from_height, float x, float y, float width, float height) {
  float k = scale_of(canvas), across = (float)from_width / (width * k), down = (float)from_height / (height * k);
  int left = (int)lrintf(x * k), high = (int)lrintf(y * k), w = (int)lrintf(width * k), h = (int)lrintf(height * k);
  int points = (int)ceilf(fmaxf(across, down));
  points = points < 1 ? 1 : points > 8 ? 8 : points;
  for (int py = 0; py < h; py++) {
    for (int px = 0; px < w; px++) {  // Each pixel the mean of the points of the picture under it, weighed by their alpha.
      uint32_t sum[4] = {0};
      for (int i = 0; i < points * points; i++) {
        int fx = (int)(((float)px + ((float)(i % points) + 0.5f) / (float)points) * across), fy = (int)(((float)py + ((float)(i / points) + 0.5f) / (float)points) * down);
        const uint8_t *p = rgba + ((size_t)(fy < from_height ? fy : from_height - 1) * from_width + (fx < from_width ? fx : from_width - 1)) * 4;
        for (int c = 0; c < 3; c++) sum[c] += (uint32_t)p[c] * p[3];
        sum[3] += p[3];
      }
      if (sum[3]) blend(canvas, left + px, high + py, UI_RGBA(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3], 0xff), (float)sum[3] / (255.0f * (float)(points * points)));
    }
  }
}

static float curve(float t) {
  t = fabsf(t);
  return t < 1 ? 1 + t * t * (1.5f * t - 2.5f) : t < 2 ? 2 + t * (-4 + t * (2.5f - 0.5f * t)) : 0;
}

// Which of a row's `from` pixels make up pixel `at` of `to`, and how much of each.
static int weigh(int at, int from, int to, int *first, float *weights, int most) {
  float step = (float)from / (float)to, wide = step > 1 ? step : 1, middle = ((float)at + 0.5f) * step - 0.5f, sum = 0;
  int start = (int)ceilf(middle - 2 * wide), end = (int)floorf(middle + 2 * wide);
  if (start < 0) start = 0;
  if (end > from - 1) end = from - 1;
  if (end - start >= most) end = start + most - 1;
  for (int i = start; i <= end; i++) sum += weights[i - start] = curve(((float)i - middle) / wide);
  for (int i = start; i <= end; i++) weights[i - start] /= sum;
  *first = start;
  return end - start + 1;
}

void ui_picture_fitted(UiCanvas *canvas, const uint8_t *rgba, int from_width, int from_height, float x, float y, float width, float height) {
  enum { MOST_WEIGHTS = 256 };
  float k = scale_of(canvas), size = fminf(width * k / (float)from_width, height * k / (float)from_height), weights[MOST_WEIGHTS];
  int w = (int)lrintf((float)from_width * size), h = (int)lrintf((float)from_height * size), first;
  if (w < 1 || h < 1) return;
  int left = (int)lrintf((x + width / 2) * k - (float)w / 2), high = (int)lrintf((y + height / 2) * k - (float)h / 2);
  // Across first, into colors multiplied by alpha, then down.
  float *rows = calloc((size_t)w * from_height * 4, sizeof *rows);
  if (!rows) return;
  for (int px = 0; px < w; px++) {
    int count = weigh(px, from_width, w, &first, weights, MOST_WEIGHTS);
    for (int fy = 0; fy < from_height; fy++) {
      float *out = rows + ((size_t)fy * w + px) * 4;
      const uint8_t *p = rgba + ((size_t)fy * from_width + first) * 4;
      for (int i = 0; i < count; i++, p += 4) {
        float part = weights[i] * (float)p[3] / 255;
        for (int c = 0; c < 3; c++) out[c] += part * (float)p[c];
        out[3] += part;
      }
    }
  }
  for (int py = high < 0 ? -high : 0; py < h && high + py < canvas->height; py++) {
    int count = weigh(py, from_height, h, &first, weights, MOST_WEIGHTS);
    for (int px = 0; px < w; px++) {
      float sum[4] = {0};
      for (int i = 0; i < count; i++) for (int c = 0; c < 4; c++) sum[c] += weights[i] * rows[((size_t)(first + i) * w + px) * 4 + c];
      if (sum[3] <= 0.002f) continue;
      uint32_t color[3];
      for (int c = 0; c < 3; c++) color[c] = (uint32_t)lrintf(255 * clamp01(sum[c] / sum[3] / 255));
      blend(canvas, left + px, high + py, UI_RGBA(color[0], color[1], color[2], 0xff), clamp01(sum[3]));
    }
  }
  free(rows);
}

#ifdef _WIN32
// A string drawn in white on black: its grey levels, one byte a pixel.
typedef struct { int width, height; uint8_t *cover; } Glyphs;

static HFONT make_font(const UiTextStyle *style) {
  // Bahnschrift comes with Windows 10 and 11 and has narrow weights much like a game menu's
  // lettering. Windows puts in a font it has for any face it doesn't.
  const wchar_t *face = style->condensed ? (style->bold ? L"Bahnschrift SemiBold SemiCondensed" : L"Bahnschrift SemiCondensed")
                                         : (style->bold ? L"Bahnschrift SemiBold" : L"Bahnschrift");
  if (style->plain) face = L"Arial";
  // Bahnschrift has no Japanese, and TextOutW doesn't look for it elsewhere: Yu Gothic UI,
  // also in every Windows 10 and 11, writes it.
  if (style->japanese) face = style->bold ? L"Yu Gothic UI Semibold" : L"Yu Gothic UI";
  return CreateFontW(-(int)lrintf(style->size), 0, 0, 0, FW_NORMAL, 0, 0, 0, style->japanese ? SHIFTJIS_CHARSET : DEFAULT_CHARSET, OUT_TT_PRECIS,
                     CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

// Making a font takes longer than writing with it, so each thread that writes keeps the last ones it used.
enum { FONTS = 24 };
static HFONT font_for(const UiTextStyle *style) {
  static _Thread_local struct { HFONT font; int size, kind; } kept[FONTS];
  static _Thread_local int next;
  const int size = (int)lrintf(style->size), kind = !!style->bold | !!style->condensed << 1 | !!style->plain << 2 | !!style->japanese << 3;
  for (int i = 0; i < FONTS; i++) if (kept[i].font && kept[i].size == size && kept[i].kind == kind) return kept[i].font;
  if (kept[next].font) DeleteObject(kept[next].font);
  HFONT font = make_font(style);
  kept[next].font = font, kept[next].size = size, kept[next].kind = kind, next = (next + 1) % FONTS;
  return font;
}
static HDC text_dc(void) {
  static _Thread_local HDC dc;
  if (!dc) dc = CreateCompatibleDC(0);
  return dc;
}

static wchar_t *wide(const char *text) {
  int count = MultiByteToWideChar(CP_UTF8, 0, text, -1, 0, 0);
  wchar_t *out = calloc((size_t)(count > 0 ? count : 1), sizeof *out);
  if (count > 0) MultiByteToWideChar(CP_UTF8, 0, text, -1, out, count);
  return out;
}

static Glyphs draw_glyphs(const char *text, const UiTextStyle *style, int pad) {
  Glyphs out = {0};
  wchar_t *string = wide(text);
  int length = (int)wcslen(string);
  HDC dc = text_dc();
  HFONT font = font_for(style);
  HGDIOBJ old_font = SelectObject(dc, font);
  SIZE size = {0};
  GetTextExtentPoint32W(dc, string, length, &size);
  out.width = size.cx + pad * 2;
  out.height = size.cy + pad * 2;
  BITMAPINFO info = {.bmiHeader = {.biSize = sizeof info.bmiHeader, .biWidth = out.width, .biHeight = -out.height, .biPlanes = 1,
                                   .biBitCount = 32, .biCompression = BI_RGB}};
  void *bits = 0;
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, 0, 0);
  if (bitmap && bits) {
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    memset(bits, 0, (size_t)out.width * out.height * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, pad, pad, string, length);
    GdiFlush();
    out.cover = malloc((size_t)out.width * out.height);
    const uint8_t *from = bits;
    for (int i = 0; i < out.width * out.height; i++) out.cover[i] = from[i * 4 + 1];  // Green: grey text has all three alike.
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
  }
  SelectObject(dc, old_font);
  free(string);
  return out;
}

float ui_text_width(const char *text, const UiTextStyle *style) {
  wchar_t *string = wide(text);
  HDC dc = text_dc();
  HGDIOBJ old_font = SelectObject(dc, font_for(style));
  SIZE size = {0};
  GetTextExtentPoint32W(dc, string, (int)wcslen(string), &size);
  SelectObject(dc, old_font);
  free(string);
  return (float)size.cx;
}

float ui_text(UiCanvas *canvas, float x, float y, const char *text, const UiTextStyle *asked) {
  float k = scale_of(canvas);
  UiTextStyle scaled = *asked;
  const UiTextStyle *style = &scaled;
  scaled.size *= k, scaled.outline_width *= k, x *= k, y *= k;
  int pad = (int)ceilf(style->outline ? style->outline_width : 0) + 1;
  Glyphs glyphs = draw_glyphs(text, style, pad);
  if (!glyphs.cover) return 0;
  float width = (float)(glyphs.width - pad * 2);
  float left = style->align == UI_ALIGN_CENTER ? x - width / 2 : style->align == UI_ALIGN_RIGHT ? x - width : x;
  int origin_x = (int)lrintf(left) - pad, origin_y = (int)lrintf(y - (float)(glyphs.height - pad * 2) / 2) - pad;
  if (style->outline) {
    // The outline is the text grown by its width in every direction: each of its pixels spreads
    // over a disc, a line of the disc at a time.
    int reach = (int)ceilf(style->outline_width), wide_at[2 * 64 + 1];
    if (reach > 64) reach = 64;
    for (int dy = -reach; dy <= reach; dy++) {
      int w = reach;
      while (w >= 0 && (float)(w * w + dy * dy) > style->outline_width * style->outline_width + 0.5f) w--;
      wide_at[dy + reach] = w;
    }
    uint8_t *grown = calloc(1, (size_t)glyphs.width * glyphs.height);
    for (int gy = 0; grown && gy < glyphs.height; gy++) {
      for (int gx = 0; gx < glyphs.width; gx++) {
        const uint8_t from = glyphs.cover[gy * glyphs.width + gx];
        if (!from) continue;
        for (int dy = -reach; dy <= reach; dy++) {
          const int w = wide_at[dy + reach], y_at = gy + dy;
          if (w < 0 || y_at < 0 || y_at >= glyphs.height) continue;
          const int first = gx - w < 0 ? 0 : gx - w, last = gx + w >= glyphs.width ? glyphs.width - 1 : gx + w;
          uint8_t *line = grown + (size_t)y_at * glyphs.width;
          for (int i = first; i <= last; i++) if (line[i] < from) line[i] = from;
        }
      }
    }
    for (int gy = 0; grown && gy < glyphs.height; gy++) {
      for (int gx = 0; gx < glyphs.width; gx++) {
        const int most = grown[gy * glyphs.width + gx];
        if (most) blend(canvas, origin_x + gx, origin_y + gy, style->outline, (float)most / 255.0f);
      }
    }
    free(grown);
  }
  for (int gy = 0; gy < glyphs.height; gy++) {
    for (int gx = 0; gx < glyphs.width; gx++) {
      int c = glyphs.cover[gy * glyphs.width + gx];
      if (c) blend(canvas, origin_x + gx, origin_y + gy, style->color, (float)c / 255.0f);
    }
  }
  free(glyphs.cover);
  return width / k;
}
#else
// Elsewhere there's no system text drawing to lean on yet, so the menu shows its shapes
// only, and says so once.
static void no_text(void) {
  static int said;
  if (!said) fprintf(stderr, "video menu: text is only drawn on Windows for now\n");
  said = 1;
}
float ui_text_width(const char *text, const UiTextStyle *style) { (void)text; (void)style; no_text(); return 0; }
float ui_text(UiCanvas *canvas, float x, float y, const char *text, const UiTextStyle *style) {
  (void)canvas; (void)x; (void)y; (void)text; (void)style;
  no_text();
  return 0;
}
#endif
