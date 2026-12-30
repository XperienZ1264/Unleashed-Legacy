// The game's window. The Mac needs it created and serviced on the main thread;
// drawing happens on the game's thread.
#ifdef GX_WITH_VULKAN
#include <vulkan/vulkan.h>
#define GLFW_INCLUDE_VULKAN
#else
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>
#endif
#include <signal.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "console.h"
#include "controllers.h"
#include "gx_backend.h"
#include "hardware.h"
#include "pads.h"
#include "input.h"
#include "key_map.h"
#include "mouse_pointer.h"
#include "options_menu.h"
#include "map_screens.h"
#include "gallery_screen.h"
#include "pause_menu.h"
#include "save_select.h"
#include "title_menu.h"
#include "options_state.h"
#include "window_options.h"
#include "ios.h"
#include "video_menu.h"
#include "savestate.h"

enum { WINDOW_HEIGHT = 720, POWER_OFF_SECONDS = 5 };

static GLFWwindow *window;
static int frame_width, frame_height;

// Optional initial window dimensions, set by the port's video-options launcher.
// Invalid values fall back to the Wii Recomp defaults instead of reaching GLFW.
static int window_dimension(const char *name, int fallback) {
  const char *text = getenv(name);
  if (!text || !*text) return fallback;
  char *end = 0;
  long value = strtol(text, &end, 10);
  if (*end || value < 320 || value > 7680) {
    fprintf(stderr, "%s=%s is not a window dimension from 320 to 7680; using %d\n", name, text, fallback);
    return fallback;
  }
  return (int)value;
}

// What each keyboard control presses on the keyboard's player's remote. C and Z work the
// Nunchuk's buttons, and by default the same keys work the Classic Controller's R and ZL;
// each attachment reads only its own.
static const uint32_t control_buttons[KEY_CONTROLS] = {
  [KEY_UP] = BUTTON_UP, [KEY_DOWN] = BUTTON_DOWN, [KEY_LEFT] = BUTTON_LEFT, [KEY_RIGHT] = BUTTON_RIGHT,
  [KEY_A] = BUTTON_A, [KEY_B] = BUTTON_B, [KEY_ONE] = BUTTON_ONE, [KEY_TWO] = BUTTON_TWO, [KEY_PLUS] = BUTTON_PLUS,
  [KEY_MINUS] = BUTTON_MINUS, [KEY_HOME] = BUTTON_HOME, [KEY_L] = BUTTON_CLASSIC_L, [KEY_R] = BUTTON_CLASSIC_R,
  [KEY_ZL] = BUTTON_CLASSIC_ZL, [KEY_ZR] = BUTTON_CLASSIC_ZR, [KEY_C] = BUTTON_NUNCHUK_C, [KEY_Z] = BUTTON_NUNCHUK_Z,
};

// Full screen: F11 or Alt+Enter switch, and it starts in it but with WII_RECOMP_FULLSCREEN=0. The whole
// monitor the window is on, at its own mode, so a TV or a game console box shows the game
// alone, above whatever menu started it; the pointer hides there, as the mouse is only a
// remote's pointer. The window comes back where and as big as it was.
static int fullscreen, windowed_x, windowed_y, windowed_width, windowed_height;
static int aspect_width = 4, aspect_height = 3;  // The window's shape, which it keeps when resized.
// The video menu (video_menu.c) runs on the game's thread, and the window is only changed
// on this one: it leaves a request, and wakes the window to see to it.
static _Atomic int fullscreen_wanted = -1, fullscreen_now;
static _Atomic int frame_shown;
#define FAST_START_SPEED 10  // How fast the clock runs while the window waits (window_starting).
static int taken_over;  // Full screen with the screen taken over (WII_RECOMP_EXCLUSIVE_FULLSCREEN).
static int window_shown, fullscreen_at_start, bring_to_front;
static double hidden_since;

