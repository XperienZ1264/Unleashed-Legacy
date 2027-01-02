// The keyboard and mouse as Sonic Unleashed's controls (key_map.h).
#include <GLFW/glfw3.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "controllers.h"
#include "cutscene_menu.h"
#include "input.h"
#include "key_map.h"
#include "mouse_pointer.h"
#include "pad_icons.h"
#include "pad_ps2.h"
#include "video_menu.h"

enum { STICK_NONE, STICK_UP, STICK_DOWN, STICK_LEFT, STICK_RIGHT, STICKS };
#define MOUSE_LEFT (KEY_MAP_MOUSE + GLFW_MOUSE_BUTTON_LEFT)
#define MOUSE_RIGHT (KEY_MAP_MOUSE + GLFW_MOUSE_BUTTON_RIGHT)

// What each action is on the Classic Controller (pad_ps2.c has how its buttons were found),
// its name in the settings' file, and its usual key for each character, 0 where it has none.
static const struct { const char *name; uint32_t button; int stick, usual[KEY_MAP_CHARACTERS]; } actions[ACTIONS] = {
  [ACTION_JUMP] = {"saltar", BUTTON_B, 0, {GLFW_KEY_SPACE, GLFW_KEY_SPACE}},
  [ACTION_BOOST] = {"turbo", BUTTON_ONE, 0, {GLFW_KEY_LEFT_SHIFT, 0}},
  [ACTION_CROUCH] = {"agacharse", BUTTON_TWO, 0, {GLFW_KEY_LEFT_CONTROL, 0}},
  [ACTION_STEP_LEFT] = {"paso_izquierda", BUTTON_CLASSIC_L, 0, {GLFW_KEY_Q, 0}},
  [ACTION_STEP_RIGHT] = {"paso_derecha", BUTTON_CLASSIC_R, 0, {GLFW_KEY_E, 0}},
  [ACTION_HIT_LEFT] = {"golpe_izquierdo", BUTTON_TWO, 0, {0, MOUSE_LEFT}},
  [ACTION_HIT_RIGHT] = {"golpe_derecho", BUTTON_ONE, 0, {0, MOUSE_RIGHT}},
  [ACTION_HIT_BOTH] = {"golpe_doble", BUTTON_A, 0, {0, GLFW_KEY_F}},
  [ACTION_BLOCK] = {"bloquear", BUTTON_CLASSIC_L, 0, {0, GLFW_KEY_LEFT_SHIFT}},
  [ACTION_GRAB] = {"agarrar", BUTTON_CLASSIC_R, 0, {0, GLFW_KEY_E}},
  [ACTION_UNLEASH] = {"modo_unleashed", BUTTON_CLASSIC_ZL, 0, {0, GLFW_KEY_R}},
  [ACTION_DASH] = {"carrera_rapida", BUTTON_WEREHOG_DASH, 0, {0, GLFW_KEY_LEFT_CONTROL}},
  [ACTION_USE] = {"accion", BUTTON_A, 0, {GLFW_KEY_F, 0}},
  [ACTION_FORWARD] = {"adelante", 0, STICK_UP, {GLFW_KEY_W, GLFW_KEY_W}},
  [ACTION_BACK] = {"atras", 0, STICK_DOWN, {GLFW_KEY_S, GLFW_KEY_S}},
  [ACTION_LEFT] = {"izquierda", 0, STICK_LEFT, {GLFW_KEY_A, GLFW_KEY_A}},
  [ACTION_RIGHT] = {"derecha", 0, STICK_RIGHT, {GLFW_KEY_D, GLFW_KEY_D}},
  [ACTION_PAUSE] = {"pausa", BUTTON_PLUS, 0, {GLFW_KEY_ESCAPE, GLFW_KEY_ESCAPE}},
  // The menus', which quick-time events between townspeople also ask for (a, b, x and y).
  [ACTION_ACCEPT] = {"aceptar", BUTTON_A, 0, {0, 0, GLFW_KEY_ENTER}},
  [ACTION_GO_BACK] = {"volver", BUTTON_B, 0, {0, 0, GLFW_KEY_ESCAPE}},
  [ACTION_MENU_UP] = {"arriba", BUTTON_UP, STICK_UP, {0, 0, GLFW_KEY_UP}},
  [ACTION_MENU_DOWN] = {"abajo", BUTTON_DOWN, STICK_DOWN, {0, 0, GLFW_KEY_DOWN}},
  [ACTION_MENU_LEFT] = {"izquierda", BUTTON_LEFT, STICK_LEFT, {0, 0, GLFW_KEY_LEFT}},
  [ACTION_MENU_RIGHT] = {"derecha", BUTTON_RIGHT, STICK_RIGHT, {0, 0, GLFW_KEY_RIGHT}},
  [ACTION_PREVIOUS] = {"anterior", BUTTON_CLASSIC_L, 0, {0, 0, GLFW_KEY_X}},
  [ACTION_NEXT] = {"siguiente", BUTTON_CLASSIC_R, 0, {0, 0, GLFW_KEY_C}},
  [ACTION_START] = {"inicio", BUTTON_PLUS, 0, {0, 0, GLFW_KEY_EQUAL}},
  [ACTION_SELECT] = {"select", BUTTON_MINUS, 0, {0, 0, GLFW_KEY_MINUS}},
  [ACTION_EXTRA_ONE] = {"extra_1", BUTTON_ONE, 0, {0, 0, GLFW_KEY_1}},
  [ACTION_EXTRA_TWO] = {"extra_2", BUTTON_TWO, 0, {0, 0, GLFW_KEY_2}},
  // The console's own, which presses nothing: the texture pack on or off. It's the same key everywhere.
#ifndef __ANDROID__
  [ACTION_PACK] = {"pack_de_texturas", 0, 0, {GLFW_KEY_F9, GLFW_KEY_F9, GLFW_KEY_F9}},
#endif
};
static const char *const characters[KEY_MAP_CHARACTERS] = {"sonic", "werehog", "menus"};

