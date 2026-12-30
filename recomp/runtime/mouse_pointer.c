// The mouse as the Wii Remote's pointer in Sonic Unleashed's menus (mouse_pointer.h).
//
// The game has a cursor for the Wii Remote, but only loads it, shows it and lets it pick
// things when its controller setting is the remote and Nunchuk (0), and that setting also
// decides the buttons it shows and reads. A Classic Controller (1) is plugged into a remote
// which still points, so the game keeps a place for where to, and only its questions need
// another answer. experiment_mouse_pointer.py puts these calls after the questions that are
// about the cursor, and leaves the ones about buttons and pictures alone. Where the mouse is
// goes straight into that place, so the cursor is exactly on it, without the camera's scale
// and smoothing.
//
// The mouse and the controller take turns. While the mouse is in use the answers are the
// remote's; press anything on the controller, or leave the mouse alone for a while, and they
// go back to the Classic Controller's, with the cursor hidden and the choice where it was.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "controllers.h"
#include "input.h"
#include "key_map.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "map_screens.h"
#include "gallery_screen.h"
#include "pause_menu.h"
#include "save_select.h"
#include "title_menu.h"
#include "pad_icons.h"
#include "pad_ps2.h"

enum { WHEEL_MOST = 2 };  // Notches kept for later: a list stops as soon as the wheel does.
enum { CONTROLLER_REMOTE = 0, CONTROLLER_CLASSIC = 1 };

static const double IDLE_SECONDS = 5;       // The cursor goes after this long with the mouse still.
static const double ASIDE_SECONDS = 0.1;    // See `aside_until`.
static const double CLICK_SECONDS = 0.07;   // The shortest click: two of the game's frames.
static const double DRAWN_SECONDS = 0.25;
static const float WAKE_DISTANCE = 0.006f;  // A nudge smaller than this doesn't bring it back.
static const float WHEEL_DISTANCE = 0.02f;  // The mouse shakes this much as its wheel turns.
static const float ASIDE = 3;               // Off the picture, over nothing.

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
  float x, y;
  float rest_x, rest_y;  // Where the mouse was when the cursor went away.
  double moved_at;
  int known, in_use;
  int other_since;       // The controller has moved the choice since the mouse last picked it.
  double aside_until;    // The game changes the choice when the thing under the cursor changes,
                         // so after the controller has been used the cursor first points at
                         // nothing for a moment, and then what's under it is chosen again.
  struct { int down, held; double pressed_at, held_at; int waiting; } buttons[2];
  struct { float turned; int notches; uint32_t held; double held_at; } wheel;  // Up is positive.
  int wheel_chose;       // The wheel has moved the choice since the mouse last moved.
  float wheel_x, wheel_y;
} mouse;
static _Atomic int in_use_now;
static _Atomic int picks_now;       // In use, and what it is on is what is chosen.
static _Atomic double drawn_at;
static _Atomic double offered_at;    // When a menu over a stage last looked for what its cursor is on.

static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}

static int mouse_player(void) {
  int player = controllers_mouse_player();
  return player >= 0 ? player : 0;  // No player was given the mouse: it's the first one's.
}

int mouse_pointer_wanted(void) {
  static int off = -1;
  if (off < 0) {
    const char *setting = getenv("WII_RECOMP_MOUSE_POINTER");
    off = setting && !strcmp(setting, "0");
  }
  if (off || !pad_ps2_game()) return 0;
  int player = mouse_player();
  return player == 0 && input_attachment(0) == ATTACHMENT_CLASSIC && (controllers_player(0)->pointer & POINTER_MOUSE);
}

// Called with the lock held.
static void wake(double now) {
  if (mouse.in_use) return;
  mouse.in_use = 1;
  if (mouse.other_since) mouse.aside_until = now + ASIDE_SECONDS;
  mouse.other_since = 0;
}

static void rest(void) {
  mouse.in_use = mouse.wheel_chose = 0;
  mouse.rest_x = mouse.x, mouse.rest_y = mouse.y;
}

void mouse_pointer_moved(float x, float y) {
  double now = seconds_now();
  pthread_mutex_lock(&lock);
  mouse.x = x, mouse.y = y;
  if (!mouse.known) mouse.known = 1, mouse.rest_x = x, mouse.rest_y = y;
  if (mouse.in_use || fabsf(x - mouse.rest_x) > WAKE_DISTANCE || fabsf(y - mouse.rest_y) > WAKE_DISTANCE) {
    mouse.moved_at = now;
    wake(now);
  }
  if (mouse.wheel_chose && (fabsf(x - mouse.wheel_x) > WHEEL_DISTANCE || fabsf(y - mouse.wheel_y) > WHEEL_DISTANCE)) {
    mouse.wheel_chose = 0;
    mouse.aside_until = now + ASIDE_SECONDS;
  }
  pthread_mutex_unlock(&lock);
}

void mouse_pointer_left(void) {
  pthread_mutex_lock(&lock);
  if (mouse.in_use) rest();
  pthread_mutex_unlock(&lock);
}

