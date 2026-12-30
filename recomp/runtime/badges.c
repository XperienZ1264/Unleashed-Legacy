// The heads and medals beside the counts of lives and medals (badges.h).
//
// The game's are some 27 pixels wide, so no filter makes them sharp. These are
// the same designs as shapes, worked out for each pixel from how far it is from their edges.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badges.h"
#include "disc_pack.h"
#include "gallery_files.h"

typedef struct { float r, g, b; } Rgb;
typedef struct { float r, g, b, a; } Ink;  // Its colors are by its alpha.
typedef struct { UiPoint at[260]; int count; } Path;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float smooth(float from, float to, float v) { v = clamp01((v - from) / (to - from)); return v * v * (3 - 2 * v); }
static Rgb mix(Rgb a, Rgb b, float t) { t = clamp01(t); return (Rgb){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static void over(Ink *to, Rgb c, float a) {
  a = clamp01(a);
  to->r = c.r * a + to->r * (1 - a), to->g = c.g * a + to->g * (1 - a), to->b = c.b * a + to->b * (1 - a), to->a = a + to->a * (1 - a);
}
static void put(UiCanvas *c, int x, int y, Ink p) {
  uint8_t *o = c->pixels + ((size_t)y * (size_t)c->width + (size_t)x) * 4;
  const float keep = 1 - p.a, add[4] = {p.r, p.g, p.b, p.a * 255};
  for (int k = 0; k < 4; k++) o[k] = (uint8_t)fminf(add[k] + (float)o[k] * keep + 0.5f, 255);
}

// ---- Outlines, written as in an SVG: M and L to a point, Q and C along a curve to one.
static void path_add(Path *p, float x, float y) { if (p->count < (int)(sizeof p->at / sizeof *p->at)) p->at[p->count++] = (UiPoint){x, y}; }
static void path_read(Path *p, const char *text) {
  UiPoint now = {0, 0};
  p->count = 0;
  while (*text) {
    const char kind = *text++;
    UiPoint q[3];
    const int points = kind == 'C' ? 3 : kind == 'Q' ? 2 : 1, steps = points == 1 ? 1 : 12;
    for (int i = 0; i < points; i++) {
      char *end;
      q[i].x = strtof(text, &end), q[i].y = strtof(end, &end), text = end;
    }
    for (int i = 1; i <= steps; i++) {
      const float t = (float)i / (float)steps, s = 1 - t;
      if (points == 1) path_add(p, q[0].x, q[0].y);
      else if (points == 2) path_add(p, s * s * now.x + 2 * s * t * q[0].x + t * t * q[1].x, s * s * now.y + 2 * s * t * q[0].y + t * t * q[1].y);
      else path_add(p, s * s * s * now.x + 3 * s * s * t * q[0].x + 3 * s * t * t * q[1].x + t * t * t * q[2].x, s * s * s * now.y + 3 * s * s * t * q[0].y + 3 * s * t * t * q[1].y + t * t * t * q[2].y);
    }
    now = q[points - 1];
  }
}
// How far a point is from the outline, less than 0 inside, and the way there.
static float path_far(const Path *p, float x, float y, UiPoint *way) {
  float best = 1e12f;
  int inside = 0;
  for (int i = 0, j = p->count - 1; i < p->count; j = i++) {
    const UiPoint a = p->at[j], b = p->at[i];
    const float ex = b.x - a.x, ey = b.y - a.y, px = x - a.x, py = y - a.y, long_ = ex * ex + ey * ey, t = long_ > 0 ? clamp01((px * ex + py * ey) / long_) : 0;
    const float dx = px - ex * t, dy = py - ey * t, d = dx * dx + dy * dy;
    if (d < best) { best = d; if (way) *way = (UiPoint){dx, dy}; }
    if ((a.y > y) != (b.y > y) && x < ex * (y - a.y) / ey + a.x) inside = !inside;
  }
  best = sqrtf(best);
  if (way && best > 1e-4f) way->x /= inside ? -best : best, way->y /= inside ? -best : best;  // Outwards.
  return inside ? -best : best;
}

// ---- The heads, in a square of 1024.
enum { HEAD_DAY, HEAD_NIGHT, HEAD_SUPER, HEADS };
typedef struct { const char *head, *eye, *far_eye; float x, y, wide, high, lean; Rgb color, light, edge, iris; float light_much; } Head;
static const Head heads[HEADS] = {
  {"M90 290Q130 272 238 297C330 190 470 134 610 133C740 135 840 190 903 260Q780 270 708 355C840 360 930 440 946 540Q805 535 740 597C840 640 902 715 900 804Q760 757 600 765C480 842 300 842 205 737"
   "C165 734 120 716 121 692C124 672 142 666 155 669Q106 570 128 445Q92 365 90 290",
   "M248 592C278 594 284 560 288 500C294 420 340 370 410 370C480 374 502 440 502 535C502 625 440 694 374 694Q320 686 258 666", "M172 455C205 462 213 515 207 550Q184 592 218 669C172 655 147 600 147 535C147 490 158 457 172 455",
   430, 565, 38, 80, 0.09f, {0, 30, 170}, {60, 120, 255}, {196, 218, 255}, {0, 30, 170}, 0.34f},
  {"M1106 262Q1152 306 1262 297C1350 188 1480 138 1600 138C1790 146 1930 236 1968 375Q1872 330 1755 340C1890 376 2000 480 2007 609Q1896 552 1770 547C1890 636 1936 750 1918 885Q1800 770 1640 766C1480 845 1220 836 1127 706"
   "Q1060 680 1064 652Q1078 616 1118 638Q1140 656 1176 661Q1120 560 1150 440Q1104 350 1106 262",
   "M1272 588Q1320 592 1400 480Q1450 410 1520 377Q1556 450 1556 540Q1546 670 1410 670Q1350 656 1278 657", "M1187 468Q1200 522 1233 547Q1204 590 1245 656Q1175 632 1173 545Q1174 490 1187 468",
   1455, 565, 37, 80, 0.12f, {20, 0, 98}, {70, 48, 180}, {206, 200, 240}, {20, 0, 98}, 0.34f},
  // Super Sonic, all in one gold, after the picture the player gave.
  {"M80 342Q98 338 115 346C146 358 178 374 210 385C332 206 535 114 773 119C717 174 654 258 630 357C738 335 815 258 886 178C896 363 871 489 732 572C822 570 885 538 949 497C878 685 745 811 542 811Q514 811 486 811C416 839 283 867 213 778C171 776 140 766 140 744Q140 726 178 727C154 699 154 657 136 629Q108 587 117 514C90 468 79 405 80 342",
   "M244 707C311 720 311 664 346 608C374 545 423 506 465 506C496 510 504 559 502 587C496 650 472 699 444 716C395 748 353 748 322 738C290 727 269 725 244 730", "M158 574C168 608 202 650 202 664C202 699 213 724 234 730C213 744 192 734 174 702C150 660 151 608 158 574",
   415, 660, 23, 61, 0.12f, {255, 210, 0}, {255, 210, 0}, {255, 255, 255}, {255, 210, 0}, 0}};

static void paint_head(UiCanvas *c, int which, float left, float top, float size) {
  static Path shape[HEADS][3];
  static atomic_int read_of;
  static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  if (!atomic_load(&read_of)) {
    pthread_mutex_lock(&lock);
    if (!atomic_load(&read_of)) for (int i = 0; i < HEADS; i++) path_read(&shape[i][0], heads[i].head), path_read(&shape[i][1], heads[i].eye), path_read(&shape[i][2], heads[i].far_eye);
    atomic_store(&read_of, 1);
    pthread_mutex_unlock(&lock);
  }
  const Head *h = &heads[which];
  const float scale = c->scale ? c->scale : 1, unit = size / 1024 * 0.88f, one = 1 / (unit * scale), from = which == HEAD_NIGHT ? 1024 : 0;
  const Rgb white = {255, 255, 255}, edge = h->edge;
  for (int py = (int)fmaxf(0, top * scale); py < (int)((top + size) * scale) + 1 && py < c->height; py++) for (int px = (int)fmaxf(0, left * scale); px < (int)((left + size) * scale) + 1 && px < c->width; px++) {
    // The game's are a little smaller than their square, and to its left and top.
    const float x = (((float)px + 0.5f) / scale - left - size * 0.075f) / unit + from, y = (((float)py + 0.5f) / scale - top - size * 0.085f) / unit;
    const float d = path_far(&shape[which][0], x, y, 0), shade = path_far(&shape[which][0], x - 8, y - 46, 0);
#define COVER(far) clamp01(0.5f - (far) / one)
    Ink p = {0};
    over(&p, (Rgb){0, 0, 0}, 0.62f * (1 - smooth(8, 46, shade)));
    over(&p, mix(edge, white, smooth(36, 14, d)), COVER(d - 36));
    over(&p, h->color, COVER(d));
    // A faint light over the top of the head.
    over(&p, h->light, COVER(d) * h->light_much * smooth(520, 130, y));
    over(&p, white, COVER(fminf(path_far(&shape[which][1], x, y, 0), path_far(&shape[which][2], x, y, 0))));
    const float ex = x - h->x, ey = y - h->y, ax = (ex * cosf(h->lean) + ey * sinf(h->lean) * -1) / h->wide, ay = (ex * sinf(h->lean) + ey * cosf(h->lean)) / h->high, r = sqrtf(ax * ax + ay * ay);
    over(&p, h->iris, COVER((r - 1) * h->wide));
    if (p.a > 0) put(c, px, py, p);
  }
}

// ---- The medals, in a square of 512 with the middle at 256.
static const char *const rays[] = {
  "M216 106C196 62 226 30 262 14C258 52 270 84 300 110", "M318 112Q348 102 350 74Q358 60 377 68Q386 108 362 138", "M376 152Q398 130 442 138Q412 152 404 188",
};
enum { RAYS = 12, STARS = 3, FULL = 290 };  // The medal's radius, rim and all, in those units.
static Path ray[RAYS], crescent, star[STARS];
static UiPoint ray_middle[RAYS];
static float ray_reach[RAYS];
static void medal_paths(void) {
  int count = 0;
  for (int i = 0; i < 4; i++) {
    Path p;
    path_read(&p, rays[0]);
    for (int k = 0; k < p.count; k++) for (int turn = 0; turn < i; turn++) p.at[k] = (UiPoint){512 - p.at[k].y, p.at[k].x};
    ray[count++] = p;
    for (int j = 1; j < 3; j++) {
      path_read(&p, rays[j]);
      for (int k = 0; k < p.count; k++) p.at[k] = (UiPoint){i & 1 ? 512 - p.at[k].x : p.at[k].x, i & 2 ? 512 - p.at[k].y : p.at[k].y};
      ray[count++] = p;
    }
  }
  for (int i = 0; i < RAYS; i++) {
    for (int k = 0; k < ray[i].count; k++) ray_middle[i].x += ray[i].at[k].x / (float)ray[i].count, ray_middle[i].y += ray[i].at[k].y / (float)ray[i].count;
    for (int k = 0; k < ray[i].count; k++) ray_reach[i] = fmaxf(ray_reach[i], hypotf(ray[i].at[k].x - ray_middle[i].x, ray[i].at[k].y - ray_middle[i].y));
  }
  path_read(&crescent, "M345 58C365 170 250 345 78 290C104 392 178 466 270 466C382 466 468 372 468 262C468 170 418 92 345 58");
  static const float stars[STARS][4] = {{157, 192, 64, -0.06f}, {203, 87, 34, 0.25f}, {274, 137, 36, 0}};
  for (int i = 0; i < STARS; i++) for (int k = 0; k < 10; k++) {
    const float a = (float)k * 0.62831853f + stars[i][3], r = stars[i][2] * (k & 1 ? 0.42f : 1);
    path_add(&star[i], stars[i][0] + r * sinf(a), stars[i][1] - r * cosf(a));
  }
}
// A line of metal with a round back, lit from above and the left. `d` is how far from its middle, along `way`.
static Rgb metal(int moon, float d, float half, UiPoint way) {
  const float slope = fmaxf(-1, fminf(1, d / half)), light = 0.5f - 0.5f * slope * (way.x * 0.6f + way.y * 0.8f);
  const Rgb dark = moon ? (Rgb){52, 74, 92} : (Rgb){84, 62, 34}, plain = moon ? (Rgb){150, 176, 192} : (Rgb){172, 148, 100}, lit = moon ? (Rgb){240, 250, 255} : (Rgb){255, 244, 208};
  return light < 0.5f ? mix(dark, plain, light * 2) : mix(plain, lit, light * 2 - 1);
}

static Ink face(int moon, float x, float y, float one, float turned, int back) {
  Ink p = {0};
  const float dx = x - 256, dy = y - 256, r = sqrtf(dx * dx + dy * dy);
  const UiPoint out = r > 0.01f ? (UiPoint){dx / r, dy / r} : (UiPoint){0, 0};
#define LINE(d, half) clamp01(0.5f + ((half) - fabsf(d)) / one)
  const Rgb ground = moon ? mix((Rgb){34, 92, 150}, (Rgb){8, 28, 58}, r / 250) : mix((Rgb){74, 48, 26}, (Rgb){26, 16, 10}, r / 250);
  over(&p, ground, 1);
  UiPoint way = {0, 0};
  // The glass it is under shines at the top left, and moves to the right as it turns.
  const float gx = (dx / FULL + 0.24f - 0.6f * turned) * 0.82f + (dy / FULL + 0.36f) * 0.57f, gy = (dy / FULL + 0.36f) * 0.82f - (dx / FULL + 0.24f - 0.6f * turned) * 0.57f;
  const float glass = moon ? sqrtf(gx * gx / 0.17f + gy * gy / 0.19f) : sqrtf(gx * gx / 0.15f + gy * gy / 0.30f), much = back ? 0.25f : 1;
  const float gleam = clamp01((1 - glass) * FULL * 0.4f / one + 0.5f) * (r < 236);
  if (moon) {
    over(&p, mix((Rgb){226, 250, 255}, (Rgb){92, 196, 240}, glass), gleam * much * (0.62f + 0.32f * (1 - glass)));
    for (int i = 0; i < STARS; i++) {
      const float d = path_far(&star[i], x, y, &way);
      over(&p, (Rgb){6, 24, 52}, 0.5f * (1 - smooth(0, 14, d)));
      over(&p, mix(metal(1, d + 8, 9, way), (Rgb){255, 255, 255}, back ? 0 : 0.6f), COVER(d));
    }
    const float d = path_far(&crescent, x, y, &way), ax = x - 268, ay = y - 272, arc = sqrtf(ax * ax + ay * ay) - 101;
    over(&p, (Rgb){4, 18, 40}, 0.6f * (1 - smooth(4, 22, d)));
    Rgb stone = mix((Rgb){24, 214, 226}, (Rgb){0, 108, 184}, clamp01((x + y - 330) / 480));
    stone = mix(stone, (Rgb){0, 146, 176}, 0.45f * (0.5f + 0.5f * sinf(x * 0.031f + 1.3f * sinf(y * 0.023f))));
    if (arc < 0) stone = mix(stone, (Rgb){96, 240, 246}, 0.3f);
    over(&p, stone, COVER(d));
    if (d < 0) over(&p, metal(1, arc, 9, (UiPoint){ax / (arc + 101), ay / (arc + 101)}), LINE(arc, 8));
    over(&p, mix(metal(1, d, 10, way), (Rgb){240, 250, 255}, 0.4f), LINE(d, 9));
  } else {
    float near = 1e9f;
    for (int i = 0; i < RAYS && r > 130; i++) {
      UiPoint to;
      if (hypotf(x - ray_middle[i].x, y - ray_middle[i].y) - ray_reach[i] > fminf(near, 24)) continue;
      const float d = path_far(&ray[i], x, y, &to);
      if (d < near) near = d, way = to;
    }
    if (r > 140) {
      over(&p, (Rgb){10, 4, 2}, 0.6f * (1 - smooth(4, 20, near)));
      over(&p, mix((Rgb){255, 74, 48}, (Rgb){168, 22, 16}, clamp01((y - 40) / 440) * 0.7f + 0.3f * smooth(200, 140, r)), COVER(near));
      over(&p, metal(0, near, 9, way), LINE(near, 8));
    }
    over(&p, mix((Rgb){226, 44, 30}, (Rgb){124, 10, 10}, 0.5f + dy / 300), COVER(r - 145));
    over(&p, metal(0, r - 145, 9, out), LINE(r - 145, 8));
    over(&p, (Rgb){70, 4, 4}, 0.5f * LINE(r - 100, 8));
    const float hx = dx + 14, hy = dy + 26, spot = sqrtf(hx * hx + hy * hy);
    over(&p, mix((Rgb){255, 96, 70}, (Rgb){190, 14, 16}, spot / 104), COVER(r - 88));
    over(&p, (Rgb){255, 214, 190}, 0.8f * (1 - smooth(4, 40, spot)) * COVER(r - 84));
    over(&p, metal(0, r - 88, 8, out), LINE(r - 88, 7));
    over(&p, mix((Rgb){255, 252, 226}, (Rgb){236, 190, 130}, glass), gleam * much * (0.5f + 0.38f * smooth(1.1f, 0.1f, glass)));
  }
#undef LINE
  return p;
}

static void medal(UiCanvas *c, int moon, int turn, float mx, float my, float radius) {
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, medal_paths);
  static const float angles[BADGE_TURNS] = {0, 37, 55, 82, 103, 122, 142, 160};  // As wide as the game's.
  const float scale = c->scale ? c->scale : 1, angle = angles[turn & 7] * 0.017453293f, squeeze = fabsf(cosf(angle)), side = sinf(angle), thick = 0.1f * side, to = turn < 4 ? 1 : -1;
  const float one = FULL / (radius * scale);
  for (int py = (int)fmaxf(0, (my - radius) * scale - 1); py < (int)((my + radius) * scale) + 2 && py < c->height; py++) for (int px = (int)fmaxf(0, (mx - radius) * scale - 1); px < (int)((mx + radius) * scale) + 2 && px < c->width; px++) {
    const float x = (((float)px + 0.5f) / scale - mx) / radius, y = (((float)py + 0.5f) / scale - my) / radius;
    if (fabsf(y) > 1.05f) continue;
    Ink p = {0};
    const float reach = sqrtf(fmaxf(0, 1 - y * y)) * squeeze, mid = -to * thick / 2;
    if (thick > 0) {  // Its edge, on the side it turns away from.
      const float d = fabsf(x) - (reach + thick / 2);
      const float round = 0.5f + 0.5f * sinf(clamp01((x * to - (reach - thick / 2)) / thick) * 3.14159f);
      over(&p, mix(moon ? (Rgb){34, 50, 64} : (Rgb){52, 38, 18}, moon ? (Rgb){216, 236, 244} : (Rgb){236, 220, 166}, round * (0.75f - 0.45f * y)), COVER(d * FULL) * (fabsf(y) < 1));
    }
    const float u = (x - mid) / squeeze, r = sqrtf(u * u + y * y);
    // On the medal's plane; what a pixel covers of it is wider the more it is turned.
    const float wide = one * (r > 0.01f ? sqrtf(u * u / (squeeze * squeeze) + y * y) / r : 1), d = (r - 1) * FULL;
    if (d < wide) {
      const float cover = clamp01(0.5f - d / wide), rim = (r - 0.925f) * FULL;
      const UiPoint out = r > 0.01f ? (UiPoint){u / r, y / r} : (UiPoint){0, 0};
      Ink front = face(moon, 256 + u * FULL, 256 + y * FULL, one / fmaxf(0.35f, squeeze), turn < 4 ? side : 0, turn >= 4);
      over(&front, (Rgb){0, 0, 0}, 0.65f * smooth(-52, -18, rim));
      over(&front, metal(moon, rim, 19, out), clamp01(0.5f + (19 - fabsf(rim)) / wide));
      over(&front, moon ? (Rgb){14, 22, 32} : (Rgb){24, 16, 8}, clamp01(0.5f + (rim - 13) / fmaxf(wide, 3)));
      const float dim = turn >= 4 ? 0.62f + 0.07f * (float)(turn - 4) : 1;
      over(&p, (Rgb){front.r * dim, front.g * dim, front.b * dim}, cover);
    }
    if (p.a > 0) put(c, px, py, p);
  }
}

void badge(UiCanvas *c, int which, int turn, float x, float y, float size) {
  if (which < BADGE_SUN) paint_head(c, which == BADGE_NIGHT ? HEAD_NIGHT : HEAD_DAY, x, y, size);
  else medal(c, which == BADGE_MOON, turn, x + size * 0.482f, y + size * 0.51f, size * 0.43f);
}
void badge_super(UiCanvas *c, float x, float y, float size) { paint_head(c, HEAD_SUPER, x, y, size); }
void badge_medal(UiCanvas *c, int which, float x, float y, float r) { medal(c, which == BADGE_MOON, 0, x, y, r); }

// ---- The game's own, 32 by 32 each: the heads on one sheet, and each medal as it turns on another.
enum { SIDE = 32 };
static uint8_t originals[BADGES][SIDE * SIDE * 4];
static atomic_int originals_read;  // 1 once they are there, -1 when they can't be.

void badges_load(int language) {
  if (atomic_load(&originals_read)) return;
  static const struct { const char *name; int wide; } sheets[] = {{"ui_mf_04.gvr", 64}, {"ui_sun_medals.gvr", 128}, {"ui_moon_medals.gvr", 128}};
  static const struct { int sheet, x; } cut[BADGES] = {{0, 0}, {0, SIDE}, {1, 0}, {2, 0}};
  char path[64];
  uint32_t bytes = 0;
  snprintf(path, sizeof path, "%s/work/KeyMain.onz", disc_folder(language));
  uint8_t *all = disc_unpacked(path, &bytes), *sheet = malloc(128 * 64 * 4);
  int worked = all && sheet;
  for (int i = 0; worked && i < BADGES; i++) {
    uint32_t size = 0;
    const int wide = sheets[cut[i].sheet].wide;
    const uint8_t *file = disc_inside(all, bytes, sheets[cut[i].sheet].name, &size);
    worked = file && gallery_decode(file, size, sheet, wide, 64, 0, 0);
    for (int y = 0; worked && y < SIDE; y++) memcpy(originals[i] + y * SIDE * 4, sheet + (y * wide + cut[i].x) * 4, SIDE * 4);
  }
  free(all), free(sheet);
  if (!worked) fprintf(stderr, "file select: %s isn't as expected, so the port's medals are shown in the original games too\n", path);
  atomic_store(&originals_read, worked ? 1 : -1);
}
int badge_original(UiCanvas *c, int which, float x, float y, float size) {
  if (atomic_load(&originals_read) != 1) return 0;
  ui_picture_fitted(c, originals[which], SIDE, SIDE, x, y, size, size);
  return 1;
}
