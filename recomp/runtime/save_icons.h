// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the player's own icons for a
// game's data, chosen on the file select in place of the Miis and the game's four icons
// (save_icons.c, recomp/translate/experiment_save_icons.py, recomp/tools/save_icons.py).
#pragma once
#include <stdint.h>

// For the game. How many icons the file has, 0 when there is none (the game is then left as
// it was); the icon at a place of the file select's list; an icon painted into a 128 by 128
// RGB5A3 picture of the game's memory, as the game paints a Mii's face.
int save_icons_count(void);
int save_icons_at(int place);
void save_icons_paint(uint32_t address, int number);
// The file's own picture of an icon, plain RGBA and square, or 0 (save_select.c).
const uint8_t *save_icons_picture(int number, int *side);
// The file select's texts that speak of Miis, made to speak of icons only, in the file of
// texts a loaded archive holds (its address in the game's memory). Each is changed once.
void save_icons_texts(uint32_t archive);

// For gx_texture.c, as boost_bar.h: a painted icon is drawn from the file's larger picture.
uint64_t save_icons_key(uint32_t address);
int save_icons_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height);