void mouse_pointer_other_used(void) {
  pthread_mutex_lock(&lock);
  mouse.other_since = 1;
  if (mouse.in_use) {
    rest();
    atomic_store(&picks_now, 0);
    atomic_store(&in_use_now, 0);  // At once: the game must not read this press as the remote's.
  }
  pthread_mutex_unlock(&lock);
}

void mouse_pointer_button(int right, int down) {
  double now = seconds_now();
  pthread_mutex_lock(&lock);
  mouse.buttons[right].down = down;
  if (down) {
    mouse.buttons[right].waiting = 1;
    mouse.moved_at = now;
    wake(now);
  }
  pthread_mutex_unlock(&lock);
}

void mouse_pointer_wheel(float notches) {
  if (!notches) return;
  double now = seconds_now();
  pthread_mutex_lock(&lock);
  // A touchpad turns it a little at a time. Turned the other way, what was left is dropped.
  if (mouse.wheel.turned * notches < 0) mouse.wheel.turned = 0;
  if (mouse.wheel.notches * notches < 0) mouse.wheel.notches = 0;
  mouse.wheel.turned += notches;
  int whole = (int)mouse.wheel.turned;
  mouse.wheel.turned -= whole;
  if (whole) {
    mouse.moved_at = now;
    wake(now);
  }
  pthread_mutex_unlock(&lock);
  if (!whole) return;
  if (options_menu_wheel(whole > 0) || !mouse_pointer_wanted()) return;
  pthread_mutex_lock(&lock);
  mouse.wheel.notches += whole;
  if (mouse.wheel.notches > WHEEL_MOST) mouse.wheel.notches = WHEEL_MOST;
  if (mouse.wheel.notches < -WHEEL_MOST) mouse.wheel.notches = -WHEEL_MOST;
  if (!mouse.wheel_chose) mouse.wheel_chose = 1, mouse.wheel_x = mouse.x, mouse.wheel_y = mouse.y;
  pthread_mutex_unlock(&lock);
}

int mouse_pointer_poll(void) {
  if (!mouse_pointer_wanted()) {
    atomic_store(&in_use_now, 0);
    atomic_store(&picks_now, 0);
    return 0;
  }
  double now = seconds_now();
  // Only in menus: never in a stage, its count, or a hint or card over it. A stage's own
  // menus with the clock still (a failed mission's) are told by the game looking at the cursor.
  int place = pad_ps2_look(), over_play = place == PAD_PS2_HINT_SONIC || place == PAD_PS2_HINT_WEREHOG;
  int playing = place != PAD_PS2_MENUS && !(over_play && now - atomic_load(&offered_at) < DRAWN_SECONDS);
  pthread_mutex_lock(&lock);
  if (mouse.in_use && now - mouse.moved_at > IDLE_SECONDS) rest();
  int in_use = mouse.in_use && !playing, aside = now < mouse.aside_until;
  if (in_use) pad_icons_keys_used(1);
  atomic_store(&in_use_now, in_use);
  atomic_store(&picks_now, in_use && !mouse.wheel_chose);
  // The left button accepts and the right one goes back, in the menus and not in play, where
  // the same buttons jump and hit. A click waits for the cursor to be where the mouse is, and
  // lasts long enough for the game to see it.
  static const uint32_t does[2] = {BUTTON_A, BUTTON_B};
  for (int i = 0; i < 2; i++) {
    int *held = &mouse.buttons[i].held;
    if (playing) mouse.buttons[i].waiting = 0;
    if (mouse.buttons[i].waiting && in_use && !aside && !*held) {
      mouse.buttons[i].waiting = 0;
      mouse.buttons[i].held_at = now;
      input_hold(0, does[i], *held = 1);
    } else if (*held && (playing || (!mouse.buttons[i].down && now - mouse.buttons[i].held_at > CLICK_SECONDS))) {
      input_hold(0, does[i], *held = 0);
    }
  }
  // The wheel's presses are let go when the game reads the controllers (turn_wheel), unless it
  // has stopped reading them.
  if (!in_use) mouse.wheel.notches = 0;
  if (mouse.wheel.held && (playing || now - mouse.wheel.held_at > CLICK_SECONDS)) {
    input_hold(0, mouse.wheel.held, 0);
    mouse.wheel.held = 0;
  }
  int recent = mouse.known && now - mouse.moved_at < IDLE_SECONDS && !mouse.other_since;
  pthread_mutex_unlock(&lock);
  // The system's cursor shows only where the game has none.
  int drawn = in_use && now - atomic_load(&drawn_at) < DRAWN_SECONDS;
  return !recent || drawn;
}

double mouse_pointer_wait(void) {
  pthread_mutex_lock(&lock);
  int busy = mouse.in_use;
  pthread_mutex_unlock(&lock);
  return busy ? 0.008 : 1;
}