// controllers.ini's controls that are the Classic Controller's.
static const struct { KeyControl control; uint32_t button; int stick; } controls[] = {
  {KEY_UP, BUTTON_UP, STICK_UP}, {KEY_DOWN, BUTTON_DOWN, STICK_DOWN}, {KEY_LEFT, BUTTON_LEFT, STICK_LEFT}, {KEY_RIGHT, BUTTON_RIGHT, STICK_RIGHT},
  {KEY_A, BUTTON_A}, {KEY_B, BUTTON_B},
  {KEY_ONE, BUTTON_ONE}, {KEY_TWO, BUTTON_TWO}, {KEY_PLUS, BUTTON_PLUS}, {KEY_MINUS, BUTTON_MINUS}, {KEY_L, BUTTON_CLASSIC_L}, {KEY_R, BUTTON_CLASSIC_R},
  {KEY_ZL, BUTTON_CLASSIC_ZL}, {KEY_ZR, BUTTON_CLASSIC_ZR},
  {KEY_STICK_UP, 0, STICK_UP}, {KEY_STICK_DOWN, 0, STICK_DOWN}, {KEY_STICK_LEFT, 0, STICK_LEFT}, {KEY_STICK_RIGHT, 0, STICK_RIGHT},
};
// And in menus, the keys a player at a keyboard tries first.
static const struct { int code; uint32_t button; int stick; } menu_keys[] = {
  {GLFW_KEY_W, BUTTON_UP, STICK_UP}, {GLFW_KEY_S, BUTTON_DOWN, STICK_DOWN}, {GLFW_KEY_A, BUTTON_LEFT, STICK_LEFT}, {GLFW_KEY_D, BUTTON_RIGHT, STICK_RIGHT},
  {GLFW_KEY_SPACE, BUTTON_A}, {GLFW_KEY_ESCAPE, BUTTON_B}, {GLFW_KEY_KP_ENTER, BUTTON_A},
};
#define COUNT(list) (sizeof(list) / sizeof(list)[0])

enum { HELD_MOST = 16, LISTEN_SECONDS = 6 };
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int bound[KEY_MAP_CHARACTERS][ACTIONS];
static pthread_once_t once = PTHREAD_ONCE_INIT;
// The keys down now, with whose list it was in when each was pressed and the
// buttons it pressed first. Held on into another place, a key keeps moving but presses no
// other button: Space, having accepted a hint, would jump. A key `spent` does nothing at all.
static struct { int code, spent, began, fresh; uint32_t first; } held[HELD_MOST];
static int held_count, taken;  // `taken`: the key an action was just given, until it is let go.
static uint32_t pressing;
static struct { int on, character; KeyAction action; double until; } listen;
static _Atomic uint32_t serial = 1;

static double now_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}

