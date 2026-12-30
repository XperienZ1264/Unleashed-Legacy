// The player's settings, the file they are kept in, and what the rest of the console asks about
// them (video_menu.h). The menu that changes them is options_menu.c's. Here too is what goes
// over the game's picture: that menu, the counter of frames and a save state's notice.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "boost_bar.h"
#include "gx_between.h"
#include "gx.h"
#include "key_map.h"
#include "options_menu.h"
#include "options_state.h"
#include "pad_icons.h"
#include "loading_screen.h"
#include "map_screens.h"
#include "gallery_screen.h"
#include "pause_menu.h"
#include "save_select.h"
#include "title_menu.h"
#include "savestate.h"
#include "timeline.h"
#include "video_menu.h"
#include "window_options.h"

pthread_mutex_t options_lock = PTHREAD_MUTEX_INITIALIZER;
OptionsState options_state = {.frame_rate = 30, .volume = 10, .music = 10, .effects = 10, .vsync = 1, .scale_denominator = 1, .icons = PAD_ICONS_XBOX,
                              .blur = 1, .films = 1, .brightness = 10, .contrast = 10, .saturation = 10};
#define settings options_state
#define lock options_lock
enum { MOST_TEXTURES = 4 };
static atomic_uint vsync_serial, scale_serial;
static int icons_chosen;  // The player chose the controller in the menu, this time.

static UiCanvas canvas;
static _Atomic int drawable;

void video_menu_can_draw(void) { drawable = 1; }
int video_menu_ready(void) { return drawable; }

static const char *settings_path(void) {
  const char *path = getenv("WII_RECOMP_VIDEO_SETTINGS");
  return path && *path ? path : "opciones-video.ini";
}

static int env_flag(const char *name, int fallback) {
  const char *text = getenv(name);
  return text && *text ? strcmp(text, "0") != 0 : fallback;
}

static int clamped(int value, int least, int most) { return value < least ? least : value > most ? most : value; }

// The modern Sonic's switch is in a file of its own, which recomp/translate/experiment_modern_boost.py's
// code reads the rest of. Other lines stay as they were.
static const char *modern_path(void) {
  const char *path = getenv("BOOST_MODERNO_INI");
  return path && *path ? path : "boost-moderno.ini";
}

static void modern_load(void) {
  FILE *file = fopen(modern_path(), "r");
  char line[256];
  int value;
  while (file && fgets(line, sizeof line, file)) if (sscanf(line, " activado = %d", &value) == 1) settings.modern_sonic = clamped(value, SONIC_ORIGINAL, SONIC_SUPER);
  if (file) fclose(file);
}

void options_modern_set(int on) {
  char *text = 0, line[256];
  size_t length = 0;
  int written = 0, value;
  settings.modern_sonic = on;
  boost_bar_forget();
  FILE *file = fopen(modern_path(), "r");
  while (!file || fgets(line, sizeof line, file)) {
    int ours = !file || sscanf(line, " activado = %d", &value) == 1;
    if (ours) snprintf(line, sizeof line, "activado = %d\n", on), written = 1;
    char *more = realloc(text, length + strlen(line) + 1);
    if (!more) break;
    text = more;
    memcpy(text + length, line, strlen(line) + 1);
    length += strlen(line);
    if (!file) break;
  }
  if (file) fclose(file);
  file = fopen(modern_path(), "w");
  if (file) {
    if (text) fputs(text, file);
    if (!written) fprintf(file, "activado = %d\n", on);
    fclose(file);
  } else fprintf(stderr, "options: can't write %s\n", modern_path());
  free(text);
}
int video_settings_modern(void) { return settings.modern_sonic != SONIC_ORIGINAL; }
int video_settings_super(void) { return settings.modern_sonic == SONIC_SUPER; }
// The Xbox 360's Werehog isn't in the options until it is finished: "werehog_360test = 1" in the settings file
// puts it in the modern one's place.
static int werehog_360test;
int video_settings_quick_ps2(void) { return settings.quick_ps2; }
int video_settings_werehog(void) { return settings.werehog && werehog_360test ? WEREHOG_360TEST : settings.werehog; }
int video_settings_blur(void) { return settings.blur; }

