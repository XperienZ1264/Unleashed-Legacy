// The game's frames, each lasting a whole number of the screen's 60 fields a second. The Wii's
// game has one or two a frame, a time step to match, and moves everything by it. So a limit under
// 60 gives frames more fields, and the ones that don't divide 60 take turns: at 45, one, one and
// two. Each frame's step is the fields it really lasts, so the game keeps its speed at any limit.
//
// Only a stage and the options menu go under 30. A loading screen loads a little each frame and
// would take minutes at 1, and in the other menus a press shorter than a frame would be missed.
#include "frame_limit.h"
#include "timeline.h"
#include "vi.h"
#include "options_menu.h"
#include "video_menu.h"

enum { FIELDS_A_SECOND = 60, MOST_ELSEWHERE = 2 };
static const uint64_t LOOK_NS = 4000000ull;  // How often the options menu is seen to within a long frame.
static uint32_t fields = 1;
static int in_stage;
static uint32_t passed;  // The fields of every frame so far, this one's too.
static unsigned turns;  // How many times the game has looked for the end of this frame's wait.
static double owed;  // The part of a field the frames so far are short of the limit's.

void frame_limit_stage(void) { in_stage = 1; }
uint32_t frame_limit_fields(void) { return fields; }
uint32_t frame_limit_ticks(void) { return passed / 2 - (passed - fields) / 2; }

int frame_limit_waited(void) {
  static uint64_t looked;
  if (turns++) rest_until_due();  // Not at its first look: the frame may be over already.
  if (fields <= 1 || !options_menu_showing()) return 0;
  uint64_t now = host_nanoseconds();
  if (now - looked < LOOK_NS) return 0;
  looked = now;
  return options_menu_between_frames();
}

double frame_limit_next(int loading) {
  turns = 0;
  options_frame_rate_changed();  // The window may be on another screen now, which shows more or fewer.
  int limit = video_settings_frame_rate();
  double wanted = (double)FIELDS_A_SECOND / (limit < 1 ? 1 : limit);
  if ((loading || !in_stage) && !options_menu_showing() && wanted > MOST_ELSEWHERE) wanted = MOST_ELSEWHERE;
  in_stage = 0;
  owed += wanted;
  fields = (uint32_t)(owed + 1e-6);
  if (fields < 1) fields = 1;
  owed -= fields;
  if (owed < 0 || owed >= 1) owed = 0;
  passed += fields;
  return fields;
}