static GLFWmonitor *monitor_of_window(void) {
  int count = 0, x, y, width, height;
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  glfwGetWindowPos(window, &x, &y);
  glfwGetWindowSize(window, &width, &height);
  int center_x = x + width / 2, center_y = y + height / 2;
  for (int i = 0; i < count; i++) {
    int mx, my;
    const GLFWvidmode *mode = glfwGetVideoMode(monitors[i]);
    glfwGetMonitorPos(monitors[i], &mx, &my);
    if (mode && center_x >= mx && center_x < mx + mode->width && center_y >= my && center_y < my + mode->height) return monitors[i];
  }
  return glfwGetPrimaryMonitor();
}

// What the options menu knows of the window (window_options.h), and what it asked for.
static _Atomic int monitors_now = 1, monitor_now, monitor_wanted = -1, height_wanted, windowed_width_now, windowed_height_now, room_wide, room_high, refresh_now = 60;

static int monitor_index(GLFWmonitor *monitor) {
  int count = 0;
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  for (int i = 0; i < count; i++) if (monitors[i] == monitor) return i;
  return 0;
}

static void note_window(void) {
  int count = 0, width, height;
  glfwGetMonitors(&count);
  GLFWmonitor *monitor = monitor_of_window();
  const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : 0;
  monitors_now = count, monitor_now = monitor_index(monitor);
  if (mode) room_wide = mode->width, room_high = mode->height, refresh_now = mode->refreshRate;
  if (fullscreen) width = windowed_width, height = windowed_height;
  else glfwGetWindowSize(window, &width, &height);
  windowed_width_now = width, windowed_height_now = height;
}

int window_monitors(void) { return monitors_now; }
int window_monitor_now(void) { return monitor_now; }
int window_refresh_now(void) { return refresh_now; }
void window_request_monitor(int which) { monitor_wanted = which; glfwPostEmptyEvent(); }
void window_size_now(int *width, int *height) {
  int whole = fullscreen && room_wide;
  *width = whole ? room_wide : windowed_width_now, *height = whole ? room_high : windowed_height_now;
}

int window_size_step(int step, int round) {
  static const int heights[] = {480, 540, 600, 720, 768, 900, 1080, 1200, 1440, 1600, 1800, 2160, 2880};
  enum { HEIGHTS = sizeof heights / sizeof heights[0] };
  int now = height_wanted ? height_wanted : windowed_height_now, to = 0;
  #define FITS(h) ((h) <= room_high && (h) * aspect_width / aspect_height <= room_wide)
  for (int i = 0; i < HEIGHTS; i++) {
    if (!FITS(heights[i])) break;
    if (step > 0 && heights[i] > now) { to = heights[i]; break; }
    if (step < 0 && heights[i] < now) to = heights[i];
  }
  if (!to && round && step > 0) to = heights[0];
  if (to) height_wanted = to, glfwPostEmptyEvent();
  return to;
}

#undef FITS

void window_full_size(int chosen, int *width, int *height) {
  int wide = room_wide, high = room_high;
  if (chosen > 0 && chosen < high) wide = (wide * chosen / high + 1) & ~1, high = chosen;
  *width = wide, *height = high;
}

int window_full_step(int now, int step, int round) {
  static const int heights[] = {540, 720, 900, 1080, 1440, 1800, 2160, 2880};
  enum { HEIGHTS = sizeof heights / sizeof heights[0] };
  int high = room_high, to = -1;
  if (now <= 0 || now > high) now = high;
  if (step > 0) {
    if (now >= high) return round && high > heights[0] ? heights[0] : -1;
    for (int i = HEIGHTS; i-- > 0;) if (heights[i] > now && heights[i] < high) to = heights[i];
    return to < 0 ? 0 : to;  // Past the last of them is the screen's own.
  }
  for (int i = 0; i < HEIGHTS; i++) if (heights[i] < now) to = heights[i];
  return to;
}