void video_settings_load(void) {
  // What the launcher asked for is the start; the file, written from the menu, comes after.
  settings.fullscreen = env_flag("WII_RECOMP_FULLSCREEN", 1);  // Full screen with no border unless asked otherwise.
  const char *fps = getenv("WII_RECOMP_EXPERIMENT_FPS");
  settings.frame_rate = fps && atoi(fps) == 60 ? 60 : 30;
  const char *present = getenv("WII_RECOMP_PRESENT");
  settings.vsync = !(present && (!strcmp(present, "immediate") || !strcmp(present, "mailbox")));
  FILE *file = fopen(settings_path(), "r");
  if (file) {
    char line[256];
    while (fgets(line, sizeof line, file)) {
      int value;
      // pantalla_completa isn't read: the game always starts over the whole screen.
      if (sscanf(line, "cuadros_por_segundo = %d", &value) == 1) settings.frame_rate = clamped(value, OPTIONS_LEAST_FPS, OPTIONS_MOST_FPS);
      else if (sscanf(line, "volumen = %d", &value) == 1) settings.volume = value < 0 ? 0 : value > 100 ? 10 : value / 10;
      else if (sscanf(line, "sincronizacion_vertical = %d", &value) == 1) settings.vsync = value != 0;
      else if (sscanf(line, "formato_de_imagen = %d", &value) == 1) settings.format = clamped(value, 0, VIDEO_FORMATS - 1);
      else if (sscanf(line, "suavizar_bordes = %d", &value) == 1) settings.smooth = value != 0;
      else if (sscanf(line, "filtro_de_texturas = %d", &value) == 1) { for (settings.textures = 0; settings.textures < MOST_TEXTURES && 1 << settings.textures < value;) settings.textures++; }
      else if (sscanf(line, "sombras_modernas = %d", &value) == 1) settings.shadows = value ? 2 : 0;  // As written before there were sizes: 1024.
      else if (sscanf(line, "resolucion_de_sombras = %d", &value) == 1) { for (settings.shadows = 0; settings.shadows < MOST_SHADOWS && options_shadow_size(settings.shadows) < value;) settings.shadows++; }
      else if (sscanf(line, "antialiasing_msaa = %d", &value) == 1) { for (settings.samples = 0; settings.samples < 3 && 1 << settings.samples < value;) settings.samples++; }
      else if (sscanf(line, "antialiasing_transparencias = %d", &value) == 1) settings.samples_alpha = value != 0;
      else if (sscanf(line, "filtro_gi_bicubico = %d", &value) == 1) settings.light = value != 0;
      else if (sscanf(line, "nitidez = %d", &value) == 1) settings.sharpness = clamped(value / 10, 0, 10);
      else if (sscanf(line, "brillo = %d", &value) == 1) settings.brightness = clamped(value / 10, 5, 15);
      else if (sscanf(line, "contraste = %d", &value) == 1) settings.contrast = clamped(value / 10, 5, 15);
      else if (sscanf(line, "saturacion = %d", &value) == 1) settings.saturation = clamped(value / 10, 0, 20);
      else if (sscanf(line, "lineas_de_tv = %d", &value) == 1) settings.lines = clamped(value / 10, 0, 10);
      else if (sscanf(line, "contador_de_fps = %d", &value) == 1) settings.counter = value != 0;
      else if (sscanf(line, "volumen_musica = %d", &value) == 1) settings.music = clamped(value / 10, 0, 10);
      else if (sscanf(line, "volumen_efectos = %d", &value) == 1) settings.effects = clamped(value / 10, 0, 10);
      else if (sscanf(line, "escala_de_resolucion = %d", &value) == 1) settings.scale_percent = clamped(value, 0, 400);
      else if (sscanf(line, "pantalla = %d", &value) == 1) settings.monitor = clamped(value, 0, 16);
      else if (sscanf(line, "alto_de_ventana = %d", &value) == 1) settings.window_height = clamped(value, 0, 8192);
      else if (sscanf(line, "alto_en_pantalla_completa = %d", &value) == 1) settings.full_height = value > 0 ? clamped(value, 480, 8192) : 0;
      else if (sscanf(line, "desenfoque_mejorado = %d", &value) == 1) settings.blur = value != 0;
      else if (sscanf(line, "auriculares_envolvente = %d", &value) == 1) settings.headphones = value != 0;
      else if (sscanf(line, "qte_de_ps2 = %d", &value) == 1) settings.quick_ps2 = value != 0;
      else if (sscanf(line, "cinematicas_mejoradas = %d", &value) == 1) settings.films = value != 0;
      else if (!strncmp(line, "selector_partidas = ", 20)) save_select_original = !strncmp(line + 20, "original", 8);
      else if (sscanf(line, "werehog_moderno = %d", &value) == 1) settings.werehog = value ? WEREHOG_MODERN : WEREHOG_ORIGINAL;
      else if (sscanf(line, "werehog_360test = %d", &value) == 1) werehog_360test = value != 0;
      else if (!strncmp(line, "voces = ", 8)) settings.japanese_voices = !strncmp(line + 8, "japones", 7);
      else if (sscanf(line, "subtitulos = %d", &value) == 1) settings.no_subtitles = value == 0;
      else if (sscanf(line, "iconos_playstation = %d", &value) == 1) settings.older[PAD_ICONS_PLAYSTATION] = value == 4;
      else if (!strncmp(line, "iconos_nintendo = ", 18)) settings.older[PAD_ICONS_SWITCH] = !strncmp(line + 18, "wii", 3);
      else if (!strncmp(line, "iconos_mando = ", 15)) {
        for (int style = 0; style < PAD_ICONS_STYLES; style++) if (!strncmp(line + 15, pad_icons_style_name(style), strlen(pad_icons_style_name(style)))) settings.icons = style;
      } else if (key_map_read(line)) continue;
      else {
        int numerator, denominator = 1;
        if (sscanf(line, "resolucion_interna = %d/%d", &numerator, &denominator) >= 1 && denominator >= 1 && numerator >= denominator
            && numerator <= 5 * denominator) {
          settings.scale_numerator = numerator, settings.scale_denominator = denominator;
          gx_scale_choose(numerator, denominator);
        }
      }
    }
    fclose(file);
    fprintf(stderr, "video menu: settings from %s\n", settings_path());
  }
  modern_load();
  audio_set_volume(settings.volume * 10);
  gx_copy_shadow_size(options_shadow_size(settings.shadows));
  options_frame_rate_changed();
  gx_samples_wanted = 1 << settings.samples, gx_samples_alpha = settings.samples_alpha, gx_light_bicubic = settings.light, gx_film_improved = settings.films;
  pad_icons_style(settings.icons);
  for (int i = 0; i < PAD_ICONS_STYLES; i++) pad_icons_older(i, settings.older[i]);
  fprintf(stderr, "video menu: full screen %s, %d frames a second, volume %d%%, vsync %s\n", settings.fullscreen ? "on" : "off",
          settings.frame_rate, settings.volume * 10, settings.vsync ? "on" : "off");
}

