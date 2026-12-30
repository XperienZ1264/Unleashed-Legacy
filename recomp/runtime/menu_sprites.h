// What the screens the port draws over the game's share (save_select.c, map_screens.c): pictures
// drawn once and laid many times, words that fit where they go.
#pragma once
#include "ui_canvas.h"

typedef struct { UiCanvas canvas; uint64_t key; float w, h; } MenuSprite;

uint64_t menu_hash(const void *data, size_t size, uint64_t hash);
// The sprite's canvas when it has to be drawn again, or 0. `key` tells what it is drawn of.
UiCanvas *menu_sprite_renew(MenuSprite *sprite, uint64_t key, float w, float h, float scale);
// Lays one with its corner at x and y, `size` times as large, `alpha` of it showing and `light` added to it.
void menu_sprite_lay(UiCanvas *to, const MenuSprite *sprite, float x, float y, float scale, float size, float alpha, float light);
// Writes a word, narrowed until it fits in `most`, and returns its width.
float menu_words(UiCanvas *c, float x, float y, const char *text, float size, float most, int align, uint32_t color, uint32_t outline, float outline_width, int japanese);
