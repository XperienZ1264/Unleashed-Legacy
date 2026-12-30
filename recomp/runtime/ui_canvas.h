// A picture the console draws for itself on top of the game's: the in-game video settings
// (video_menu.c). Shapes and text are drawn by the processor into a buffer of
// premultiplied RGBA, which the graphics backend lays over the game's picture.
#pragma once
#include <stdint.h>

typedef struct {
  int width, height;
  uint8_t *pixels;  // width * height * 4, premultiplied by alpha, top row first.
  float scale;      // Pixels to a unit of what is drawn on it. 0 is 1.
} UiCanvas;

// Colors are 0xRRGGBBAA, not premultiplied.
#define UI_RGBA(r, g, b, a) ((uint32_t)(r) << 24 | (uint32_t)(g) << 16 | (uint32_t)(b) << 8 | (uint32_t)(a))

void ui_canvas_size(UiCanvas *canvas, int width, int height);  // Clears it as well.
void ui_canvas_clear(UiCanvas *canvas);

// A box with rounded corners, filled with a color that goes from top to bottom.
void ui_fill_box(UiCanvas *canvas, float x, float y, float width, float height, float radius, uint32_t top, uint32_t bottom);
// Its outline, `thickness` wide, inside the box.
void ui_line_box(UiCanvas *canvas, float x, float y, float width, float height, float radius, float thickness, uint32_t color);

// A straight line with round ends, `thickness` wide.
void ui_line(UiCanvas *canvas, float x0, float y0, float x1, float y1, float thickness, uint32_t color);

// A shape with straight sides, its corners rounded outwards by `radius`.
typedef struct { float x, y; } UiPoint;
void ui_fill_shape(UiCanvas *canvas, const UiPoint *points, int count, float radius, uint32_t top, uint32_t bottom);

// A picture of plain RGBA, not premultiplied, scaled to a box.
void ui_picture(UiCanvas *canvas, const uint8_t *rgba, int from_width, int from_height, float x, float y, float width, float height);
// The same with its shape kept, as large as fits in the middle of a box, and sharp at any
// size: each pixel is worked out from the ones around it with Catmull and Rom's curve.
void ui_picture_fitted(UiCanvas *canvas, const uint8_t *rgba, int from_width, int from_height, float x, float y, float width, float height);

enum { UI_ALIGN_LEFT, UI_ALIGN_CENTER, UI_ALIGN_RIGHT };
typedef struct {
  float size;          // Height of the letters' box, in pixels.
  int bold;
  int condensed;       // A narrow face, as the game's menus use.
  uint32_t color;
  uint32_t outline;    // 0 for none.
  float outline_width;
  int align;
  int plain;           // An everyday face, as the words under the game's screens have.
  int japanese;        // Text in Japanese, which takes a face that has it.
} UiTextStyle;

// Writes UTF-8 text with its box's vertical middle at y. Returns the width it took.
float ui_text(UiCanvas *canvas, float x, float y, const char *text, const UiTextStyle *style);
float ui_text_width(const char *text, const UiTextStyle *style);