void options_save(void) {
  FILE *file = fopen(settings_path(), "w");
  if (!file) { fprintf(stderr, "video menu: can't write %s\n", settings_path()); return; }
  fprintf(file, "# Opciones de video, escritas desde el menu de Opciones del juego.\n");
  fprintf(file, "pantalla_completa = %d\ncuadros_por_segundo = %d\nvolumen = %d\nsincronizacion_vertical = %d\n", settings.fullscreen,
          settings.frame_rate, settings.volume * 10, settings.vsync);
  fprintf(file, "formato_de_imagen = %d\nsuavizar_bordes = %d\nfiltro_de_texturas = %d\nnitidez = %d\nbrillo = %d\ncontraste = %d\n", settings.format,
          settings.smooth, settings.textures ? 1 << settings.textures : 0, settings.sharpness * 10, settings.brightness * 10, settings.contrast * 10);
  fprintf(file, "saturacion = %d\nlineas_de_tv = %d\ncontador_de_fps = %d\nresolucion_de_sombras = %d\n", settings.saturation * 10, settings.lines * 10,
          settings.counter, options_shadow_size(settings.shadows));
  if (settings.scale_numerator) fprintf(file, "resolucion_interna = %d/%d\n", settings.scale_numerator, settings.scale_denominator);
  fprintf(file, "iconos_mando = %s\niconos_playstation = %d\niconos_nintendo = %s\n", pad_icons_style_name(settings.icons),
          settings.older[PAD_ICONS_PLAYSTATION] ? 4 : 5, settings.older[PAD_ICONS_SWITCH] ? "wii" : "switch");
  fprintf(file, "volumen_musica = %d\nvolumen_efectos = %d\ndesenfoque_mejorado = %d\nvoces = %s\nsubtitulos = %d\n", settings.music * 10,
          settings.effects * 10, settings.blur, settings.japanese_voices ? "japones" : "ingles", !settings.no_subtitles);
  fprintf(file, "antialiasing_msaa = %d\nantialiasing_transparencias = %d\nfiltro_gi_bicubico = %d\n", settings.samples ? 1 << settings.samples : 0, settings.samples_alpha, settings.light);
  fprintf(file, "werehog_moderno = %d\ncinematicas_mejoradas = %d\n", settings.werehog, settings.films);
  fprintf(file, "auriculares_envolvente = %d\nqte_de_ps2 = %d\n", settings.headphones, settings.quick_ps2);
  fprintf(file, "selector_partidas = %s\n", save_select_original ? "original" : "nuevo");
  if (werehog_360test) fprintf(file, "werehog_360test = 1\n");
  if (settings.scale_percent) fprintf(file, "escala_de_resolucion = %d\n", settings.scale_percent);
  if (settings.monitor) fprintf(file, "pantalla = %d\n", settings.monitor);
  if (settings.window_height) fprintf(file, "alto_de_ventana = %d\n", settings.window_height);
  if (settings.full_height) fprintf(file, "alto_en_pantalla_completa = %d\n", settings.full_height);
  key_map_write(file);
  fclose(file);
}

