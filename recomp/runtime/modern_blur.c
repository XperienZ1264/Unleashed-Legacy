// The blur of modern Sonic's boost, after the Xbox 360's (modern_blur.h). There a blur by the
// camera's movement comes in over 0.3 seconds when a boost starts, stays while it lasts, and
// goes in 0.5 (CFxMotionBlur's states), for frames of a 30th of a second, all of which it
// covers. The Wii mixes the last picture over the new one a little larger instead, which shows
// the walls twice; that is left out while this one is on.
//
// Here is only when, and how the camera moved; gx_camera_blur.c draws it.
#include <math.h>
#include <string.h>

#include "modern_face.h"
#include "super_change.h"
#include "guest_memory.h"
#include "gx.h"
#include "modern_blur.h"
#include "pad_ps2.h"
#include "video_menu.h"

static const float COMES_IN = 0.3f, GOES_IN = 0.5f, XBOX_FRAME = 1 / 30.0f;
static const float HIS_WIDTH = 0.95f, HIS_HEIGHT = 1.7f;  // In metres: with the rings that go around him.
static const float FARTHEST = 6, TURNED_MOST = 0.35f;     // More than this in a frame, and it is another shot.
typedef struct { float row[3][4]; } Matrix;

enum { UNSEEN_MOST = 5 };
static float amount, frame_seconds;
static Matrix last;
static int known, updated, unseen, boosting;
static uint32_t whose;

static Matrix read_matrix(uint32_t address) {
  Matrix matrix;
  for (uint32_t i = 0; i < 12; i++) {
    uint32_t bits;
    memcpy(&bits, GUEST_BASE + ((address + i * 4) & 0x3fffffffu), 4);
    bits = __builtin_bswap32(bits);
    memcpy(&matrix.row[i / 4][i % 4], &bits, 4);
  }
  return matrix;
}

void modern_blur_boosting(void) { boosting = 1; }
int modern_blur_follows(uint32_t sonic) { return sonic && sonic == whose && modern_controls_on(); }

void modern_blur_update(uint32_t sonic, float seconds) {
  whose = sonic;
  if (seconds < 0 || seconds > 0.1f) seconds = 0.1f;
  frame_seconds = seconds, updated = 1;
  amount += boosting ? seconds / COMES_IN : -seconds / GOES_IN;
  boosting = 0;
  amount = !modern_controls_on() || !video_settings_blur() || amount < 0 ? 0 : amount > 1 ? 1 : amount;
}

// Asked once a frame, as the Wii's own is drawn. A stage left in the middle of a boost has no
// Sonic any more to end this one.
int modern_blur_on(void) {
  if (++unseen > UNSEEN_MOST) amount = 0;
  return amount > 0;
}

void modern_blur_drawn(uint32_t world, uint32_t view_at) {
  modern_face_drawn(world, view_at);
  super_idle_drawn(world, view_at);
  Matrix view = read_matrix(view_at), was = last;
  int moving = known && updated && frame_seconds > 0.001f;  // Not in the pause menu.
  unseen = 0;
  if (!updated) return;
  last = view, known = 1, updated = 0;
  static int prepared;
  if (!prepared && modern_controls_on()) {
    // One that changes nothing, as he first shows: building its shader takes a moment, which
    // would be seen at the first boost.
    static const GxCameraBlur none = {.times = 1};
    gx_extra_blur(&none);
    prepared = 1;
    return;
  }
  if (amount <= 0 || !moving) return;
  // From the camera now to the world, and from there to the camera before. Its turn is undone by
  // its rows taken as columns.
  GxCameraBlur blur;
  float turned = 0;
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) blur.moved[i][j] = was.row[i][0] * view.row[j][0] + was.row[i][1] * view.row[j][1] + was.row[i][2] * view.row[j][2];
    blur.moved[i][3] = was.row[i][3] - blur.moved[i][0] * view.row[0][3] - blur.moved[i][1] * view.row[1][3] - blur.moved[i][2] * view.row[2][3];
    turned += 1 - blur.moved[i][i];
  }
  if (hypotf(hypotf(blur.moved[0][3], blur.moved[1][3]), blur.moved[2][3]) > FARTHEST || turned > TURNED_MOST) return;
  Matrix his = read_matrix(world);
  float up = hypotf(hypotf(his.row[0][1], his.row[1][1]), his.row[2][1]);
  if (!(up > 0)) return;
  for (int i = 0; i < 3; i++) {
    blur.feet[i] = view.row[i][0] * his.row[0][3] + view.row[i][1] * his.row[1][3] + view.row[i][2] * his.row[2][3] + view.row[i][3];
    blur.up[i] = (view.row[i][0] * his.row[0][1] + view.row[i][1] * his.row[1][1] + view.row[i][2] * his.row[2][1]) / up;
  }
  blur.feet[3] = HIS_WIDTH, blur.up[3] = HIS_HEIGHT;
  blur.amount = amount, blur.times = XBOX_FRAME / frame_seconds;
  gx_extra_blur(&blur);
}
