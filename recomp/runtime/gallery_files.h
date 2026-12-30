// EXPERIMENT for Sonic Unleashed (RSVE8P): what the game's gallery shows, read from the disc for the
// port's own screen of it (gallery_screen.c): the illustrations, the songs' backgrounds, the films'
// and documents' pictures, and the texts in the game's language. They are shown as they are.
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

enum { GALLERY_ART, GALLERY_MUSIC, GALLERY_VIDEOS, GALLERY_DOCUMENTS, GALLERY_KINDS };
enum { GALLERY_ITEMS = 216, GALLERY_MOST = 96 };
extern const int gallery_from[GALLERY_KINDS + 1];  // Where each kind's start, one after another.

// On the game's thread, each frame: reads at most one of the things that are missing, first of all what
// is needed for the one chosen. `open` tells which can be seen, of that kind.
void gallery_files_load(int language, int kind, int chosen, int still, const uint8_t *open);

// Puts a picture of the disc's, of 16 or 256 colors (.gvr), in a larger one of RGBA. Returns 0 when it is another kind.
int gallery_decode(const uint8_t *file, uint32_t bytes, uint8_t *to, int wide, int high, int x0, int y0);

// On the picture's thread, between these two.
void gallery_files_hold(void);
void gallery_files_release(void);
unsigned gallery_files_number(int kind, int item);  // Changes when there's something new of it.

typedef struct { uint8_t *rgba; int w, h; } GalleryPicture;
// The large one is only there for the last few that were chosen. 0 when it isn't there.
const GalleryPicture *gallery_picture(int kind, int item, int large);
const GalleryPicture *gallery_backdrop(void);  // What is behind the documents.

typedef enum { GALLERY_NUMBER /* "Video 3" */, GALLERY_NAME, GALLERY_ABOUT, GALLERY_WHERE /* it is, while it is locked. */, GALLERY_TITLE, GALLERY_SUBTITLE, GALLERY_PAGE /* These three of a document. */, GALLERY_TEXTS } GalleryText;
int gallery_has(int kind, int item, GalleryText what);
// Writes it in a line, narrowed to fit in `most`, and returns its width.
float gallery_line(UiCanvas *c, int kind, int item, GalleryText what, float x, float y, float size, float most, int align, uint32_t color, uint32_t outline);
// Writes it in as many lines as it takes, smaller if it would be more than `high`. Returns where it ends.
float gallery_paragraph(UiCanvas *c, int kind, int item, GalleryText what, float x, float y, float w, float high, float size, int align, uint32_t color);
