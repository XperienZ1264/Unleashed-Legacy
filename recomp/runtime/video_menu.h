// The player's settings for Sonic Unleashed (RSVE8P): EXPERIMENT on its own branch. The game's
// options screen changes them (options_menu.h), at once, and they are kept in opciones-video.ini
// beside the console (WII_RECOMP_VIDEO_SETTINGS names another file).
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

void options_frame_rate_changed(void);  // Tells the drawing whether it adds pictures in between (gx_between.c).
int video_settings_frame_rate(void);  // The game's own frames a second, 1 to 60 (frame_limit.c).
int video_settings_pictures(void);    // Those shown, 1 to 144, with the pictures in between (gx_vulkan.c).
// The ways to play daytime Sonic, as saved. SSonic is the modern one in all he does, with Super Sonic's looks (super_sonic.c).
enum { SONIC_ORIGINAL, SONIC_MODERN, SONIC_SUPER };
int video_settings_modern(void);      // Whether daytime Sonic is the modern one, SSonic included, for its own hooks.
int video_settings_super(void);       // Whether he can change into Super Sonic.
// The Werehog's styles, as saved. The modern one dashes with the right trigger and takes hold with the
// button on the right (werehog_moves.c). 360test has those buttons, and moves as the Xbox 360's (werehog_360.c).
enum { WEREHOG_ORIGINAL, WEREHOG_MODERN, WEREHOG_360TEST, WEREHOG_STYLES };
int video_settings_quick_ps2(void);   // Whether quick-time events ask for the PlayStation 2 version's buttons.
int video_settings_werehog(void);
int video_settings_blur(void);        // Whether his boost has the blur made for it.

// For the graphics backends, as each picture is shown: the picture to lay over the game's,
// stretched over all of it, or 0 for none. Give it the size the game's has in the window.
// *changed says its pixels differ from the last one handed out.
const UiCanvas *video_menu_overlay(int width, int height, int *changed);
// A backend that can lay the picture over the game's says so once it's ready to. Until
// then the options screen stays the game's own (OpenGL, for now).
void video_menu_can_draw(void);
int video_menu_ready(void);

// The controller there is, as pads.c finds it: its pictures are shown until the player chooses
// others in the menu. `older` is as pad_icons_older has it, or -1 to leave what was chosen.
void video_menu_controller(int style, int older);

// Settings read once at start, before the window opens.
void video_settings_load(void);
int video_settings_vsync(void);  // 1: pictures wait for the display's refresh.
unsigned video_settings_vsync_serial(void);  // Changes each time vsync is switched in the menu.
int video_settings_fullscreen_wanted(void);
// What is done to the picture on its way to the window (gx_vulkan_post.c): 0 when nothing is.
typedef struct { int smooth; float sharpness, brightness, contrast, saturation, lines; } VideoPicture;
int video_settings_picture(VideoPicture *picture);
// The part of a window the picture fills, black beside it.
enum { VIDEO_FORMAT_WHOLE, VIDEO_FORMAT_16_9, VIDEO_FORMAT_4_3, VIDEO_FORMAT_ORIGINAL, VIDEO_FORMATS };
void video_settings_shape(int across, int down);  // The one the game draws for, which is the original.
void video_settings_area(int width, int height, int *x, int *y, int *w, int *h);
void video_settings_pack_toggle(void);  // The texture pack on or off, from its key (key_map.c).
int video_settings_textures(void);  // The least anisotropic filtering for textures with smaller levels, as a power of two.
// The picture's size, as a fraction of the Wii's, and a count that changes each time the
// menu picks another. Backends that can make the picture again between frames do.
unsigned video_settings_scale_serial(void);
void video_settings_scale(int *numerator, int *denominator);
int video_settings_menu_lines(void);   // How finely the port draws its own menus and letters.
int video_settings_area_height(void);  // Of the picture in the window, as last shown.
int video_settings_area_width(void);
int video_settings_drawn_height(void);  // The same at the resolution chosen for full screen: what the scale is a percentage of.
// A percentage of that height as quarters of the Wii's size. Returns 0 when it is more than can be drawn.
int video_settings_scale_for(int percent, int height, int *quarters);
