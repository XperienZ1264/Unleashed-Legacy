// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the options screen, with four tabs
// (system, controls, audio and video) of rows, and a panel that explains the row chosen
// (options_menu.c), after a design of the player's own.
//
// The game's own options screen is still what opens, with its background, title, music and way
// in and out. Its list of categories isn't made, and the console draws the tabs over it, sharp at
// any size, as a picture laid over the game's (ui_canvas.h). While it is open the console reads
// the controller, keyboard and mouse, and asks the title to change what only the game can: the
// language, the vibration, the sound's channels and the sounds of its menus
// (recomp/translate/experiment_video_menu.py).
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// What the title calls, on the game's thread.
void options_menu_layout(uint32_t project);  // A layout was read: the options screen's loses its list.
int options_menu_on(void);
int options_menu_subtitles(void);  // Whether a cutscene's subtitles are shown.                   // Whether the console has the screen, asked each frame it is open.
// Each frame, until it says OPTIONS_ASKS_NOTHING: what the title is to do. The ones with a value have it added.
enum {
  OPTIONS_ASKS_NOTHING, OPTIONS_ASKS_LEAVE, OPTIONS_ASKS_MOVED, OPTIONS_ASKS_ACCEPTED, OPTIONS_ASKS_BACK,
  OPTIONS_ASKS_LANGUAGE = 16,   // The row of the game's own language panel: 0 to 5.
  OPTIONS_ASKS_CHANNELS = 32,   // The row of its sound panel: 0 to 2.
  OPTIONS_ASKS_VIBRATION = 48,  // The row of its vibration panel: 0 for on, 1 for off.
};
int options_menu_ask(void);
// While the game waits out a long frame (frame_limit.c): sees to the player, so the menu answers
// at once at any frame rate. Returns whether the wait should end, as there is something to show or do.
int options_menu_between_frames(void);

// The same menu over the world map, opened there with Start. The title calls the first each frame of
// the map, which hands over what it is to do as options_menu_ask does, and the second on the frames
// the map takes buttons, which says whether the menu opens. The map goes on under it, shown no buttons.
// `busy` is whether the title is still saving, which holds the map back a moment as the menu closes.
int options_menu_map_ask(int busy);
int options_menu_map_start(void);
// The map's line of buttons, which says so: the title calls the second as it writes it, and the first
// says when to write it again, as a save state from before may hold the game's own.
int options_menu_map_line(void);
void options_menu_map_lined(void);

// For the picture laid over the game's (video_menu.c), at the size it has: 0 while the menu isn't
// open. `opacity` is how much of it shows, as it fades in and out, and *serial changes with its pixels.
const UiCanvas *options_menu_picture(int width, int height, float *opacity, unsigned *serial);
int options_menu_showing(void);
int options_menu_over_map(void);  // Open over the world map, or closing there: the map gets no pointer.
int options_menu_wheel(int up);   // Returns 0 when the menu isn't open.
int options_menu_mouse(void);     // Whether the mouse is in use over it, so the system's cursor shows.
int options_menu_language(void);  // The one of the game's texts, as in options_words.h.
