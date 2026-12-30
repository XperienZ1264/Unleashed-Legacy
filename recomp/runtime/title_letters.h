// The large letters the port writes its menus' titles with, after the ones on the game's own
// screens. They are shapes, not pictures: how far a point is from their edge is worked out, so
// they are as sharp as the window whatever its size. Used by the options (menu_scenery.c) and by
// the map's screens (menu_skin.c).
#pragma once

enum { TITLE_LETTERS_HIGH = 42, TITLE_LETTERS_MOST = 32 };
typedef struct { const void *letter[TITLE_LETTERS_MOST]; int count; float wide; } MenuWord;

// Letters are 42 high, accents above that. 0 when there's a letter these don't have.
int title_letters_spell(const char *text, MenuWord *out);
// From a point to the nearest edge, less than 0 inside a letter. The text starts at 0, 0.
float title_letters_away(const MenuWord *word, float x, float y);