// Middle of a screen, for a window that has just been given its size or moved there.
static void place_window(GLFWmonitor *monitor, int width, int height) {
  int x, y, room_x, room_y;
  glfwGetMonitorWorkarea(monitor, &x, &y, &room_x, &room_y);
  int left = x + (room_x - width) / 2, high = y + (room_y - height) / 2;
  if (high < y + 32) high = y + 32;  // Its title stays within reach.
  glfwSetWindowSize(window, width, height);
  glfwSetWindowPos(window, left, high);
}

static void set_fullscreen(int on);
static void change_window(void) {
  int height = atomic_exchange(&height_wanted, 0), to = atomic_exchange(&monitor_wanted, -1), count = 0;
  if (height > 0 && !fullscreen) place_window(monitor_of_window(), height * aspect_width / aspect_height, height);
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  if (to < 0 || to >= count || monitors[to] == monitor_of_window()) return;
  int was = fullscreen, width;
  set_fullscreen(0);
  glfwGetWindowSize(window, &width, &height);
  place_window(monitors[to], width, height);
  set_fullscreen(was);
}

static void set_fullscreen(int on) {
  if (on == fullscreen) return;
  if (on) {
    glfwGetWindowPos(window, &windowed_x, &windowed_y);
    glfwGetWindowSize(window, &windowed_width, &windowed_height);
    GLFWmonitor *monitor = monitor_of_window();
    const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : 0;
    if (!mode) return;
    // A window with no border over the whole screen, so switching to another program is
    // instant and the screen keeps its mode. WII_RECOMP_EXCLUSIVE_FULLSCREEN=1 takes the
    // screen over instead, as before.
    const char *exclusive = getenv("WII_RECOMP_EXCLUSIVE_FULLSCREEN");
    taken_over = exclusive && *exclusive && *exclusive != '0';
    if (taken_over) {
      glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
      int x, y;
      glfwGetMonitorPos(monitor, &x, &y);
      glfwSetWindowAspectRatio(window, GLFW_DONT_CARE, GLFW_DONT_CARE);
      glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_FALSE);
      glfwSetWindowMonitor(window, 0, x, y, mode->width, mode->height, GLFW_DONT_CARE);
    }
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
  } else {
    glfwSetWindowMonitor(window, 0, windowed_x, windowed_y, windowed_width, windowed_height, GLFW_DONT_CARE);
    glfwSetWindowAttrib(window, GLFW_DECORATED, GLFW_TRUE);
    glfwSetWindowAspectRatio(window, aspect_width, aspect_height);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
  }
  fullscreen = on;
  fullscreen_now = on;
}

// The window with no border covers its screen at the screen's own size: moved to another one
// (Windows+Shift+arrows, or a screen unplugged), or with its screen's size changed, it is fitted
// again, and the window it goes back to goes along.
static void follow_monitor(void) {
  static int tried[8];
  if (!fullscreen || taken_over || glfwGetWindowAttrib(window, GLFW_ICONIFIED)) return;
  int now[8] = {0}, x, y;
  glfwGetWindowPos(window, &now[0], &now[1]);
  GLFWmonitor *monitor = monitor_of_window();
  const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : 0;
  if (!mode) return;
  glfwGetWindowSize(window, &now[2], &now[3]);
  if (!now[2] || !now[3]) return;  // On its way to the taskbar.
  glfwGetWindowPos(window, &x, &y);
  if (x != now[0] || y != now[1]) {  // Moved while it was looked at: it may be on another screen.
    glfwPostEmptyEvent();
    return;
  }
  glfwGetMonitorPos(monitor, &now[4], &now[5]);
  now[6] = mode->width, now[7] = mode->height;
  if (!memcmp(now, now + 4, 4 * sizeof *now)) {
    memset(tried, 0, sizeof tried);
    return;
  }
  if (!memcmp(now, tried, sizeof now)) return;  // The system keeps it so: once is enough.
  memcpy(tried, now, sizeof now);
  int center_x = windowed_x + windowed_width / 2, center_y = windowed_y + windowed_height / 2;
  if (center_x < now[4] || center_x >= now[4] + now[6] || center_y < now[5] || center_y >= now[5] + now[7]) {
    int left = (now[6] - windowed_width) / 2, high = (now[7] - windowed_height) / 2;
    windowed_x = now[4] + (left > 0 ? left : 0), windowed_y = now[5] + (high > 32 ? high : 32);
  }
  glfwSetWindowMonitor(window, 0, now[4], now[5], now[6], now[7], GLFW_DONT_CARE);
  fprintf(stderr, "window: full screen at %d,%d, %dx%d\n", now[4], now[5], now[6], now[7]);
}

