// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: a pause menu in the cutscenes,
// made of the stages' own pause screen (cutscene_menu.c).
//
// The game can't pause a cutscene, and lets Start skip only one that was seen before. Its
// cutscenes are run by a script, movie.nut, kept as text and compiled each time one plays.
// The console writes the menu into that text just before, in the script's own language and
// with the game's own objects: Start stops the picture and the sound and opens the menu, with
// "Continue" and "Skip Cutscene", and skipping works the first time too.
#pragma once
#include <stdint.h>

// What the title calls (recomp/translate/experiment_cutscene_menu.py), on the game's thread.
void cutscene_menu_script(uint32_t text, uint32_t name);  // A script is about to be compiled.

// The script asks the console by calling one of its functions with a number from
// CUTSCENE_MENU_ASKS, which no cutscene has.
enum {
  CUTSCENE_MENU_ASKS = 1000,
  CUTSCENE_MENU_WORDS = CUTSCENE_MENU_ASKS,  // The pictures are loaded: write the added row's words. 1 when done.
  CUTSCENE_MENU_MAY_OPEN,                    // Answered in the title: 0 while the game itself is stopped.
  CUTSCENE_MENU_MOUSE_X,                     // The mouse in the picture's 640 by 480, or -1 when not in use.
  CUTSCENE_MENU_MOUSE_Y,
  CUTSCENE_MENU_SOUND_OPEN,                  // Answered in the title: the sounds of the game's menus.
  CUTSCENE_MENU_SOUND_MOVE,
  CUTSCENE_MENU_SOUND_SKIP,
  CUTSCENE_MENU_SOUND_CONTINUE,
  CUTSCENE_MENU_MODERN,                      // Whether the menu is the port's own (pause_menu.h): then nothing of the game's is shown.
  CUTSCENE_MENU_ON,                          // It is open, on the first entry or, the next number, the second. Its answer is pause_menu_choice's.
  CUTSCENE_MENU_CHOSEN = CUTSCENE_MENU_ON + 2,  // And that one, or the next, has been accepted.
  CUTSCENE_MENU_ENDS = CUTSCENE_MENU_CHOSEN + 2,
  CUTSCENE_MENU_ASKS_END
};
int cutscene_menu_ask(uint32_t number);
int cutscene_menu_playing(void);  // Whether a cutscene with the menu is on, for the keyboard (key_map.c).