static void set_usual(void) {
  for (int c = 0; c < KEY_MAP_CHARACTERS; c++) for (int a = 0; a < ACTIONS; a++) bound[c][a] = actions[a].usual[c];
}

int key_map_wanted(void) {
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_KEY_MAP") && !strcmp(getenv("WII_RECOMP_KEY_MAP"), "0");
  return !off && pad_ps2_wanted() && input_attachment(0) == ATTACHMENT_CLASSIC;
}

static int character_at(int place) {
  return place == PAD_PS2_SONIC ? KEY_MAP_SONIC : place == PAD_PS2_WEREHOG ? KEY_MAP_WEREHOG : KEY_MAP_MENUS;
}

// Called with the lock held: works out what the keys down now press, and presses it.
static void press(int place) {
  int character = character_at(place);
  uint32_t buttons = 0;
  int sticks[STICKS] = {0};
  for (int i = 0; i < held_count; i++) {
    int code = held[i].code, known = 0;
    if (held[i].spent) continue;
    uint32_t button = 0;
    for (int a = 0; a < ACTIONS; a++) {
      if (!actions[a].usual[character] || bound[character][a] != code) continue;
      known = 1, sticks[actions[a].stick] = 1;
      // A cutscene's menu opens and closes with Start.
      button |= a == ACTION_GO_BACK && cutscene_menu_playing() ? BUTTON_PLUS : actions[a].button;
    }
    KeyControl works[KEY_CONTROLS];
    int count = known ? 0 : controllers_controls_for(code, works, KEY_CONTROLS);
    for (int w = 0; w < count; w++) {
      for (size_t c = 0; c < COUNT(controls); c++) {
        if (controls[c].control != works[w]) continue;
        // In a stage only the directions are left to a key no action has: the arrows move too.
        if (character != KEY_MAP_MENUS && !(controls[c].button & (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT))) continue;
        button |= controls[c].button, sticks[controls[c].stick] = 1;
      }
    }
    if (character == KEY_MAP_MENUS) {
      for (size_t k = 0; k < COUNT(menu_keys) && !known; k++) {
        if (menu_keys[k].code != code) continue;
        sticks[menu_keys[k].stick] = 1;
        button |= code == GLFW_KEY_ESCAPE && cutscene_menu_playing() ? BUTTON_PLUS : menu_keys[k].button;
      }
      // The start dash, in the count before a stage, is the boost's.
      if (pad_ps2_countdown() && code == bound[KEY_MAP_SONIC][ACTION_BOOST]) button = BUTTON_ONE;
    }
    if (held[i].fresh) held[i].fresh = 0, held[i].began = character, held[i].first = button;
    buttons |= held[i].began == character ? button : button & held[i].first;
  }
  if (pressing & ~buttons) input_hold(0, pressing & ~buttons, 0);
  if (buttons & ~pressing) input_hold(0, buttons & ~pressing, 1);
  pressing = buttons;
  // The left stick alone: the game moves its camera by itself and has no use for the right one.
  float tilt[4] = {(float)(sticks[STICK_RIGHT] - sticks[STICK_LEFT]), (float)(sticks[STICK_UP] - sticks[STICK_DOWN])};
  if (tilt[0] && tilt[1]) tilt[0] *= 0.75f, tilt[1] *= 0.75f;  // A stick's corner.
  input_key_sticks(0, tilt);
}

static void bind_one(int character, KeyAction action, int code) {
  for (int a = 0; a < ACTIONS; a++) if (a != (int)action && actions[a].usual[character] && bound[character][a] == code) bound[character][a] = bound[character][action];
  bound[character][action] = code;
}
static void bind_locked(int character, KeyAction action, int code) {
  bind_one(character, action, code);
  // The pack's is the same for all, and never the menus' pointer's.
  int pack = bound[character][ACTION_PACK];
  if (pack == MOUSE_LEFT || pack == MOUSE_RIGHT) {
    pack = code == GLFW_KEY_F9 ? GLFW_KEY_F10 : GLFW_KEY_F9;
    for (int c = 0; c < KEY_MAP_CHARACTERS; c++) bound[c][ACTION_PACK] = 0;
  }
  for (int c = 0; c < KEY_MAP_CHARACTERS; c++) if (bound[c][ACTION_PACK] != pack) bind_one(c, ACTION_PACK, pack);
  atomic_fetch_add(&serial, 1);
}

