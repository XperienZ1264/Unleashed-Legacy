// The window, as the options menu sees and changes it from the game's thread (window.c). A change
// is a request, which the window's own thread sees to.
#pragma once

void window_request_fullscreen(int on);
int window_fullscreen(void);
int window_monitors(void);              // How many screens there are.
int window_refresh_now(void);           // How many pictures a second its screen shows.
int window_monitor_now(void);           // The one the window is on, from 0.
void window_request_monitor(int which);
void window_size_now(int *width, int *height);  // The window's, which is its screen's when it's full screen.
// The next usual size up or down that the screen has room for: asks for it and returns its height, or 0 at the ends.
int window_size_step(int step, int round);
// The same for full screen, where it is the height the game is drawn at: the window and the screen's
// own mode stay. `now` is the one chosen, 0 for the screen's own. Returns the next, 0 for the
// screen's own, or -1 at the ends.
int window_full_step(int now, int step, int round);
void window_full_size(int chosen, int *width, int *height);  // What that height is on this screen.