int mouse_pointer_command(const char *line) {
  float x, y;
  char name[8], what[8];
  if (key_map_command(line)) return 1;
  if (sscanf(line, "mouse %f %f", &x, &y) == 2) mouse_pointer_moved(x, y);
  else if (!strncmp(line, "mouse out", 9)) mouse_pointer_left();
  else if (sscanf(line, "mouse wheel %7s", name) == 1) mouse_pointer_wheel(!strcmp(name, "up") ? 1 : -1);
  else if (sscanf(line, "mouse %7s %7s", what, name) == 2 && (!strcmp(name, "left") || !strcmp(name, "right")) &&
           (!strcmp(what, "hold") || !strcmp(what, "release"))) {
    mouse_pointer_button(!strcmp(name, "right"), !strcmp(what, "hold"));
  } else return 0;
  return 1;
}

int mouse_pointer_at(float *x, float *y) {
  if (!atomic_load(&in_use_now)) return 0;
  pthread_mutex_lock(&lock);
  *x = (mouse.x + 1) * 320, *y = (mouse.y + 1) * 240;
  int aside = seconds_now() < mouse.aside_until;
  pthread_mutex_unlock(&lock);
  return !aside;
}

int mouse_pointer_shown(void) { return atomic_load(&in_use_now); }

uint32_t mouse_pointer_loads(uint32_t controller) {
  return (int8_t)controller == CONTROLLER_CLASSIC && mouse_pointer_wanted() ? CONTROLLER_REMOTE : controller;
}

uint32_t mouse_pointer_aims(uint32_t controller) {
  if (options_menu_over_map()) return controller;  // The map under the options is left as it was.
  if (save_select_showing() || map_screens_covers() || pause_menu_aims() || title_menu_covers() || gallery_screen_covers()) return controller;  // It looks for what the mouse is on itself.
  return (int8_t)controller == CONTROLLER_CLASSIC && atomic_load(&picks_now) ? CONTROLLER_REMOTE : controller;
}

uint32_t mouse_pointer_shows(uint32_t controller) {
  return (int8_t)controller == CONTROLLER_CLASSIC && atomic_load(&in_use_now) ? CONTROLLER_REMOTE : controller;
}

uint32_t mouse_pointer_hides(uint32_t hidden) {
  if (!mouse_pointer_wanted()) return hidden;
  if (save_select_there() || map_screens_covers() || pause_menu_aims() || title_menu_covers() || gallery_screen_covers() || options_menu_over_map()) return 1;  // The system's is shown over it.
  if (!hidden && atomic_load(&in_use_now)) atomic_store(&drawn_at, seconds_now());
  return hidden || !atomic_load(&in_use_now);
}

/* The world map's globe asks what is plugged in (0x80151fb0's numbers): 2 a remote and
   Nunchuk, 4 a Classic Controller. */
enum { PLUGGED_NUNCHUK = 2, PLUGGED_CLASSIC = 4 };

uint32_t mouse_pointer_globe_loads(uint32_t type) {
  return type == PLUGGED_CLASSIC && mouse_pointer_wanted() ? PLUGGED_NUNCHUK : type;
}

uint32_t mouse_pointer_globe_aims(uint32_t type) {
  return type == PLUGGED_NUNCHUK && mouse_pointer_wanted() && (!atomic_load(&picks_now) || options_menu_over_map()) ? PLUGGED_CLASSIC : type;
}

void mouse_pointer_offers(void) { atomic_store(&offered_at, seconds_now()); }

// A notch of the wheel is a press of up or down, which moves the choice, and a long list with
// it. Some screens choose what the cursor is on every frame, which would undo it, so until the
// mouse moves again the cursor is only shown. The game has just read the controllers, so what
// changes now is there for its next read: pressed for one and let go for one is as fast as it
// can go without losing any.
static void turn_wheel(void) {
  if (mouse.wheel.held) {
    input_hold(0, mouse.wheel.held, 0);
    mouse.wheel.held = 0;
  } else if (mouse.wheel.notches && atomic_load(&in_use_now) && seconds_now() >= mouse.aside_until) {
    int up = mouse.wheel.notches > 0;
    mouse.wheel.notches += up ? -1 : 1;
    mouse.wheel.held = up ? BUTTON_UP : BUTTON_DOWN;
    mouse.wheel.held_at = seconds_now();
    input_hold(0, mouse.wheel.held, 1);
  }
}

int mouse_pointer_place(float at[2]) {
  if (!mouse_pointer_wanted()) return 0;
  pthread_mutex_lock(&lock);
  int over_map = options_menu_over_map();
  if (!over_map) turn_wheel();
  int aside = over_map || map_screens_covers() || pause_menu_aims() || title_menu_covers() || gallery_screen_covers() || !atomic_load(&in_use_now) || seconds_now() < mouse.aside_until;
  at[0] = aside ? ASIDE : mouse.x, at[1] = aside ? ASIDE : mouse.y;
  pthread_mutex_unlock(&lock);
  return 1;
}