// Keys that can't be an action's: those the window answers to itself (window.c: save states
// and the full screen), and those with which Windows takes the player out of the game.
static int window_key(int code) {
  return (code >= GLFW_KEY_F5 && code <= GLFW_KEY_F8) || code == GLFW_KEY_F11 || code == GLFW_KEY_PRINT_SCREEN || code == GLFW_KEY_LEFT_SUPER ||
         code == GLFW_KEY_RIGHT_SUPER;
}

int key_map_key(int code, int down) {
  if (code < 0 || code >= KEY_MAP_CODES || window_key(code) || !key_map_wanted()) return 0;
  // Any key answers the warning of a controller gone, but Alt, which leaves the game.
  if (down && !input_connected(0) && code != GLFW_KEY_LEFT_ALT && code != GLFW_KEY_RIGHT_ALT) pad_icons_keys_used(1);
  pthread_once(&once, set_usual);
  int place = pad_ps2_look(), took = 0;
  pthread_mutex_lock(&lock);
  int at = 0;
  while (at < held_count && held[at].code != code) at++;
  if (listen.on && down) {
    if ((listen.character == KEY_MAP_MENUS || listen.action == ACTION_PACK) && (code == MOUSE_LEFT || code == MOUSE_RIGHT)) {
      // They are the menus' pointer's: another is waited for.
      pthread_mutex_unlock(&lock);
      return 1;
    }
    bind_locked(listen.character, listen.action, code);
    fprintf(stderr, "key map: %s's %s is key %d\n", characters[listen.character], actions[listen.action].name, code);
    listen.on = 0;
    taken = code;
    pad_icons_keys_used(1);
    pthread_mutex_unlock(&lock);
    return 1;
  }
  if (taken == code) {
    if (!down) taken = 0;
    pthread_mutex_unlock(&lock);
    return 1;
  }
  if (down && at == held_count && code == bound[character_at(place)][ACTION_PACK]) {
    pthread_mutex_unlock(&lock);  // First, as the options hold theirs while they ask for the keys.
    video_settings_pack_toggle();
    return 1;
  }
  if (!down && at < held_count) {
    held[at] = held[--held_count];
    took = 1;
  } else if (down && at == held_count && held_count < HELD_MOST) {
    // The mouse is the menus' pointer when it isn't playing (mouse_pointer.c).
    took = code < KEY_MAP_MOUSE || character_at(place) != KEY_MAP_MENUS;
    for (int a = 0; a < ACTIONS && !took; a++) took = actions[a].usual[KEY_MAP_MENUS] && bound[KEY_MAP_MENUS][a] == code;
    if (took) {
      held[held_count].code = code, held[held_count].spent = 0, held[held_count].fresh = 1;
      held_count++;
      // Not Alt, which a player leaves the game with.
      if (code != GLFW_KEY_LEFT_ALT && code != GLFW_KEY_RIGHT_ALT) pad_icons_keys_used(1);
    }
  }
  uint32_t before = pressing;
  if (took) press(place);
  int acted = (pressing & ~before) != 0;
  pthread_mutex_unlock(&lock);
  if (acted && code < KEY_MAP_MOUSE) mouse_pointer_other_used();
  return took && code >= KEY_MAP_MOUSE;
}

void key_map_release_all(void) {
  pthread_mutex_lock(&lock);
  held_count = taken = 0;
  if (key_map_wanted()) press(pad_ps2_place());
  pthread_mutex_unlock(&lock);
}

void key_map_poll(void) {
  if (!held_count || !key_map_wanted()) return;
  int place = pad_ps2_look();
  pthread_mutex_lock(&lock);
  press(place);
  pthread_mutex_unlock(&lock);
}

double key_map_wait(void) { return held_count ? 0.008 : 1; }

int key_map_command(const char *line) {
  char what[8], name[32];
  if (sscanf(line, "key %7s %31s", what, name) != 2 || (strcmp(what, "hold") && strcmp(what, "release"))) return 0;
  int code = controllers_key_named(name);
  if (!strncmp(name, "mouse", 5)) code = KEY_MAP_MOUSE + atoi(name + 5);
  if (code < 0) fprintf(stderr, "control: %s isn't a key\n", name);
  else key_map_key(code, !strcmp(what, "hold"));
  return 1;
}

