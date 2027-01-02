// The player's settings (video_menu.c), as the options menu shows and changes them (options_menu.c).
#pragma once
#include <pthread.h>

#include "pad_icons.h"
#include "texture_pack.h"
#include "video_menu.h"

// How finely shadows are drawn, by its step in the menu: 0 for the Wii's way, then 512 to 8192.
enum { MOST_SHADOWS = 5 };
static inline int options_shadow_size(int step) { return step ? 256 << step : 0; }

enum { OPTIONS_LEAST_FPS = 30, OPTIONS_MOST_FPS = 60 };

// What the ready-made graphics set, all together: the Wii's, the most there is, or the player's own.
enum { PRESET_CUSTOM, PRESET_WII, PRESET_ULTRA, PRESETS };
typedef struct {
  int frame_rate, scale_numerator, scale_denominator, scale_percent, format, smooth, sharpness, brightness, contrast, saturation, lines, textures, samples, samples_alpha,
      light, shadows, blur, films;
} OptionsLooks;

typedef struct {
  int preset;                              // PRESET_CUSTOM and on: changing by hand anything it sets makes it the player's own.
  OptionsLooks own;                        // The player's, kept while another is on.
  int fullscreen, frame_rate, vsync;
  int volume, music, effects;              // In tenths, 0 to 10.
  int scale_numerator, scale_denominator;  // 0 until picked: the picture keeps the size it started at.
  int scale_percent;                       // Of the window's height, 0 while it is only the fraction above.
  int monitor, window_height;              // The screen's number from 1, and 0 while neither was picked.
  int full_height;                         // The resolution in full screen, by its height: 0 for the screen's own.
  int icons;                               // The buttons' pictures: PAD_ICONS_XBOX and on.
  int older[PAD_ICONS_STYLES];             // Whether they are the older controller's (pad_icons_older).
  int samples;                             // Antialiasing: 0 for none, then 2, 4 and 8 samples a pixel (1 << samples).
  int samples_alpha;                       // Whether what has holes, such as leaves, is antialiased too.
  int light;                               // 1 for the scenery's own light read through a smoother curve.
  int shadows;                             // 0 for the Wii's, 1 for 512 and each step twice the last (options_shadow_size).
  int blur;                                // 1 for modern Sonic's own blur, 0 for the Wii's.
  int headphones;                          // 1 for the surround sound made for headphones (binaural.c), beside the game's own setting.
  int battle_music;                        // 0 for the Werehog's common fights without their own music (game_sound.c).
  int quick_ps2;                           // 1 for quick-time events that ask for the PlayStation 2 version's buttons (pad_ps2.c).
  int films;                               // 1 for the cutscenes' videos enlarged with more care (gx_film_improved).
  // The picture as it goes to the window: its shape, and what gx_vulkan_post.c does to it.
  int format, smooth, sharpness, brightness, contrast, saturation, lines;  // In tenths; brightness, contrast and saturation leave it as it is at 10.
  int textures;                            // The least anisotropic filtering, as a power of two: 0 leaves the game's.
  int counter;
  char pack[TEXTURE_PACKS_ROOM];           // The texture packs chosen, the first before the rest, as texture_pack_choose takes them. Kept while they are off.
  int pack_on;
  int modern_sonic;                        // SONIC_ORIGINAL, SONIC_MODERN or SONIC_SUPER (video_menu.h); kept in boost-moderno.ini.
  int werehog;                             // WEREHOG_ORIGINAL or WEREHOG_MODERN (video_menu.h).
  int japanese_voices, no_subtitles;
} OptionsState;
extern OptionsState options_state;
extern pthread_mutex_t options_lock;       // Held to change it. The menu holds it as it runs.

void options_save(void);
void options_pack_changed(void);          // `pack` or `pack_on` is another.
void options_modern_set(int on);
void options_preset_set(int preset);     // Puts one of the ready-made graphics into effect.
void options_icons_picked(void);           // The player chose the controller in the menu: it isn't changed for him.
void options_scale_changed(void);          // The fraction is another.
void options_vsync_changed(void);