void window_request_fullscreen(int on) {
  fullscreen_wanted = on;
  glfwPostEmptyEvent();
}

int window_fullscreen(void) { return fullscreen_now; }

static void on_key(GLFWwindow *from, int key, int scancode, int action, int mods) {
  (void)from; (void)scancode;
  if (action == GLFW_REPEAT) return;
#ifndef NO_SAVESTATES
  // Save states (savestate.c): F5 saves, F8 loads, F6 and F7 pick the slot.
  if (action == GLFW_PRESS && !mods && key >= GLFW_KEY_F5 && key <= GLFW_KEY_F8) {
    if (key == GLFW_KEY_F5) savestate_request(SAVESTATE_SAVE, 0);
    else if (key == GLFW_KEY_F8) savestate_request(SAVESTATE_LOAD, 0);
    else savestate_select(savestate_selected() + (key == GLFW_KEY_F7 ? 1 : -1));
    return;
  }
#endif
  if (action == GLFW_PRESS && (key == GLFW_KEY_F11 || (key == GLFW_KEY_ENTER && (mods & GLFW_MOD_ALT)))) {
    set_fullscreen(!fullscreen);
    return;
  }
  int down = action == GLFW_PRESS, player = controllers_keyboard_player();
  // Sonic Unleashed's own keys (key_map.c): the rest of the controls, such as unplugging it, aren't for its controller.
  if (key_map_wanted()) { key_map_key(key, down); return; }
  KeyControl controls[KEY_CONTROLS];
  int count = controllers_controls_for(key, controls, KEY_CONTROLS);
  if (down && count && player == 0) mouse_pointer_other_used();
  // The stick keys tilt the Classic Controller's left stick, which games such as Mario
  // Kart steer with, and the Nunchuk's.
  static int stick[4];
  static float lean_x, lean_y;
  for (int i = 0; i < count; i++) {
    KeyControl control = controls[i];
    if (control_buttons[control] && player >= 0) input_hold(player, control_buttons[control], down);
    if (control >= KEY_STICK_UP && control <= KEY_STICK_RIGHT && player >= 0) {
      stick[control - KEY_STICK_UP] = down;
      float x = (float)(stick[KEY_STICK_RIGHT - KEY_STICK_UP] - stick[KEY_STICK_LEFT - KEY_STICK_UP]);
      float y = (float)(stick[0] - stick[KEY_STICK_DOWN - KEY_STICK_UP]);
      input_stick(player, x, y);
      input_nunchuk_stick(player, x, y);
    }
    if (control == KEY_SHAKE && down && player >= 0) input_shake(player);
    // The next attachment: none, a Nunchuk, a Classic Controller.
    if (control == KEY_NEXT_ATTACHMENT && down && player >= 0) {
      input_attach(player, (Attachment)((input_attachment(player) + 1) % ATTACHMENT_KINDS));
    }
    if (control == KEY_MOTIONPLUS && down && player >= 0) input_attach_motionplus(player, !input_motionplus(player));
    if (control == KEY_BOARD && down) input_board_toggle();
    if (control == KEY_LEAN_LEFT) lean_x = down ? -0.6f : 0;
    if (control == KEY_LEAN_RIGHT) lean_x = down ? 0.6f : 0;
    if (control == KEY_LEAN_FORWARD) lean_y = down ? 0.6f : 0;
    if (control == KEY_LEAN_BACK) lean_y = down ? -0.6f : 0;
    if (control >= KEY_LEAN_LEFT && control <= KEY_LEAN_BACK) input_board_nudge(lean_x, lean_y);
  }
}