int key_map_actions(int character, KeyAction out[ACTIONS]) {
  int count = 0;
  for (int a = 0; a < ACTIONS; a++) if (actions[a].usual[character] && (a != ACTION_DASH || pad_ps2_werehog_modern())) out[count++] = (KeyAction)a;
  return count;
}

int key_map_bound(int character, KeyAction action) {
  pthread_once(&once, set_usual);
  pthread_mutex_lock(&lock);
  int code = bound[character][action];
  pthread_mutex_unlock(&lock);
  return code;
}

void key_map_bind(int character, KeyAction action, int code) {
  pthread_once(&once, set_usual);
  pthread_mutex_lock(&lock);
  bind_locked(character, action, code);
  pthread_mutex_unlock(&lock);
}

void key_map_defaults(int character) {
  pthread_mutex_lock(&lock);
  for (int a = 0; a < ACTIONS; a++) bound[character][a] = actions[a].usual[character];
  for (int c = 0; c < KEY_MAP_CHARACTERS; c++) bind_one(c, ACTION_PACK, actions[ACTION_PACK].usual[c]);
  atomic_fetch_add(&serial, 1);
  pthread_mutex_unlock(&lock);
}

void key_map_listen(int character, KeyAction action) {
  pthread_mutex_lock(&lock);
  for (int i = 0; i < held_count; i++) held[i].spent = 1;  // The key that asked for this is still down.
  listen.on = 1, listen.character = character, listen.action = action, listen.until = now_seconds() + LISTEN_SECONDS;
  pthread_mutex_unlock(&lock);
}

int key_map_listening(void) {
  pthread_mutex_lock(&lock);
  if (listen.on && now_seconds() > listen.until) listen.on = 0;
  int on = listen.on;
  pthread_mutex_unlock(&lock);
  return on;
}

void key_map_stop_listening(void) {
  pthread_mutex_lock(&lock);
  listen.on = 0;
  pthread_mutex_unlock(&lock);
}

uint32_t key_map_serial(void) { return atomic_load(&serial); }

// The names of keys. Those with a letter or sign on them have the one the player's own
// keyboard has there, learnt from the window system.
static char signs[GLFW_KEY_LAST + 1][8];

