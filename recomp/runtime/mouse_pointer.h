// EXPERIMENT, Sonic Unleashed (RSVE8P) only: the mouse as the Wii Remote's pointer in the
// game's menus, while the game stays set to the Classic Controller (mouse_pointer.c).
#pragma once
#include <stdint.h>

// The window's side. Positions are -1 to 1 across the window, y growing down.
int mouse_pointer_wanted(void);  // Whether this game, with these settings, has it.
void mouse_pointer_moved(float x, float y);
void mouse_pointer_left(void);   // The mouse went out of the window.
void mouse_pointer_button(int right, int down);
void mouse_pointer_wheel(float notches);  // Up is positive.
void mouse_pointer_other_used(void);  // A controller or key was used: the pointer goes away.
// Puts all of it into effect. Returns whether the system's own cursor should be hidden.
int mouse_pointer_poll(void);
double mouse_pointer_wait(void);  // How soon it wants to be polled again, in seconds.
int mouse_pointer_command(const char *line);  // "mouse ..." from the control pipe.

// For the console's own panels: where the mouse is, in the picture's 640 by 480, or 0
// when the mouse isn't what is being used.
int mouse_pointer_shown(void);  // It is in use, wherever it is.
int mouse_pointer_at(float *x, float *y);

// What the title calls (experiment_mouse_pointer.py), with what the game was about to use.
uint32_t mouse_pointer_loads(uint32_t controller);  // Where the game gets its cursor ready.
uint32_t mouse_pointer_aims(uint32_t controller);   // Where the cursor picks what's under it.
uint32_t mouse_pointer_shows(uint32_t controller);  // Where a screen draws its own cursor.
uint32_t mouse_pointer_hides(uint32_t hidden);      // Where the cursor is drawn or not.
uint32_t mouse_pointer_globe_loads(uint32_t type); // The world map's globe asks what is plugged in instead.
uint32_t mouse_pointer_globe_aims(uint32_t type);
void mouse_pointer_offers(void);                    // Where a menu over a stage asks what the cursor is on.
int mouse_pointer_place(float at[2]);               // Where it points, or 0 to leave it to the remote.
