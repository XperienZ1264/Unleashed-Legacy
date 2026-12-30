// Pictures between the game's own. See gx_between.c.
#pragma once
#include "gx_backend.h"

extern int gx_between_on;         // Asked for: more than 60 frames a second in the options menu.
extern int gx_between_replaying;  // The picture in between is being drawn: nothing here is the game's own frame.
// Set by the backend during a draw or a copy it kept apart from the picture, with the
// result left where the picture in between can read it: it isn't drawn again.
extern int gx_between_aside;

const GxBackend *gx_between_wrap(const GxBackend *backend);  // What the game's drawing goes through from then on.
int gx_between_ready(void);    // Called as a frame ends: it and the one before can be blended.
void gx_between_replay(float how_far);  // Draws the picture that far, 0 to 1, from the one before to it into the backend.
