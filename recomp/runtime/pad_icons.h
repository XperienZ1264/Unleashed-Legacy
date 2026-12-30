// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the game's pictures of
// Classic Controller buttons, redrawn as an Xbox, Nintendo Switch or PlayStation
// controller's, or as the keys of the keyboard and mouse (pad_icons.c).
//
// The game keeps its button pictures in small images (a strip with a, b, L, R, +, the pad
// and x). When the graphics backend turns one of those into a texture, the console knows it
// by its bytes and paints its own buttons over the Wii's, in the same places: the buttons a
// PlayStation 2 style controller (pad_ps2.c) presses for each, now.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ui_canvas.h"

// In the order the options offer them.
enum { PAD_ICONS_XBOX, PAD_ICONS_SWITCH, PAD_ICONS_PLAYSTATION, PAD_ICONS_KEYBOARD, PAD_ICONS_STYLES };

// Two of them have an older controller whose pictures can be shown instead: the PlayStation's
// is the DualShock 4 rather than the DualSense, and Nintendo's the Wii's Classic Controller
// rather than the Switch Pro Controller.
void pad_icons_older(int style, int older);
int pad_icons_has_older(int style);
// The set of pictures for a style and that: the style's number, or one of these.
enum { PAD_ICONS_PS4 = PAD_ICONS_STYLES, PAD_ICONS_WII, PAD_ICONS_SETS };
int pad_icons_set(int style);

// The buttons of a modern controller, by where they sit: the four faces, then the rest.
typedef enum {
  PAD_FACE_BOTTOM, PAD_FACE_RIGHT, PAD_FACE_LEFT, PAD_FACE_TOP,
  PAD_SHOULDER_L, PAD_SHOULDER_R, PAD_TRIGGER_L, PAD_TRIGGER_R, PAD_START, PAD_SELECT, PAD_DPAD, PAD_STICK, PAD_PHYSICAL,
} PadPhysical;

void pad_icons_style(int style);  // From the settings, at start and when the menu changes it.
int pad_icons_chosen(void);       // That one, for what is about the controller itself.
// What the player has just used: the keyboard or mouse, whose keys are shown from then on, or
// the controller, which brings back the chosen one's buttons.
void pad_icons_keys_used(int keys);
int pad_icons_keys_now(void);
int pad_icons_style_now(void);    // The one shown.
const char *pad_icons_style_name(int style);  // As the settings' file has it.

// Whether a quick-time event's button is on the screen now.
int pad_icons_quick_time(void);
// For gx_draw.c: whether an image is of those buttons, and that one was drawn and can be seen.
// The game goes on drawing them, wholly clear, long after they fade.
int pad_icons_quick_image(uint32_t address);
void pad_icons_quick_shown(void);

// For gx_texture.c. A number that changes whenever the pictures must be drawn again, for an
// image the console has painted before at this address, 0 for any other.
uint64_t pad_icons_key(uint32_t address);
// After an image is decoded: paints the buttons when it is one of the game's. The image is
// then several times larger, so they are sharp on a screen of today, with smaller levels
// after it: *rgba, *width and *height are the new one's, and the levels are returned, or 0.
int pad_icons_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height);
// For the console's own menus, on the game's thread: draws the button or key that does something in
// the menus now, `height` high with its left edge at x and its middle at y. Returns its width.
enum { PAD_MENU_ACCEPT, PAD_MENU_BACK, PAD_MENU_PREVIOUS, PAD_MENU_NEXT, PAD_MENU_OTHER };
float pad_icons_draw(UiCanvas *canvas, int what, float x, float y, float height);
// The same for the top button, or its key, as Sonic uses it in a stage.
float pad_icons_draw_top(UiCanvas *canvas, float x, float y, float height);
// Where a file of the player's own pictures is: the one an environment variable names, or
// beside the video settings, as the console's folder is when they are not named.
void pad_icons_file(const char *name, const char *variable, char *path, size_t size);