// A control script drives the remote alone, so a stray mouse can't move or click it.
static int scripted(void) { return getenv("WII_RECOMP_CONTROL") != 0; }

static void on_mouse_move(GLFWwindow *from, double x, double y) {
  if (scripted()) return;
  int width, height;
  glfwGetWindowSize(from, &width, &height);
  if (mouse_pointer_wanted()) {
    int left, top, across, down;  // The picture may not fill the window (video_menu.c).
    video_settings_area(width, height, &left, &top, &across, &down);
    mouse_pointer_moved((float)((x - left) / across * 2 - 1), (float)((y - top) / down * 2 - 1));
    return;
  }
  int player = controllers_mouse_player();
  if (player >= 0 && controllers_player(player)->pointer & POINTER_MOUSE) {
    input_pointer(player, (float)(x / width * 2 - 1), (float)(y / height * 2 - 1));
  }
}

static void on_wheel(GLFWwindow *from, double x, double y) {
  (void)from; (void)x;
  if (!scripted()) mouse_pointer_wheel((float)y);
}

static void on_mouse_button(GLFWwindow *from, int button, int action, int mods) {
  (void)from; (void)mods;
  if (scripted()) return;
  if (action != GLFW_REPEAT && key_map_key(KEY_MAP_MOUSE + button, action == GLFW_PRESS)) return;
  if (mouse_pointer_wanted() && (button == GLFW_MOUSE_BUTTON_LEFT || button == GLFW_MOUSE_BUTTON_RIGHT)) {
    mouse_pointer_button(button == GLFW_MOUSE_BUTTON_RIGHT, action == GLFW_PRESS);
    return;
  }
  int player = controllers_mouse_player();
  if (player >= 0 && button == GLFW_MOUSE_BUTTON_LEFT) input_hold(player, BUTTON_A, action == GLFW_PRESS);
  if (player >= 0 && button == GLFW_MOUSE_BUTTON_RIGHT) input_hold(player, BUTTON_B, action == GLFW_PRESS);
}

static void on_focus(GLFWwindow *from, int focused) {
  (void)from;
  if (!focused) key_map_release_all();  // Keys let go of elsewhere aren't told.
}

static void on_mouse_enter(GLFWwindow *from, int entered) {
  (void)from;
  if (!entered && !scripted()) mouse_pointer_left();
}

// The mouse as the game's own cursor (mouse_pointer.c), which takes the system's place.
static void poll_mouse_pointer(void) {
  int hide = (mouse_pointer_poll() || fullscreen) && !options_menu_mouse() && !save_select_mouse() && !map_screens_mouse() && !pause_menu_mouse() && !title_menu_mouse() && !gallery_screen_mouse(), mode = hide ? GLFW_CURSOR_HIDDEN : GLFW_CURSOR_NORMAL;
  if (glfwGetInputMode(window, GLFW_CURSOR) != mode) glfwSetInputMode(window, GLFW_CURSOR, mode);
}

// A Mac slows down a program whose window is covered or out of sight, which stretches
// the game's waits from milliseconds to a tenth of a second and drops it to 10 fps.
// A game keeps its own time with sound playing, as a console does, so it says so.
static void stay_awake(void) {
#ifdef __APPLE__
  // NSActivityUserInitiatedAllowingIdleSystemSleep and NSActivityLatencyCritical.
  const unsigned long long ACTIVITY_USER_INITIATED = 0x00FFFFFFULL & ~(1ULL << 20), ACTIVITY_LATENCY_CRITICAL = 0xFF00000000ULL;
  id info = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("NSProcessInfo"), sel_registerName("processInfo"));
  id reason = ((id (*)(id, SEL, const char *))objc_msgSend)((id)objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), "running a game");
  id activity = ((id (*)(id, SEL, unsigned long long, id))objc_msgSend)(info, sel_registerName("beginActivityWithOptions:reason:"),
                                                                       ACTIVITY_USER_INITIATED | ACTIVITY_LATENCY_CRITICAL, reason);
  ((id (*)(id, SEL))objc_msgSend)(activity, sel_registerName("retain"));  // Held for as long as the program runs.
