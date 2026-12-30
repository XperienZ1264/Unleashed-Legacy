// The frame of the port's own full screens (pause_menu.c, gallery_screen.c, map_screens.c): the panes across the top
// and the bottom with the edge of a great wheel, the title and a light that runs along an edge.
#pragma once
#include "ui_canvas.h"

typedef uint32_t MenuHue(uint32_t color);  // What a color is on that screen.
enum { MENU_ARC_HIGH = 190, MENU_TITLE_HIGH = 110, MENU_GLEAM_WIDE = 260, MENU_GLEAM_HIGH = 24 };

float menu_arc_edge(float x, float wide, int below);  // How far from the screen's edge the pane goes there.
// Each draws on the whole of a canvas: a pane is as wide as the screen and MENU_ARC_HIGH high.
void menu_arc(UiCanvas *c, float wide, int below, MenuHue *hue);
void menu_title(UiCanvas *c, const char *text, MenuHue *hue);
void menu_gleam(UiCanvas *c, MenuHue *hue);
// Darkens all that is under a picture nothing has been drawn on yet.
void menu_shade(UiCanvas *c, uint32_t color, float much);
// What can be chosen: lit, or of dark glass; and the light around what is.
void menu_plate(UiCanvas *c, float x, float y, float w, float h, float radius, int bright);
void menu_glow(UiCanvas *c, float x, float y, float w, float h, float radius, float much);
// The same around a plate whose sides lean, as far from it all round, on a canvas MENU_GLOW larger than the plate on every side.
enum { MENU_GLOW = 26 };
void menu_glow_leaning(UiCanvas *c, float w, float h, float slant, float round, MenuHue *hue);
