// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: skips the Wii Remote strap
// warning at start-up (strap_skip.c). Does nothing for any other game.
#pragma once
#include <stdint.h>

void strap_skip_install(void);

// Whether the window should show black now: from start-up until the skipped warning's
// fade-out has ended, so not even a frame of it shows (gx_vulkan.c).
int strap_skip_hiding(void);
// Given each script as the game compiles it (cutscene_menu.c): takes the warning's call out
// of the start-up script, attract.nut, so the game never shows it or waits for it.
void strap_skip_script(uint32_t text, uint32_t name);