#endif
}

void window_create(void) {
#ifdef GX_WITH_VULKAN
  // GLFW looks for the Vulkan loader on its own, and on the Mac it doesn't find
  // Homebrew's, so it's handed the one the console is linked with. GLFW 3.3, which
  // Ubuntu 24.04 still ships, has no such call and finds the system's loader itself.
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
  glfwInitVulkanLoader(vkGetInstanceProcAddr);
#endif
#endif
#ifdef __APPLE__
  // In a Mac app GLFW would make Contents/Resources the working folder, and paths on the
  // command line, which the console restarts itself with, are where it was started from.
  glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
#endif
  if (!glfwInit()) { fprintf(stderr, "stop: no window system\n"); exit(10); }
  video_settings_load();
  stay_awake();
  gx_backend_choose();
  gx_backend->window_prepare();
  glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);  // The game draws 640x456; 4x the pixels adds cost, not detail.
  // The console's own setting says whether the TV is widescreen (IPL.AR), and games draw
  // for it, so the window has that shape and keeps it when resized.
  uint8_t widescreen = 0;
  files_system_setting("IPL.AR", &widescreen, 1);
  aspect_width = widescreen ? 16 : 4, aspect_height = widescreen ? 9 : 3;
  int window_width = window_dimension("WII_RECOMP_WINDOW_WIDTH", WINDOW_HEIGHT * aspect_width / aspect_height);
  int window_height = window_dimension("WII_RECOMP_WINDOW_HEIGHT", WINDOW_HEIGHT);
  // The window opens hidden and appears with the game's first real picture: shown at once,
  // it was an empty white box for the seconds the game takes to draw.
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  window = glfwCreateWindow(window_width, window_height, "Unleashed Legacy", 0, 0);
  if (!window) { fprintf(stderr, "stop: no window\n"); exit(10); }
  glfwSetWindowAspectRatio(window, aspect_width, aspect_height);
  video_settings_shape(aspect_width, aspect_height);
  glfwSetKeyCallback(window, on_key);
  glfwSetCursorPosCallback(window, on_mouse_move);
  glfwSetMouseButtonCallback(window, on_mouse_button);
  glfwSetCursorEnterCallback(window, on_mouse_enter);
  glfwSetScrollCallback(window, on_wheel);
  glfwSetWindowFocusCallback(window, on_focus);
  key_map_start();
  gx_backend->window_ready(window);
  // WII_RECOMP_FRONT=1 brings the window to the front as it opens, for a game started by
  // a tool rather than by hand: a Mac slows a program whose window isn't the one in use.
  const char *front = getenv("WII_RECOMP_FRONT");
  bring_to_front = front && front[0] && front[0] != '0';
  // Taken when the window appears: always but with WII_RECOMP_FULLSCREEN=0.
  fullscreen_at_start = video_settings_fullscreen_wanted();
  hidden_since = glfwGetTime();
  if (window_starting()) time_speed_set(FAST_START_SPEED);
}

// Called by the graphics backend after each picture it shows, with the draws that made it.
// The first with WINDOW_SHOW_DRAWS or more lets the window appear (window_run does it, on
// the thread that owns the window). A game's first pictures are black, cleared or faded
// with a couple of draws (Sonic Unleashed shows 0 to 3 for four seconds), and its first
// screen has hundreds (361 for Sonic Unleashed's controller warning), but for a film, which is
// a single draw: the backend says as many as there can be for those.
#define WINDOW_SHOW_DRAWS 16
// A backend that never shows a picture still gets its window after a while.
#define HIDDEN_SECONDS_AT_MOST 20.0

void window_frame_shown(unsigned draws) {
  if (draws >= WINDOW_SHOW_DRAWS && !atomic_exchange(&frame_shown, 1)) {
    time_speed_set(1);  // Here, not when the window appears: the screen's first sound is already on its way.
    glfwPostEmptyEvent();
  }
}

