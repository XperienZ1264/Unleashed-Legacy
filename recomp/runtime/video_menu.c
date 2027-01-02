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
#include "texture_pack.h"
#include "timeline.h"
#include "video_menu.h"
#include "window_options.h"

pthread_mutex_t options_lock = PTHREAD_MUTEX_INITIALIZER;
OptionsState options_state = {.frame_rate = 30, .volume = 10, .music = 10, .effects = 10, .vsync = 1, .scale_denominator = 1, .icons = PAD_ICONS_XBOX,
                              .battle_music = 1, .blur = 1, .films = 1, .brightness = 10, .contrast = 10, .saturation = 10};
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

// The ready-made graphics: everything that sets how the game looks, put into effect together.
static const char *const preset_names[PRESETS] = {"personalizado", "wii", "ultra"};
enum { LOOKS = sizeof(OptionsLooks) / sizeof(int) };

static OptionsLooks looks_now(void) {
  return (OptionsLooks){.frame_rate = settings.frame_rate, .scale_numerator = settings.scale_numerator ? settings.scale_numerator : gx_scale_numerator, .scale_denominator = settings.scale_numerator ? settings.scale_denominator : gx_scale_denominator, .scale_percent = settings.scale_percent,
                        .format = settings.format, .smooth = settings.smooth, .sharpness = settings.sharpness, .brightness = settings.brightness,
                        .contrast = settings.contrast, .saturation = settings.saturation, .lines = settings.lines, .textures = settings.textures,
                        .samples = settings.samples, .samples_alpha = settings.samples_alpha, .light = settings.light, .shadows = settings.shadows,
                        .blur = settings.blur, .films = settings.films};
}

static void looks_apply(const OptionsLooks *looks) {
  int scaled = looks->scale_numerator && looks->scale_numerator * (settings.scale_denominator ? settings.scale_denominator : 1) != settings.scale_numerator * looks->scale_denominator;
  if (looks->scale_numerator) settings.scale_numerator = looks->scale_numerator, settings.scale_denominator = looks->scale_denominator;
  settings.frame_rate = looks->frame_rate; settings.scale_percent = looks->scale_percent; settings.format = looks->format; settings.smooth = looks->smooth;
  settings.sharpness = looks->sharpness; settings.brightness = looks->brightness; settings.contrast = looks->contrast; settings.saturation = looks->saturation;
  settings.lines = looks->lines; settings.textures = looks->textures; settings.samples = looks->samples; settings.samples_alpha = looks->samples_alpha;
  settings.light = looks->light; settings.shadows = looks->shadows; settings.blur = looks->blur; settings.films = looks->films;
  if (scaled) options_scale_changed();
  options_frame_rate_changed();
  gx_copy_shadow_size(options_shadow_size(settings.shadows));
  gx_samples_wanted = 1 << settings.samples, gx_samples_alpha = settings.samples_alpha, gx_light_bicubic = settings.light, gx_film_improved = settings.films;
}