void key_map_start(void) {
  // The signs the menus can write.
  static const char known[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,.;-+'[]=\\/<{}|`^#!";
  for (int code = 0; code <= GLFW_KEY_LAST; code++) {
    if (code >= GLFW_KEY_KP_0 || code < GLFW_KEY_SPACE + 1) continue;
    const char *name = glfwGetKeyName(code, 0);
    char sign[8] = {0};
    if (name && strlen(name) < sizeof sign) strcpy(sign, name);
    uint8_t first = (uint8_t)sign[0], second = (uint8_t)sign[1];
    if (first >= 'a' && first <= 'z' && !second) sign[0] = (char)(first - 32);
    else if (first == 0xc3 && (second == 0xb1 || second == 0xa7)) sign[1] = (char)(second - 32);  // n with a tilde, c with a cedilla.
    else if (first == 0xc3 && (second == 0xa4 || second == 0xb6 || second == 0xbc)) sign[1] = (char)(second - 32);  // German's a, o and u.
    // Marks (an acute accent, both signs that open a sentence), and the letters with accents that have a key.
    else if ((first == 0xc2 && (second == 0xb4 || second == 0xbf || second == 0xa1)) ||
             (first == 0xc3 && (second == 0xa0 || second == 0xa8 || second == 0xa9 || second == 0xac || second == 0xb2 || second == 0xb9))) sign[2] = 0;
    // Unnamed, it is what a keyboard of the United States has there. A sign the panel can't
    // write gives way to the key's number, never to another keyboard's sign.
    else if (!first) sign[0] = code < 128 && strchr(known, code) ? (char)code : 0, sign[1] = 0;
    else if (second || !strchr(known, first)) sign[0] = sign[1] = 0;
    pthread_mutex_lock(&lock);
    strcpy(signs[code], sign);
    pthread_mutex_unlock(&lock);
  }
  atomic_fetch_add(&serial, 1);
}

// In the languages' order in video_menu.c: Japanese, English, French, German, Italian, Spanish.
enum { NAMED_LANGUAGES = 6 };
static const struct { int code; const char *names[NAMED_LANGUAGES]; } named[] = {
  {GLFW_KEY_SPACE, {"スペース", "Space", "Espace", "Leertaste", "Spazio", "Espacio"}},
  {GLFW_KEY_LEFT_SHIFT, {"左Shift", "L Shift", "Maj gauche", "Umschalt L", "Maiusc sx", "Shift izq."}},
  {GLFW_KEY_RIGHT_SHIFT, {"右Shift", "R Shift", "Maj droite", "Umschalt R", "Maiusc dx", "Shift der."}},
  {GLFW_KEY_LEFT_CONTROL, {"左Ctrl", "L Ctrl", "Ctrl gauche", "Strg L", "Ctrl sx", "Ctrl izq."}},
  {GLFW_KEY_RIGHT_CONTROL, {"右Ctrl", "R Ctrl", "Ctrl droite", "Strg R", "Ctrl dx", "Ctrl der."}},
  {GLFW_KEY_LEFT_ALT, {"左Alt", "L Alt", "Alt", "Alt", "Alt", "Alt"}},
  {GLFW_KEY_RIGHT_ALT, {"右Alt", "R Alt", "Alt Gr", "Alt Gr", "Alt Gr", "Alt Gr"}},
  {GLFW_KEY_ENTER, {"Enter", "Enter", "Entrée", "Eingabe", "Invio", "Enter"}},
  {GLFW_KEY_ESCAPE, {"Esc", "Esc", "Échap", "Esc", "Esc", "Esc"}},
  {GLFW_KEY_TAB, {"Tab", "Tab", "Tab", "Tab", "Tab", "Tab"}},
  {GLFW_KEY_CAPS_LOCK, {"Caps Lock", "Caps Lock", "Verr. maj", "Feststell", "Bloc Maiusc", "Bloq Mayús"}},
  {GLFW_KEY_BACKSPACE, {"Backspace", "Backspace", "Retour", "Rücktaste", "Backspace", "Retroceso"}},
  {GLFW_KEY_DELETE, {"Delete", "Delete", "Suppr", "Entf", "Canc", "Supr"}},
  {GLFW_KEY_INSERT, {"Insert", "Insert", "Inser", "Einfg", "Ins", "Insert"}},
  {GLFW_KEY_HOME, {"Home", "Home", "Début", "Pos 1", "Home", "Inicio"}},
  {GLFW_KEY_END, {"End", "End", "Fin", "Ende", "Fine", "Fin"}},
  {GLFW_KEY_PAGE_UP, {"Page Up", "Page Up", "Page haut", "Bild auf", "Pag su", "Re Pág"}},
  {GLFW_KEY_PAGE_DOWN, {"Page Down", "Page Down", "Page bas", "Bild ab", "Pag giù", "Av Pág"}},
  {GLFW_KEY_UP, {"上キー", "Up", "Haut", "Hoch", "Su", "Arriba"}},
  {GLFW_KEY_DOWN, {"下キー", "Down", "Bas", "Runter", "Giù", "Abajo"}},
  {GLFW_KEY_LEFT, {"左キー", "Left", "Gauche", "Links", "Sinistra", "Izquierda"}},
  {GLFW_KEY_RIGHT, {"右キー", "Right", "Droite", "Rechts", "Destra", "Derecha"}},
  {GLFW_KEY_SCROLL_LOCK, {"Scroll Lock", "Scroll Lock", "Arrêt défil", "Rollen", "Bloc Scorr", "Bloq Despl"}},
  {GLFW_KEY_NUM_LOCK, {"Num Lock", "Num Lock", "Verr. num", "Num Lock", "Bloc Num", "Bloq Num"}},
  {GLFW_KEY_PAUSE, {"Pause", "Pause", "Pause", "Pause", "Pausa", "Pausa"}},
  {GLFW_KEY_MENU, {"Menu", "Menu", "Menu", "Menü", "Menu", "Menú"}},
  {GLFW_KEY_KP_DECIMAL, {"Num .", "Num .", "Num .", "Num .", "Num .", "Num ."}},
  {GLFW_KEY_KP_DIVIDE, {"Num /", "Num /", "Num /", "Num /", "Num /", "Num /"}},
  {GLFW_KEY_KP_MULTIPLY, {"Num x", "Num x", "Num x", "Num x", "Num x", "Num x"}},
  {GLFW_KEY_KP_SUBTRACT, {"Num -", "Num -", "Num -", "Num -", "Num -", "Num -"}},
  {GLFW_KEY_KP_ADD, {"Num +", "Num +", "Num +", "Num +", "Num +", "Num +"}},
  {GLFW_KEY_KP_EQUAL, {"Num =", "Num =", "Num =", "Num =", "Num =", "Num ="}},
  {GLFW_KEY_KP_ENTER, {"Num Enter", "Num Enter", "Entrée num", "Num Eingabe", "Num Invio", "Num Enter"}},
  {MOUSE_LEFT, {"左クリック", "Left Click", "Clic gauche", "Linksklick", "Clic sinistro", "Clic izq."}},
  {MOUSE_RIGHT, {"右クリック", "Right Click", "Clic droit", "Rechtsklick", "Clic destro", "Clic der."}},
  {KEY_MAP_MOUSE + GLFW_MOUSE_BUTTON_MIDDLE, {"ホイール", "Wheel Click", "Clic molette", "Radklick", "Clic rotella", "Clic rueda"}},
};

void key_map_name(int code, int language, char *out, size_t size) {
  static const char *const others[NAMED_LANGUAGES] = {"キー", "Key", "Touche", "Taste", "Tasto", "Tecla"};
  static const char *const mice[NAMED_LANGUAGES] = {"マウス", "Mouse", "Souris", "Maus", "Mouse", "Ratón"};
  if (language < 0 || language >= NAMED_LANGUAGES) language = 1;
  for (size_t i = 0; i < COUNT(named); i++) if (named[i].code == code) { snprintf(out, size, "%s", named[i].names[language]); return; }
  if (code >= KEY_MAP_MOUSE) snprintf(out, size, "%s %d", mice[language], code - KEY_MAP_MOUSE + 1);
  else if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F25) snprintf(out, size, "F%d", code - GLFW_KEY_F1 + 1);
  else if (code >= GLFW_KEY_KP_0 && code <= GLFW_KEY_KP_9) snprintf(out, size, "Num %d", code - GLFW_KEY_KP_0);
  else {
    pthread_mutex_lock(&lock);
    int sign = code >= 0 && code <= GLFW_KEY_LAST && signs[code][0];
    if (sign) snprintf(out, size, "%s", signs[code]);
    pthread_mutex_unlock(&lock);
    if (!sign) snprintf(out, size, "%s %d", others[language], code);
  }
}

