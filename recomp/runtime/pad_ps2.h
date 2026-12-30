// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: a controller laid out as the
// PlayStation 2 version's, where the Wii game asks for different Classic Controller
// buttons in menus, as Sonic and as the Werehog (pad_ps2.c).
#pragma once
#include <stdint.h>

#include "pad_map.h"

// The Classic Controller's buttons for this controller now, or 0 when the game isn't
// Sonic Unleashed or WII_RECOMP_PS2_CONTROLS=0 (then the usual mapping applies).
int pad_ps2_wanted(void);
uint32_t pad_ps2_buttons(const PadInput *pad);
// The game's vibration (translate/experiment_rumble.py). It has none for the Classic Controller,
// so as it starts it is told of a remote (0) in place of a Classic (1), with a Nunchuk (2) in
// place of a Classic (4) plugged in. What is another controller's stays as it is.
uint32_t pad_ps2_rumbles_as(uint32_t controller);
uint32_t pad_ps2_rumbles_plugged(uint32_t plugged);
// Sonic's buttons with the modern boost on (experiment_modern_boost.py), laid out as in the
// Xbox 360 version: boost and crouch change places, the boost's button homes in on a target
// in the air, the top one runs along a line of rings, and L2 and R2 drift. The original boost keeps its own.
int pad_ps2_modern(void);
// Whether quick-time events ask for the PlayStation 2 version's buttons, which the player chooses. Both
// versions ask by number, and with the same lists: 0 to 3 are Circle, Cross, Square and Triangle there, and the
// Classic Controller's a, b, y and x, in the same places, on the Wii. Else they are wherever play has put a, b, y and x.
int pad_ps2_quick_ps2(void);
int pad_ps2_werehog_modern(void);  // Whether the Werehog is the modern one, who dashes with the right trigger.
// The game's questions (translate/experiment_modern_controls.py): whether the buttons are
// those now, whether the one for the rings is held, and whether the crouch's button may stomp:
// not when it is L2 or R2, which are only for drifting.
int modern_controls_on(void);
int modern_controls_stomp_allowed(void);
int modern_controls_drift_only(void);  // The crouch's button is down, but only from L2 or R2, which are for drifting.
int modern_controls_rings_held(void);
int modern_controls_dash(void);
// The low kick (translate/experiment_modern_moves.py), asked for by pressing the crouch's button twice.
int modern_moves_crouch_held(void);
int modern_moves_kick(uint32_t sonic, int on_ground, float seconds);
int modern_moves_kicking(uint32_t sonic);
float modern_moves_turn(uint32_t sonic);
float modern_moves_kick_seconds(void);  // Since it started, or -1 with none.
// A file of texts is about to be read by the game: Chip's advice on the homing attack.
void modern_controls_advice(uint32_t address);
int pad_ps2_game(void);  // Whether the game is Sonic Unleashed, whatever the controls.

// Where the game is, as the buttons' pictures (pad_icons.c) need it: what the Classic
// Controller's buttons do now. A hint or mission card over play is the character's, but
// Cross (the bottom button) answers it with a.
enum { PAD_PS2_MENUS, PAD_PS2_SONIC, PAD_PS2_WEREHOG, PAD_PS2_HINT_SONIC, PAD_PS2_HINT_WEREHOG };
int pad_ps2_place(void);  // As last seen when a controller was read.
int pad_ps2_countdown(void);  // Whether Sonic is in the count before a stage, when the boost's button is the start dash.
int pad_ps2_look(void);   // Seen now, for when there may be no controller. From the window's thread, as reading one is.
