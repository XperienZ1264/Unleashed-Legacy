// The modern Sonic's mouth, on the side of his face that is seen, and Super Sonic's eyelids (modern_face.c).
#pragma once
#include <stdint.h>

// He is being drawn: his matrix, and the camera's.
void modern_face_drawn(uint32_t world, uint32_t view);
// A model like his has been given its pose, `seconds` after the last one.
void modern_face_pose(uint32_t model, float seconds);
// The parts of the model that are shown, a bit each from `first`, which the game asks for right after it. The same, with his mouth.
uint32_t modern_face_shown(uint32_t shown, uint32_t first);
// The shadow of who is played is drawn, with this model, until this is called with 0; and whether a piece of it is left out.
void modern_shadow_of(uint32_t model);
int modern_shadow_hides(uint32_t piece);
// For the next poses: he smiles with his mouth open, or has his eyes closed. Asked for each frame.
void modern_face_smiles(void);
void modern_face_eyes_closed(void);
// His mouth stays on his left, whatever side the camera is on, for as long as this is called.
void modern_face_mouth_stays(void);
// To which side of him the camera is, in radians: 0 ahead of him, and to his left more than 0.
float modern_face_camera(void);
float modern_face_camera_above(void);  // And how far above his face.
