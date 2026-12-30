// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: words in the heavy white
// lettering of a stage's pause menu, for the menu the console adds to cutscenes
// (cutscene_menu.c). The game has them painted in images, with no font to write others.
#pragma once
#include <stdint.h>

// A row of one of the menu's sheets, the words in its middle: how much of each pixel they cover.
enum { MENU_LETTERS_HEAVY_WIDE = 256, MENU_LETTERS_HEAVY_HIGH = 24 };
void menu_letters_heavy(const char *text, int japanese, uint8_t cover[MENU_LETTERS_HEAVY_HIGH][MENU_LETTERS_HEAVY_WIDE]);