void options_icons_picked(void) { icons_chosen = 1; }

void video_menu_controller(int style, int older) {
  pthread_mutex_lock(&lock);
  if (!icons_chosen) {
    settings.icons = style;
    if (older >= 0) settings.older[style] = older;
    pad_icons_older(style, settings.older[style]);
    pad_icons_style(style);
    pad_icons_keys_used(0);  // A key pressed before the controller was found doesn't hide its buttons.
    fprintf(stderr, "video menu: buttons shown as %s, for the controller there is\n", pad_icons_style_name(style));
  }
  pthread_mutex_unlock(&lock);
}

// The game's own logic goes no faster than 60 (frame_limit.c). Above, the pictures in between are
// drawn; waiting for the screen, no more than it can show, or they would hold the game back.
int video_settings_frame_rate(void) { return settings.frame_rate > 60 ? 60 : settings.frame_rate; }
int video_settings_pictures(void) {
  int most = settings.vsync ? window_refresh_now() : OPTIONS_MOST_FPS;
  return settings.frame_rate < most ? settings.frame_rate : most;
}
void options_frame_rate_changed(void) { gx_between_on = video_settings_pictures() > 60; }
int video_settings_vsync(void) { return settings.vsync; }
unsigned video_settings_vsync_serial(void) { return atomic_load(&vsync_serial); }
void options_vsync_changed(void) { atomic_fetch_add(&vsync_serial, 1); }
void options_scale_changed(void) { atomic_fetch_add(&scale_serial, 1); }
int video_settings_fullscreen_wanted(void) { return settings.fullscreen; }
unsigned video_settings_scale_serial(void) { return atomic_load(&scale_serial); }
void video_settings_scale(int *numerator, int *denominator) {
  pthread_mutex_lock(&lock);
  *numerator = settings.scale_numerator ? settings.scale_numerator : gx_scale_numerator;
  *denominator = settings.scale_numerator ? settings.scale_denominator : gx_scale_denominator;
  pthread_mutex_unlock(&lock);
}

