// EXPERIMENT for Sonic Unleashed (RSVE8P): the screens over the world map drawn by the port, in a
// modern game only: a country's stages, the overall status and the extras (map_screens.c,
// recomp/translate/experiment_map_screens.py). The game's own go on running underneath, unseen.
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// For the title: each frame of the map, with its object, what the game read of the pad and what
// the map is doing. What isn't for the game any more is taken out of the pad.
enum { MAP_PAGES, MAP_LIST_OPENS /* or closes */, MAP_LIST, MAP_LEAVES };
void map_screens_frame(uint32_t map, uint32_t pad, int doing);
int map_screens_sound(void);  // One to make: 1 for moving, 2 for another country, 3 for accepting and 4 for going back.
// A stage to start: its country is written, then, once the game has listed that country's, its place there. Returns whether it is.
int map_screens_starts(uint32_t map);
int map_screens_places(uint32_t map);
void map_screens_globe(uint32_t globe);  // Every frame: it goes when a stage is to start.
void map_screens_asks(uint32_t globe, uint32_t pad);  // Each frame of its notice, whether to go back to the title screen.
// The list has been left, so the game's own has to go at once. What it puts on the screen meanwhile is put away instead.
int map_screens_closes(void);
int map_screens_away(int set);  // -1 to ask.
int map_screens_hurries(void);  // The map comes back without waiting for its countries and its panel to come in, nor sounding as they do.
int map_screens_returns(void);  // For a second after the list has been left.
void map_screens_layer(uint32_t layer);  // One the game waits for: it goes to its last frame then.

int map_screens_tells(int done);  // Whether the game must light the entry chosen, until it is done: 2 when it must be put out before.

// For what the game draws (menu_skin.c): whether its own middle of the screen is left out.
int map_screens_hides(void);
int map_screens_goes(void);      // One of its pages is on its way out, and only what is of it is still left out.
int map_screens_showing(void);  // The mouse is this one's to look at.
int map_screens_notice(void);   // The notice is there, so the game's own over its dark is left out.
int map_screens_covers(void);   // Or the game's is left out: its own cursor isn't shown.
int map_screens_mouse(void);    // And is in use over it, so the system's cursor is shown.

// For the window's picture: whether it is on the screen, with a number that changes when it must
// be drawn again, and its drawing.
int map_screens_wanted(uint64_t now, unsigned *serial);
void map_screens_draw(UiCanvas *canvas, uint64_t now);
