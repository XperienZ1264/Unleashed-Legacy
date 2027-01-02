// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: playing with the keyboard and
// mouse, with keys of their own for daytime Sonic, for the Werehog and for the menus, which
// the options screen's keyboard panel changes (video_menu.c). A controller's buttons are fixed.
//
// In a stage a key does what its character's list says, and in menus what the menus' does. In
// menus a key no action has still does what controllers.ini says (arrows, Enter and so on),
// with W, A, S and D, Space to accept and Escape to go back, so that no choice of keys can
// leave a player unable to get back here. A controller works at the same time.
//
// A key is a GLFW key code, and a mouse button is KEY_MAP_MOUSE plus its number.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum { KEY_MAP_SONIC, KEY_MAP_WEREHOG, KEY_MAP_MENUS, KEY_MAP_CHARACTERS };
enum { KEY_MAP_MOUSE = 400, KEY_MAP_MOUSE_BUTTONS = 8, KEY_MAP_CODES = KEY_MAP_MOUSE + KEY_MAP_MOUSE_BUTTONS };
// What can be done, in the order the options show it. Not every character does all of it.
typedef enum {
  ACTION_JUMP, ACTION_BOOST, ACTION_CROUCH, ACTION_STEP_LEFT, ACTION_STEP_RIGHT,
  ACTION_HIT_LEFT, ACTION_HIT_RIGHT, ACTION_HIT_BOTH, ACTION_BLOCK, ACTION_GRAB, ACTION_UNLEASH, ACTION_DASH,
  ACTION_USE, ACTION_FORWARD, ACTION_BACK, ACTION_LEFT, ACTION_RIGHT,
  ACTION_PAUSE,
  ACTION_ACCEPT, ACTION_GO_BACK, ACTION_MENU_UP, ACTION_MENU_DOWN, ACTION_MENU_LEFT, ACTION_MENU_RIGHT,
  ACTION_PREVIOUS, ACTION_NEXT, ACTION_START, ACTION_SELECT, ACTION_EXTRA_ONE, ACTION_EXTRA_TWO, ACTION_PACK, ACTIONS
} KeyAction;

// The window's side, on its thread.
int key_map_wanted(void);                // Whether this game has it.
void key_map_start(void);                // The window is there: learns what the player's keyboard calls its keys.
// A key or mouse button went down or up. Returns whether it was taken: nothing else is to have it.
int key_map_key(int code, int down);
void key_map_release_all(void);          // The window is no longer the one in use.
void key_map_poll(void);                 // The place in the game may have changed under a key held.
double key_map_wait(void);               // How soon it wants to be polled again, in seconds.
int key_map_command(const char *line);   // "key hold space", "key release space", from the control pipe.

// The options' side.
int key_map_actions(int character, KeyAction actions[ACTIONS]);  // Returns how many. The dash is there with the modern Werehog alone.
int key_map_bound(int character, KeyAction action);              // The key an action has.
void key_map_bind(int character, KeyAction action, int code);    // One another action had is swapped with it.
void key_map_defaults(int character);
// Waits for the next key or button and gives it to an action.
void key_map_listen(int character, KeyAction action);
int key_map_listening(void);
void key_map_stop_listening(void);
uint32_t key_map_serial(void);           // Changes with any key.
// A key's name in one of video_menu.c's languages, short enough for a row.
void key_map_name(int code, int language, char *out, size_t size);
// The key that gives a Classic Controller's button (input.h) where the game is (pad_ps2.h), or -1.
int key_map_for_button(uint32_t button, int place);

// In the settings' file: the lines of the keys that aren't the usual ones, and one read back.
void key_map_write(FILE *file);
int key_map_read(const char *line);      // Whether it was one of them.