int video_settings_textures(void) { return settings.textures; }

int video_settings_picture(VideoPicture *picture) {
  *picture = (VideoPicture){settings.smooth, (float)settings.sharpness / 10, (float)settings.brightness / 10, (float)settings.contrast / 10,
                            (float)settings.saturation / 10, (float)settings.lines / 10};
  return settings.format || settings.smooth || settings.sharpness || settings.lines || settings.brightness != 10 || settings.contrast != 10 ||
         settings.saturation != 10;
}

// The shape the game draws its picture for, which the window has (window.c).
static atomic_int shape_across = 16, shape_down = 9;
void video_settings_shape(int across, int down) { atomic_store(&shape_across, across), atomic_store(&shape_down, down); }

void video_settings_area(int width, int height, int *x, int *y, int *w, int *h) {
  *x = *y = 0, *w = width, *h = height;
  int across = 16, down = 9;
  if (settings.format == VIDEO_FORMAT_WHOLE || width <= 0 || height <= 0) return;
  if (settings.format == VIDEO_FORMAT_4_3) across = 4, down = 3;
  else if (settings.format == VIDEO_FORMAT_ORIGINAL) across = atomic_load(&shape_across), down = atomic_load(&shape_down);
  if (width * down > height * across) *w = height * across / down, *x = (width - *w) / 2;
  else *h = width * down / across, *y = (height - *h) / 2;
}

// The picture's size when it is a percentage of the window's height, in quarters of the Wii's 456
// lines and never under them or over MOST_SCALE times them. 0 when it can't be that large.
int video_settings_scale_for(int percent, int height, int *quarters) {
  enum { LINES = 456, MOST_SCALE = 5 };
  int wanted = (percent * height * 4 + 100 * LINES - 1) / (100 * LINES);
  *quarters = clamped(wanted, 4, 4 * MOST_SCALE);
  return wanted < 4 * MOST_SCALE + 1;
}

static _Atomic int area_height, area_width;
int video_settings_area_width(void) { return atomic_load(&area_width); }
int video_settings_area_height(void) { return atomic_load(&area_height); }
static int drawn_height(int height) {
  if (!settings.full_height || !window_fullscreen()) return height;
  int wide, high, whole_wide, whole;
  window_full_size(settings.full_height, &wide, &high);
  window_full_size(0, &whole_wide, &whole);
  return whole ? height * high / whole : height;
}
int video_settings_drawn_height(void) { return drawn_height(video_settings_area_height()); }

// The window may be another size now: the picture follows, once it has kept that size for a moment.
static void follow_window(int height, uint64_t now) {
  static int seen;
  static uint64_t since;
  atomic_store(&area_height, height);
  height = drawn_height(height);
  if (height != seen) seen = height, since = now;
  if (!settings.scale_percent || now - since < 500000000ull) return;
  int quarters;
  video_settings_scale_for(settings.scale_percent, height, &quarters);
  if (settings.scale_numerator * 4 == quarters * settings.scale_denominator && settings.scale_numerator) return;
  settings.scale_numerator = quarters, settings.scale_denominator = 4;
  options_scale_changed();
  fprintf(stderr, "options: %d%% of %d lines: the picture is %d/4 of the Wii's\n", settings.scale_percent, height, quarters);
}

// How many pictures the window was given in the last second, for the counter.
static int pictures_a_second(uint64_t now) {
  static uint64_t since;
  static int pictures, last;
  pictures++;
  if (now - since >= 1000000000ull) {
    last = now - since < 3000000000ull ? (int)lrint(pictures * 1e9 / (double)(now - since)) : 0;
    since = now, pictures = 0;
  }
  return last;
}