// Whether the game is still before its first real picture, with the window hidden. Then
// the console's clock runs FAST_START_SPEED times as fast (interrupts.c) and pictures
// aren't shown, so what the game waits for on its timers and fields while its screen is
// black passes in a fraction of the time: Sonic Unleashed's start of its Wii Remotes'
// Bluetooth, about half a second, and before it was taken out, its strap warning fading
// in and out. WII_RECOMP_FAST_START=0 keeps the normal pace.
int window_starting(void) {
  static int allowed = -1;
  if (allowed < 0) {
    const char *setting = getenv("WII_RECOMP_FAST_START");
    allowed = !setting || strcmp(setting, "0");
  }
  return allowed && !atomic_load(&frame_shown) && glfwGetTime() - hidden_since < HIDDEN_SECONDS_AT_MOST;
}

static void show_window_when_ready(void) {
  if (window_shown || (!atomic_load(&frame_shown) && glfwGetTime() - hidden_since < HIDDEN_SECONDS_AT_MOST)) return;
  window_shown = 1;
  time_speed_set(1);
  if (options_state.monitor || options_state.window_height) {
    monitor_wanted = options_state.monitor - 1, height_wanted = options_state.window_height;
    change_window();
  }
  if (fullscreen_at_start) set_fullscreen(1);
  glfwShowWindow(window);
  if (bring_to_front) glfwFocusWindow(window);
}

// As when it is closed by hand. From any thread.
void window_close(void) { glfwSetWindowShouldClose(window, 1), glfwPostEmptyEvent(); }

struct GLFWwindow *window_handle(void) { return window; }

void window_refresh_size(void) { glfwGetFramebufferSize(window, &frame_width, &frame_height); }

void window_size(int *width, int *height) {
  if (!frame_width) window_refresh_size();
  *width = frame_width;
  *height = frame_height;
}

// Closing the window is pressing the power button: the program turns the console off
// its own way, writing what it needs to. One that doesn't listen, or takes too long,
// has its power cut, with open files written out as IOS would.
//
// SIGTERM and SIGINT press it too, so a computer that is only the console (such as a
// Raspberry Pi started by recomp/tools/pi_setup.sh) turns off as the Wii does when the
// system stops it. The window wakes every 50 ms at most to see the flag; a second signal
// is the system's default, which ends the console at once.
static volatile sig_atomic_t stop_signal;

static void on_stop_signal(int number) {
  stop_signal = number;
  signal(number, SIG_DFL);
}

void window_run(void) {
  signal(SIGTERM, on_stop_signal);
  signal(SIGINT, on_stop_signal);
  while (!glfwWindowShouldClose(window) && !stop_signal) {
    glfwWaitEventsTimeout(fmin(fmin(fmin(pads_wait_seconds(), mouse_pointer_wait()), key_map_wait()), window_shown ? INFINITY : 0.25));
    pads_poll();
    key_map_poll();
    poll_mouse_pointer();
    show_window_when_ready();
    int wanted = atomic_exchange(&fullscreen_wanted, -1);
    if (wanted >= 0) set_fullscreen(wanted);
    if (monitor_wanted >= 0 || height_wanted > 0) change_window();
    follow_monitor();
    note_window();
  }
  if (stop_signal) fprintf(stderr, "console: asked to stop (signal %d)\n", (int)stop_signal);
  else fprintf(stderr, "console: the window was asked to close\n");  // By the window system: its close button, or a program closing it.
  if (power_button_press()) {
    fprintf(stderr, "console: the power button is pressed\n");
    for (double until = glfwGetTime() + POWER_OFF_SECONDS; glfwGetTime() < until;) {
      glfwWaitEventsTimeout(0.05);
      pads_poll();
    }
    fprintf(stderr, "console: the program didn't turn off within %d seconds\n", POWER_OFF_SECONDS);
  }
  console_power_off("off");
}