// The values as the file has them, held within what each can be.
static int looks_read(const char *text, OptionsLooks *looks) {
  static const int least[LOOKS] = {OPTIONS_LEAST_FPS, 0, 1, 0, 0, 0, 0, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  static const int most[LOOKS] = {OPTIONS_MOST_FPS, 64, 16, 400, VIDEO_FORMATS - 1, 1, 10, 15, 15, 20, 10, MOST_TEXTURES, 3, 1, 1, MOST_SHADOWS, 1, 1};
  int values[LOOKS];
  for (int i = 0; i < LOOKS; i++) {
    char *end;
    long value = strtol(text, &end, 10);
    if (end == text) return 0;
    values[i] = value < least[i] ? least[i] : value > most[i] ? most[i] : (int)value, text = end;
  }
  memcpy(looks, values, sizeof values);
  // A picture smaller than the Wii's or over five times it isn't one the menu can give.
  if (looks->scale_numerator && (looks->scale_numerator < looks->scale_denominator || looks->scale_numerator > 5 * looks->scale_denominator)) looks->scale_numerator = 0;
  return 1;
}

void options_preset_set(int preset) {
  if (preset == settings.preset) return;
  if (settings.preset == PRESET_CUSTOM) settings.own = looks_now();
  OptionsLooks looks = settings.own;
  if (preset == PRESET_WII) {
    looks = (OptionsLooks){.frame_rate = 30, .scale_numerator = 1, .scale_denominator = 1, .format = VIDEO_FORMAT_ORIGINAL, .brightness = 10, .contrast = 10, .saturation = 10};
  } else if (preset == PRESET_ULTRA) {  // The shape, colors and sharpness are taste rather than quality: they stay the player's.
    looks.frame_rate = OPTIONS_MOST_FPS, looks.lines = 0, looks.textures = MOST_TEXTURES, looks.shadows = MOST_SHADOWS;
    looks.smooth = looks.samples_alpha = looks.light = looks.blur = looks.films = 1;
    for (looks.samples = 0; looks.samples < 3 && 2 << looks.samples <= gx_samples_most;) looks.samples++;  // The most the card can do.
    // The finest step of the scale's own that this window can have.
    int height = video_settings_drawn_height(), quarters = 4 * 5;
    looks.scale_percent = 200;
    while (height && !video_settings_scale_for(looks.scale_percent, height, &quarters) && looks.scale_percent > 50) looks.scale_percent -= 25;
    looks.scale_numerator = quarters, looks.scale_denominator = 4;
  }
  settings.preset = preset;
  looks_apply(&looks);
  fprintf(stderr, "options: graphics as %s\n", preset_names[preset]);
}

void video_settings_load(void) {
  // What the launcher asked for is the start; the file, written from the menu, comes after.
  settings.fullscreen = env_flag("WII_RECOMP_FULLSCREEN", 1);  // Full screen with no border unless asked otherwise.
  const char *fps = getenv("WII_RECOMP_EXPERIMENT_FPS");
  settings.frame_rate = fps && atoi(fps) == 60 ? 60 : 30;
  const char *present = getenv("WII_RECOMP_PRESENT");
  settings.vsync = !(present && (!strcmp(present, "immediate") || !strcmp(present, "mailbox")));
  FILE *file = fopen(settings_path(), "r");
  if (file) {
    static char line[TEXTURE_PACKS_ROOM + 64];
    int own_read = 0;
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
      else if (sscanf(line, "musica_de_combate = %d", &value) == 1) settings.battle_music = value != 0;
      else if (sscanf(line, "qte_de_ps2 = %d", &value) == 1) settings.quick_ps2 = value != 0;
      else if (sscanf(line, "cinematicas_mejoradas = %d", &value) == 1) settings.films = value != 0;
      else if (!strncmp(line, "pack_de_texturas = ", 19)) snprintf(settings.pack, sizeof settings.pack, "%.*s", (int)strcspn(line + 19, "\r\n"), line + 19);
      else if (sscanf(line, "pack_de_texturas_activo = %d", &value) == 1) settings.pack_on = value != 0;
      else if (!strncmp(line, "selector_partidas = ", 20)) save_select_original = !strncmp(line + 20, "original", 8);
      else if (sscanf(line, "werehog_moderno = %d", &value) == 1) settings.werehog = value ? WEREHOG_MODERN : WEREHOG_ORIGINAL;
      else if (sscanf(line, "werehog_360test = %d", &value) == 1) werehog_360test = value != 0;
      else if (!strncmp(line, "graficos_predeterminados = ", 27)) {
        for (int i = 0; i < PRESETS; i++) if (!strncmp(line + 27, preset_names[i], strlen(preset_names[i]))) settings.preset = i;
      } else if (!strncmp(line, "graficos_personalizados = ", 26)) own_read = looks_read(line + 26, &settings.own);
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
    if (!own_read) settings.preset = PRESET_CUSTOM;  // Without the player's own there would be nothing to go back to.
    fprintf(stderr, "video menu: settings from %s\n", settings_path());
  }
  options_pack_changed();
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
  fprintf(file, "auriculares_envolvente = %d\nqte_de_ps2 = %d\nmusica_de_combate = %d\n", settings.headphones, settings.quick_ps2, settings.battle_music);
  fprintf(file, "selector_partidas = %s\n", save_select_original ? "original" : "nuevo");
  if (*settings.pack) fprintf(file, "pack_de_texturas = %s\npack_de_texturas_activo = %d\n", settings.pack, settings.pack_on);
  if (werehog_360test) fprintf(file, "werehog_360test = 1\n");
  if (settings.scale_percent) fprintf(file, "escala_de_resolucion = %d\n", settings.scale_percent);
  if (settings.monitor) fprintf(file, "pantalla = %d\n", settings.monitor);
  if (settings.window_height) fprintf(file, "alto_de_ventana = %d\n", settings.window_height);
  if (settings.full_height) fprintf(file, "alto_en_pantalla_completa = %d\n", settings.full_height);
  fprintf(file, "graficos_predeterminados = %s\n", preset_names[settings.preset]);
  if (settings.preset != PRESET_CUSTOM) {
    int values[LOOKS];
    memcpy(values, &settings.own, sizeof values);
    fprintf(file, "graficos_personalizados =");
    for (int i = 0; i < LOOKS; i++) fprintf(file, " %d", values[i]);
    fprintf(file, "\n");
  }
  key_map_write(file);
  fclose(file);
}

// While it's off the pack stays in memory, if it was there, so its key brings it back at once.
void options_pack_changed(void) {
  if (settings.pack_on && *settings.pack) texture_pack_choose(settings.pack);
  texture_pack_show(settings.pack_on);
}

// What the pack's key did, said for a moment in the game's language.
static char pack_says[96];
static uint64_t pack_said_at;

void video_settings_pack_toggle(void) {
  static const char *const on[] = {"テクスチャパック：オン", "Texture pack: on", "Pack de textures : activé", "Texturpaket: an", "Pacchetto di texture: attivo", "Pack de texturas: activado"};
  static const char *const off[] = {"テクスチャパック：オフ", "Texture pack: off", "Pack de textures : désactivé", "Texturpaket: aus", "Pacchetto di texture: disattivo", "Pack de texturas: desactivado"};
  static const char *const none[] = {"ビデオ設定でテクスチャパックを選んでください", "Choose a texture pack in the video options", "Choisissez un pack de textures dans les options vidéo", "Wähle ein Texturpaket in den Videooptionen", "Scegli un pacchetto di texture nelle opzioni video", "Elige un pack de texturas en las opciones de video"};
  pthread_mutex_lock(&lock);
  const int language = options_menu_language(), chosen = *settings.pack != 0;
  if (chosen) settings.pack_on = !settings.pack_on, options_pack_changed(), options_save();
  snprintf(pack_says, sizeof pack_says, "%s", (!chosen ? none : settings.pack_on ? on : off)[language]);
  pack_said_at = host_nanoseconds();
  pthread_mutex_unlock(&lock);
}

static const char *pack_notice(uint64_t now) {
  enum { SAID_MS = 2200 };
  return pack_said_at && now - pack_said_at < SAID_MS * 1000000ull ? pack_says : 0;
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
// How many lines the port's own menus and letters are drawn with: as many as the game's picture,
// so a lower resolution makes them lighter as well. Under 480 their small words can't be read.
int video_settings_menu_lines(void) {
  enum { LINES = 456, LEAST = 480 };
  int height = video_settings_area_height();
  int lines = (settings.scale_numerator ? LINES * settings.scale_numerator / settings.scale_denominator : LINES * gx_scale_numerator / gx_scale_denominator);
  if (lines < LEAST) lines = LEAST;
  // The scale goes by quarters: one short of the window by less than that is meant to fill it.
  return !height || lines + LINES / 4 >= height ? height : lines;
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
  UiTextStyle style = {.size = size, .bold = 1, .japanese = (uint8_t)*text >= 0xe3, .color = UI_RGBA(0xe8, 0xf8, 0xff, 0xff), .outline = UI_RGBA(0x00, 0x20, 0x31, 0xff), .outline_width = 1.2f,
                       .align = UI_ALIGN_CENTER};
  float high = size * 1.6f;
  ui_fill_box(&canvas, x - width / 2, y - high / 2, width, high, 6, UI_RGBA(0x00, 0x10, 0x18, 0xc0), UI_RGBA(0x00, 0x14, 0x1e, 0xc0));
  ui_text(&canvas, x, y, text, &style);
}

// The loading screen always moves, and painting it takes most of a frame's time on a large window.
// So another thread paints the next one while the game draws, and it is shown a frame later: as
// it fades out the stage's first frames, the heaviest, are being drawn behind it.
static struct {
  pthread_mutex_t lock;
  pthread_cond_t turn;
  UiCanvas canvas;
  int width, height, started, busy, ready;
  int used, first;  // Since it was last over, and its first picture is being painted.
  uint64_t now;
} loading = {.lock = PTHREAD_MUTEX_INITIALIZER, .turn = PTHREAD_COND_INITIALIZER};

static void *paint_loading(void *unused) {
  (void)unused;
  pthread_mutex_lock(&loading.lock);
  for (;;) {
    while (!loading.busy) pthread_cond_wait(&loading.turn, &loading.lock);
    pthread_mutex_unlock(&loading.lock);
    ui_canvas_size(&loading.canvas, loading.width, loading.height);
    loading.canvas.scale = (float)loading.height / 480;
    if (loading.canvas.pixels) loading_screen_draw(&loading.canvas, loading.now);
    pthread_mutex_lock(&loading.lock);
    loading.busy = 0, loading.ready = loading.canvas.pixels != 0;
    pthread_cond_broadcast(&loading.turn);
  }
  return 0;
}

// Until it's done, what the screen keeps (loading_screen.c) is the other thread's.
static void loading_wait(void) {
  if (!loading.started) return;
  pthread_mutex_lock(&loading.lock);
  while (loading.busy) pthread_cond_wait(&loading.turn, &loading.lock);
  pthread_mutex_unlock(&loading.lock);
}

// Its first picture takes several frames, as everything on it is drawn anew. It comes in from
// nothing, so until then there's nothing of it to see and the game goes on.
static int loading_wanted(uint64_t now, unsigned *serial) {
  if (loading.first) {
    pthread_mutex_lock(&loading.lock);
    const int busy = loading.busy;
    pthread_mutex_unlock(&loading.lock);
    if (busy) return *serial = 0, 1;
    loading.first = 0;
  }
  loading_wait();
  return loading_screen_wanted(now, serial);
}

// Onto the overlay's canvas, already at its size, and the next one begun.
static void loading_show(uint64_t now) {
  pthread_t thread;
  if (!loading.started) loading.started = !pthread_create(&thread, 0, paint_loading, 0);
  if (loading.first) return;
  if (loading.ready && loading.canvas.width == canvas.width && loading.canvas.height == canvas.height) {
    UiCanvas painted = loading.canvas;
    loading.canvas = canvas, canvas = painted;
  } else if (loading.used || !loading.started) {
    loading_screen_draw(&canvas, now);
  } else {
    loading.first = 1;
  }
  loading.ready = 0;
  if (!loading.started) return;
  loading.used = 1;
  pthread_mutex_lock(&loading.lock);
  loading.width = canvas.width, loading.height = canvas.height, loading.now = now, loading.busy = 1;
  pthread_cond_broadcast(&loading.turn);
  pthread_mutex_unlock(&loading.lock);
}

static void loading_over(void) {
  loading_wait();
  loading.ready = loading.used = loading.first = 0;
  free(loading.canvas.pixels);
  loading.canvas = (UiCanvas){0};
}

const UiCanvas *video_menu_overlay(int width, int height, int *changed) {
  *changed = 0;
  uint64_t now = host_nanoseconds();
  // On a very fine screen the menu is drawn at 1440 lines and stretched: finer takes too long.
  enum { MOST_LINES = 1440 };
  if (height <= 0 || width <= 0) return 0;
  pthread_mutex_lock(&lock);
  atomic_store(&area_width, width);
  follow_window(height, now);
  int lines = video_settings_menu_lines();
  if (lines > MOST_LINES) lines = MOST_LINES;
  int across = (int)((int64_t)width * lines / height);
  static int counted = -1;
  static float opacity_drawn;
  static unsigned serial_drawn;
  float opacity = 0;
  unsigned serial = 0;
  const UiCanvas *menu = options_menu_picture(across, lines, &opacity, &serial);
  if (menu) across = menu->width, lines = menu->height;  // At the size before, until it is drawn at the new one.
  static unsigned select_drawn;
  static int select_before;
  unsigned select_serial = 0;
  int select = !menu && save_select_wanted(now, &select_serial) ? 1 : !menu && map_screens_wanted(now, &select_serial) ? 2 : !menu && pause_menu_wanted(now, &select_serial) ? 3 : !menu && gallery_screen_wanted(now, &select_serial) ? 4 : !menu && title_menu_wanted(now, &select_serial) ? 5 : !menu && loading_wanted(now, &select_serial) ? 6 : 0;
  int rate = pictures_a_second(now), count = settings.counter && rate ? rate : -1;
  int dirty = count != counted || opacity != opacity_drawn || (menu && serial != serial_drawn) || across != canvas.width || lines != canvas.height ||
              select != select_before || (select && select_serial != select_drawn);
  select_before = select, select_drawn = select_serial;
  if (select != 6 && loading.used) loading_over();
  // A save state's notice (savestate.c), shown for a moment.
  const char *said = pack_notice(now);
  if (!said) said = savestate_notice(now);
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
    if (select == 6 && canvas.pixels) loading_show(now);
    else if (select && canvas.pixels) (select == 1 ? save_select_draw : select == 2 ? map_screens_draw : select == 3 ? pause_menu_draw : select == 4 ? gallery_screen_draw : title_menu_draw)(&canvas, now);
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