// A box with a line of text, its middle at x and y, in 480ths of the picture's height.
static void notice(float x, float y, float width, float size, const char *text) {
  UiTextStyle style = {.size = size, .bold = 1, .color = UI_RGBA(0xe8, 0xf8, 0xff, 0xff), .outline = UI_RGBA(0x00, 0x20, 0x31, 0xff), .outline_width = 1.2f,
                       .align = UI_ALIGN_CENTER};
  float high = size * 1.6f;
  ui_fill_box(&canvas, x - width / 2, y - high / 2, width, high, 6, UI_RGBA(0x00, 0x10, 0x18, 0xc0), UI_RGBA(0x00, 0x14, 0x1e, 0xc0));
  ui_text(&canvas, x, y, text, &style);
}

const UiCanvas *video_menu_overlay(int width, int height, int *changed) {
  *changed = 0;
  uint64_t now = host_nanoseconds();
  // On a very fine screen the menu is drawn at 1440 lines and stretched: finer takes too long.
  enum { MOST_LINES = 1440 };
  if (height <= 0 || width <= 0) return 0;
  int lines = height > MOST_LINES ? MOST_LINES : height, across = (int)((int64_t)width * lines / height);
  pthread_mutex_lock(&lock);
  atomic_store(&area_width, width);
  follow_window(height, now);
  static int counted = -1;
  static float opacity_drawn;
  static unsigned serial_drawn;
  float opacity = 0;
  unsigned serial = 0;
  const UiCanvas *menu = options_menu_picture(across, lines, &opacity, &serial);
  static unsigned select_drawn;
  static int select_before;
  unsigned select_serial = 0;
  int select = !menu && save_select_wanted(now, &select_serial) ? 1 : !menu && map_screens_wanted(now, &select_serial) ? 2 : !menu && pause_menu_wanted(now, &select_serial) ? 3 : !menu && gallery_screen_wanted(now, &select_serial) ? 4 : !menu && title_menu_wanted(now, &select_serial) ? 5 : !menu && loading_screen_wanted(now, &select_serial) ? 6 : 0;
  int rate = pictures_a_second(now), count = settings.counter && rate ? rate : -1;
  int dirty = count != counted || opacity != opacity_drawn || (menu && serial != serial_drawn) || across != canvas.width || lines != canvas.height ||
              select != select_before || (select && select_serial != select_drawn);
  select_before = select, select_drawn = select_serial;
  // A save state's notice (savestate.c), shown for a moment.
  const char *said = savestate_notice(now);
  static char drew_said[96];
  if (strcmp(said ? said : "", drew_said)) snprintf(drew_said, sizeof drew_said, "%s", said ? said : ""), dirty = 1;
  if (dirty) {
    counted = count, opacity_drawn = opacity, serial_drawn = serial;
    ui_canvas_size(&canvas, across, lines);
    canvas.scale = (float)lines / 480;
    if (menu && canvas.pixels) {
      size_t bytes = (size_t)across * lines * 4;
      if (opacity >= 1) memcpy(canvas.pixels, menu->pixels, bytes);
      else for (size_t i = 0, part = (size_t)(opacity * 256); i < bytes; i++) canvas.pixels[i] = (uint8_t)(menu->pixels[i] * part >> 8);
    }
    if (select && canvas.pixels) (select == 1 ? save_select_draw : select == 2 ? map_screens_draw : select == 3 ? pause_menu_draw : select == 4 ? gallery_screen_draw : select == 5 ? title_menu_draw : loading_screen_draw)(&canvas, now);
    float right = 480 * (float)across / (float)lines;
    if (count >= 0) {
      char number[24];
      snprintf(number, sizeof number, "%d FPS", count);
      notice(right - 42, 18, 66, 13, number);
    }
    if (said) notice(right / 2, 453, 320, 14, drew_said);
    *changed = 1;
  }
  pthread_mutex_unlock(&lock);
  return menu || select || count >= 0 || said ? &canvas : 0;
}