int key_map_for_button(uint32_t button, int place) {
  pthread_once(&once, set_usual);
  int character = place == PAD_PS2_SONIC || place == PAD_PS2_HINT_SONIC ? KEY_MAP_SONIC : place == PAD_PS2_WEREHOG || place == PAD_PS2_HINT_WEREHOG ? KEY_MAP_WEREHOG : KEY_MAP_MENUS;
  int hint = place == PAD_PS2_HINT_SONIC || place == PAD_PS2_HINT_WEREHOG;
  if (hint && button == BUTTON_A) character = KEY_MAP_MENUS;  // A hint is answered with the menus' key, and speaks of play.
  for (int a = 0; a < ACTIONS; a++) if (actions[a].usual[character] && (actions[a].button & button)) return key_map_bound(character, (KeyAction)a);
  for (size_t c = 0; c < COUNT(controls); c++) if (controls[c].button == button) return controllers_key_for(controls[c].control);
  return -1;
}

void key_map_write(FILE *file) {
  pthread_once(&once, set_usual);
  for (int c = 0; c < KEY_MAP_CHARACTERS; c++) {
    for (int a = 0; a < ACTIONS; a++) {
      int code = key_map_bound(c, (KeyAction)a);
      if (code != actions[a].usual[c]) fprintf(file, "tecla_%s_%s = %d\n", characters[c], actions[a].name, code);
    }
  }
}

int key_map_read(const char *line) {
  char name[64];
  int code;
  if (sscanf(line, "tecla_%63[a-z_] = %d", name, &code) != 2) return 0;
  pthread_once(&once, set_usual);
  for (int c = 0; c < KEY_MAP_CHARACTERS; c++) {
    size_t length = strlen(characters[c]);
    if (strncmp(name, characters[c], length) || name[length] != '_') continue;
    for (int a = 0; a < ACTIONS; a++) {
      if (strcmp(name + length + 1, actions[a].name) || !actions[a].usual[c]) continue;
      if (code <= 0 || code >= KEY_MAP_CODES || window_key(code)) break;
      bound[c][a] = code;  // As written, not swapped: the file has them all.
      return 1;
    }
  }
  fprintf(stderr, "key map: a line of the settings isn't understood: %s", line);
  return 1;
}
