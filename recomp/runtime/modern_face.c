// The modern Sonic's mouth (modern_face.h). On the Xbox 360 he always has one, on one side of his face, and it is on the side
// that the camera sees: the game looks at which way his head's side points, and draws the mouth turned around when it is the
// other one (82374d58 and 82354a38 of that game). The Wii's model has two muzzles, one with nothing on it and one with an open
// smile, always on his left, and which is shown goes by the movement he is in: nearly always the first.
//
// Here the second is always shown. Its lips are nearly together and its teeth dark, which leaves a line as on the Xbox 360, but
// where the game wants the smile. It is turned around in
// the model itself: its points and their normals to the other side, and its triangles the other way around, so that they still
// face out. The list of triangles takes a little more room so, which it has where the other muzzle's was. What is changed is
// kept beside it, in the model: a model that is loaded again, or a saved state, brings what goes with it.
//
// The game goes on drawing the list from where it was for a moment after it is moved, and the chip took what is kept there now
// for commands: a drawing of 773 points of nothing as a stage began. So the list is moved first, and its old place is used only
// some frames later. The lists also end in a command that stops the reading, and as the chip reads behind the game, they are
// changed only once it has read all it was given.
//
// Super Sonic can close his eyes: the white of them takes the gold of his skin from a corner of the picture that nothing uses,
// and the iris goes away. Neither game has eyelids on the Wii.
//
// His brow comes down over his eyes, and from a camera above him it hides most of each iris, as if they were smaller. So these
// go down and a little outwards as the camera goes up, over the curve of the eye, and stay as big as they are.
#include "modern_face.h"

#include "gx.h"
#include "model_pose.h"
#include "modern_kick.h"
#include "own_pose.h"
#include "pad_ps2.h"
#include "video_menu.h"

enum { MARK = 0x4d4f5554, MOST_LIST = 2208, LIST_END = 8, MUZZLE = 149, PAIRS = 5, EYE = 17, WHITES = 36, SKINNED = 2, FLOATS = 7 };
// Beside the list: what it is, the side the mouth is on, how open it is, whether the eyes are closed, and how all of it was.
enum { AT_MARK = 0, AT_SIDE = 4, AT_OPEN = 8, AT_CLOSED = 12, AT_POINTS = 16, AT_WHITES = AT_POINTS + (MUZZLE + 1) * 6, AT_EYES = AT_WHITES + WHITES * 4, AT_DARK = AT_EYES + 2 * EYE * 6, AT_TEETH = AT_DARK + 4, MOST_TEETH = 64, KEPT = AT_TEETH + MOST_TEETH * 12 };
enum { DRAWN_MODEL = 244, DRAWN_MATRIX = 128, MODEL_HELD = 456, HELD_BYTES = 64, HELD_DATA = 48, SKIN = 3 };
static const float LIPS = 0.6f, OPENS = 0.12f;

typedef struct { int pieces, plain; uint32_t room; uint16_t lips[PAIRS][2]; } Kind;  // The lower lip's points and the upper one's.
static const Kind KINDS[] = {
  {21, 12, 4288, {{467, 484}, {523, 520}, {545, 549}, {574, 572}, {605, 595}}},
  {18, 14, 4256, {{484, 497}, {534, 533}, {556, 555}, {583, 581}, {619, 609}}},
};
typedef struct { uint32_t object, list, points, normals, places; const Kind *kind; uint32_t moved, moved_at; uint16_t index[MUZZLE], white[WHITES]; int whites; OwnKickBone bones[BONES]; } Face;

static uint8_t *at(uint32_t address) { return GUEST_BASE + (address & 0x3fffffffu); }
static uint32_t half(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static void put_half(uint8_t *p, int v) { p[0] = (uint8_t)(v >> 8), p[1] = (uint8_t)v; }
static void put_word(uint32_t address, uint32_t v) { v = __builtin_bswap32(v); memcpy(at(address), &v, 4); }

// The next strip of a list, past the setup before them: its number of corners, three indices each, or 0 at the end.
static uint32_t next_strip(const uint8_t *list, uint32_t size, uint32_t *here) {
  enum { SETS_CP = 0x08, SETS_XF = 0x10, STRIP = 0x99 };
  while (*here + 3 <= size && list[*here]) {
    if (list[*here] == SETS_CP) *here += 6;
    else if (list[*here] == SETS_XF) *here += 5 + 4 * (half(list + *here + 1) + 1);
    else return list[*here] == STRIP && *here + 3 + 6 * half(list + *here + 1) <= size ? half(list + *here + 1) : 0;
  }
  return 0;
}
// Matrices for more words than any list has: the chip leaves the rest of the list unread.
static void end_list(uint8_t *list) {
  static const uint8_t END[LIST_END] = {0x10, 0xff, 0xff, 0xff, 0x00};
  memcpy(list + MOST_LIST - LIST_END, END, sizeof END);
}
// The same triangles facing the other way. A strip with an odd number of corners is told from its end. One with an even number
// begins with its first corner twice, or no longer does. Twice around it is as it was. Returns its size, or 0 if it doesn't fit.
static uint32_t turn_around(const uint8_t *list, uint32_t size, uint8_t *to) {
  uint32_t here = 0, end = 0, count = next_strip(list, size, &here);
  if (!count) return 0;
  memcpy(to, list, end = here);
  for (; count; count = next_strip(list, size, &here)) {
    const uint8_t *corners = list + here + 3;
    const int twice = count > 3 && count & 1 && !memcmp(corners, corners + 6, 6);
    const uint32_t now = twice ? count - 1 : count & 1 ? count : count + 1;
    if (end + 3 + now * 6 > MOST_LIST - LIST_END) return 0;
    to[end] = list[here], put_half(to + end + 1, (int)now), end += 3;
    if (twice) memcpy(to + end, corners + 6, now * 6);
    else if (!(count & 1)) memcpy(to + end, corners, 6), memcpy(to + end + 6, corners, count * 6);
    else for (uint32_t i = 0; i < count; i++) memcpy(to + end + i * 6, corners + (count - 1 - i) * 6, 6);
    end += now * 6, here += 3 + count * 6;
  }
  memset(to + end, 0, MOST_LIST - end);
  end_list(to);
  return end;
}
// Changes a list on the commands thread, when all that was asked of the chip before is read.
typedef struct { uint8_t *to; const uint8_t *from; uint32_t size, kept; } Change;
static void change_list(void *what) {
  const Change *change = what;
  memcpy(change->to, change->from, change->size);
  if (change->kept) memset(at(change->kept), 0, KEPT);
}

static uint32_t piece_of(uint32_t object, int which) { return read_word(read_word(object + 36) + (uint32_t)which * 8 + 4); }
static uint32_t eye_points(uint32_t object, int which) { return read_word(read_word(read_word(object + 28) + (uint32_t)which * 8 + 4) + 4); }
static uint32_t kept_at(const Face *f) { return f->list + MOST_LIST; }

// The places in the picture that the white of his eyes has, and nothing else: from and to.
static const uint16_t WHITE[][2] = {{932, 939}, {965, 965}, {968, 968}, {972, 972}, {974, 978}, {1001, 1001}, {1024, 1025}, {1028, 1030}, {1072, 1078}, {1097, 1103}};
// What there is to know of a model: where its muzzle is, and its corners in order.
static int look(Face *f, uint32_t object) {
  f->object = 0, f->kind = 0, f->whites = 0;
  for (unsigned i = 0; i < sizeof KINDS / sizeof *KINDS; i++) if (read_word(object + 32) == (uint32_t)KINDS[i].pieces) f->kind = &KINDS[i];
  if (!f->kind || read_word(object + 24) != 3 || !in_memory(read_word(object + 28)) || !in_memory(read_word(object + 36)) || !in_memory(read_word(object + NODES_LIST))) return 0;
  const uint32_t plain = piece_of(object, f->kind->plain), smiles = piece_of(object, f->kind->plain + 1), skinned = read_word(read_word(object + 28) + SKINNED * 8 + 4);
  if (!in_memory(plain) || !in_memory(smiles) || !in_memory(skinned)) return 0;
  f->list = read_word(plain + 4), f->points = read_word(skinned + 4), f->normals = read_word(skinned + 12), f->places = read_word(skinned + 28);
  if (!in_memory(f->list) || !in_memory(f->points) || !in_memory(f->normals) || !in_memory(f->places)) return 0;
  const uint32_t list = read_word(smiles + 4), size = read_word(smiles + 8);
  const int changed = read_word(kept_at(f) + AT_MARK) == MARK;
  // Moved, with its old place not used yet: a state may have been saved then too.
  const int moved = !changed && list == f->list;
  if (changed || moved ? list != f->list : list <= f->list || list + size != f->list + f->kind->room) return 0;
  if (size > MOST_LIST || (moved && (size < MOST_LIST / 2 || size > MOST_LIST - LIST_END))) return 0;
  uint8_t used[8192 / 8] = {0};
  uint32_t here = 0, count;
  while ((count = next_strip(at(list), size, &here))) {
    for (uint32_t i = 0; i < count; i++) { const uint32_t index = half(at(list) + here + 3 + i * 6); if (index < 8192) used[index / 8] |= (uint8_t)(1 << index % 8); }
    here += 3 + count * 6;
  }
  int found = 0;
  for (uint32_t i = 0; i < 8192; i++) if (used[i / 8] >> i % 8 & 1) { if (found == MUZZLE) return 0; f->index[found++] = (uint16_t)i; }
  if (found != MUZZLE) return 0;
  if (!changed && !moved) {
    if (size > MOST_LIST - LIST_END || f->list + size > list) return 0;
    Change change = {at(f->list), at(list), size, 0};
    gx_run_on_graphics(change_list, &change);
    put_word(smiles + 4, f->list);
  }
  if (!changed) {
    enum { FRAMES = 4 };
    if (!moved || f->moved != f->list) f->moved = f->list, f->moved_at = gx_frame_number();
    f->object = object;  // Its place here is kept meanwhile.
    if (gx_frame_number() - f->moved_at < FRAMES) return 0;
    f->moved = 0;
    static uint8_t copy[MOST_LIST];
    memset(copy, 0, sizeof copy), memcpy(copy, at(list), size);
    for (uint32_t i = MOST_LIST - LIST_END; i < MOST_LIST; i++) if (copy[i]) return 0;
    end_list(copy);
    Change change = {at(f->list), copy, MOST_LIST, kept_at(f)};
    gx_run_on_graphics(change_list, &change);
    for (int i = 0; i < MUZZLE; i++) memcpy(at(kept_at(f) + AT_POINTS + (uint32_t)i * 6), at(f->points + f->index[i] * 6u), 6);
    put_word(smiles + 4, f->list), put_word(smiles + 8, MOST_LIST), put_word(kept_at(f) + AT_SIDE, 1), put_word(kept_at(f) + AT_OPEN, 0x7fffffff);
    put_word(kept_at(f) + AT_MARK, MARK);
  } else if (!at(f->list)[MOST_LIST - LIST_END]) end_list(at(f->list));  // From a state saved before the lists had an end.
  modern_kick_rest(read_word(object + NODES_LIST), f->bones);
  f->object = object;
  return 1;
}
static Face *face_of(uint32_t object) {
  static Face faces[3];
  static int next;
  if (!in_memory(object)) return 0;
  for (int i = 0; i < 3; i++) if (faces[i].object == object && read_word(kept_at(&faces[i]) + AT_MARK) == MARK) return &faces[i];
  int i = 0;
  while (i < 3 && faces[i].object != object) i++;
  if (i == 3) i = next, next = (next + 1) % 3;
  return look(&faces[i], object) ? &faces[i] : 0;
}

// His second picture, 512 by 512, in tiles of four squares of 4 by 4 points: two colours each and which one every point has.
enum { PICTURE = 512 };
static uint32_t picture_of(uint32_t model) {
  const uint32_t held = read_word(model + MODEL_HELD), data = in_memory(held) ? read_word(held + 8 + SKIN * HELD_BYTES + HELD_DATA) : 0;
  return in_memory(data) ? data : 0;
}
static uint32_t darker(uint32_t colour) {
  const int r = (int)(colour >> 11) * 255 / 31, g = (int)(colour >> 5 & 63) * 255 / 63, b = (int)(colour & 31) * 255 / 31;
  const int most = r > g ? (r > b ? r : b) : (g > b ? g : b), least = r < g ? (r < b ? r : b) : (g < b ? g : b);
  return most - least >= 70 ? colour : (colour >> 11) / 5 << 11 | (colour >> 5 & 63) / 6 << 5 | (colour & 31) / 8;
}
// His teeth, dark while his lips are together, or as they were.
static void set_teeth(const Face *f, uint32_t model, int dark) {
  enum { FIRST_X = 6, LAST_X = 23, FIRST_Y = 17, LAST_Y = 23 };
  const uint32_t kept = kept_at(f), data = picture_of(model);
  if (!data || (int)read_word(kept + AT_DARK) == dark) return;
  uint32_t count = 0;
  for (uint32_t y = FIRST_Y; y <= LAST_Y; y++) for (uint32_t x = FIRST_X; dark && x <= LAST_X; x++) {
    const uint32_t square = data + (y / 2 * (PICTURE / 8) + x / 2) * 32 + (y % 2 * 2 + x % 2) * 8;
    uint8_t *now = at(square);
    const uint32_t a = half(now), b = half(now + 2), to_a = darker(a), to_b = darker(b);
    if ((a == to_a && b == to_b) || count == MOST_TEETH) continue;
    put_word(kept + AT_TEETH + count * 12, square), memcpy(at(kept + AT_TEETH + count++ * 12 + 4), now, 8);
    // Which of the two is the greater says how the ones between them are made, so they stay in that order.
    const int over = (a > b) != (to_a > to_b);
    put_half(now, (int)(over ? to_b : to_a)), put_half(now + 2, (int)(over ? to_a : to_b));
    for (int i = 4; over && i < 8; i++) now[i] ^= 0x55;
  }
  if (dark && count < MOST_TEETH) put_word(kept + AT_TEETH + count * 12, 0);
  for (; !dark && count < MOST_TEETH && read_word(kept + AT_TEETH + count * 12); count++) memcpy(at(read_word(kept + AT_TEETH + count * 12)), at(kept + AT_TEETH + count * 12 + 4), 8);
  put_word(kept + AT_DARK, (uint32_t)dark);
}

static void set_mouth(const Face *f, int side, float open) {
  union { float value; uint32_t bits; } amount = {open};
  const uint32_t kept = kept_at(f);
  const int was = (int)read_word(kept + AT_SIDE);
  if (was == side && read_word(kept + AT_OPEN) == amount.bits) return;
  if (was != side) {
    static uint8_t turned_list[MOST_LIST];
    if (!turn_around(at(f->list), MOST_LIST, turned_list)) return;
    Change change = {at(f->list), turned_list, MOST_LIST, 0};
    gx_run_on_graphics(change_list, &change);
    for (int i = 0; i < MUZZLE; i++) { uint8_t *n = at(f->normals + f->index[i] * 3u); *n = (uint8_t)(*n == 0x80 ? 0x7f : -*n); }
  }
  for (int i = 0; i < MUZZLE; i++) {
    const uint8_t *from = at(kept + AT_POINTS + (uint32_t)i * 6), *lip = 0;
    for (int k = 0; k < PAIRS; k++) if (f->kind->lips[k][0] == f->index[i]) for (int j = 0; j < MUZZLE; j++) if (f->index[j] == f->kind->lips[k][1]) lip = at(kept + AT_POINTS + (uint32_t)j * 6);
    uint8_t *to = at(f->points + f->index[i] * 6u);
    for (int axis = 0; axis < 3; axis++) {
      float v = (int16_t)half(from + axis * 2);
      if (lip) v = mix(v, (int16_t)half(lip + axis * 2), LIPS * (1 - open));
      put_half(to + axis * 2, (int)lrintf(axis ? v : v * (float)side));
    }
  }
  put_word(kept + AT_SIDE, (uint32_t)side), put_word(kept + AT_OPEN, amount.bits);
}

// Two by two squares of plain gold in his second picture, where it is empty, and its middle for the white of his eyes.
enum { GOLD_X = 33, GOLD_Y = 7, GOLD_S = 544, GOLD_T = 128, GOLD = 0xe6c1 };
static void set_whites(Face *f, uint32_t model, int closed) {
  const uint32_t kept = kept_at(f);
  if (!f->whites) for (unsigned k = 0; k < sizeof WHITE / sizeof *WHITE; k++) for (uint16_t i = WHITE[k][0]; i <= WHITE[k][1]; i++) f->white[f->whites++] = i;
  if (closed) {
    const uint32_t data = picture_of(model);
    if (!data) return;
    for (uint32_t y = 0; y < 2; y++) for (uint32_t x = 0; x < 2; x++) for (uint32_t part = 0; part < 4; part++) {
      uint8_t *square = at(data + ((GOLD_Y + y) * (PICTURE / 8) + GOLD_X + x) * 32 + part * 8);
      put_half(square, GOLD), put_half(square + 2, GOLD), memset(square + 4, 0, 4);
    }
  }
  for (int i = 0; i < f->whites; i++) {
    uint8_t *now = at(f->places + f->white[i] * 4u), *was = at(kept + AT_WHITES + (uint32_t)i * 4);
    if (closed) memcpy(was, now, 4), put_half(now, GOLD_S), put_half(now + 2, GOLD_T);
    else memcpy(now, was, 4);
  }
}
static void set_eyes(Face *f, uint32_t model, int closed, float lower) {
  enum { CLOSED = 1, HAS_EYES = 2 };  // A state saved before the irises moved has them kept only if his eyes were closed.
  static const float DOWN = 26, OUT = 7, MIDDLE = 870, CURVE_Y = 0.00195f, CURVE_X = 0.0053f;
  const uint32_t kept = kept_at(f), was = read_word(kept + AT_CLOSED);
  if (f->kind->pieces != 18) return;
  if (!was) for (int eye = 0; eye < 2; eye++) memcpy(at(kept + AT_EYES + (uint32_t)eye * EYE * 6), at(eye_points(f->object, eye)), EYE * 6);
  if ((int)(was & CLOSED) != closed) set_whites(f, model, closed);
  for (int eye = 0; eye < 2; eye++) for (int i = 0; i < EYE; i++) {
    const uint8_t *from = at(kept + AT_EYES + (uint32_t)(eye * EYE + (closed ? 0 : i)) * 6);
    uint8_t *to = at(eye_points(f->object, eye) + (uint32_t)i * 6);
    const float x = (int16_t)half(from), y = (int16_t)half(from + 2), z = (int16_t)half(from + 4), low = y - DOWN * lower, wide = x + (x < 0 ? -OUT : OUT) * lower;
    put_half(to, (int)lrintf(wide)), put_half(to + 2, (int)lrintf(low));
    put_half(to + 4, (int)lrintf(z - CURVE_Y * ((MIDDLE - low) * (MIDDLE - low) - (MIDDLE - y) * (MIDDLE - y)) - CURVE_X * (wide * wide - x * x)));
  }
  put_word(kept + AT_CLOSED, HAS_EYES | (uint32_t)closed);
}

static uint32_t his;  // The model he was last drawn with.
static int side = 1, posed, wanted, smiles, shut, stays;
static float camera, above, parted, over, lower;  // How far over his face the camera is, and how far down his irises are for it.
float modern_face_camera(void) { return camera; }
float modern_face_camera_above(void) { return above; }
void modern_face_smiles(void) { smiles = 2; }
void modern_face_eyes_closed(void) { shut = 2; }
void modern_face_mouth_stays(void) { stays = 2; }

void modern_face_drawn(uint32_t world, uint32_t view) {
  const uint32_t model = read_word(world - DRAWN_MATRIX + DRAWN_MODEL);
  const Face *f = in_memory(model) ? face_of(read_word(model + MODEL_NODES)) : 0;
  const uint32_t pose = f ? read_word(model + MODEL_POSE) : 0;
  his = f && in_memory(pose) ? model : 0;
  if (!his) return;
  Turn to_view, head = around(point(0, 1, 0), 0);
  float place[3];
  for (uint32_t r = 0; r < 3; r++) {
    float to[4];
    for (uint32_t c = 0; c < 4; c++) {
      to[c] = c == 3 ? read_float(view + r * 16 + 12) : 0;
      for (uint32_t k = 0; k < 3; k++) to[c] += read_float(view + (r * 4 + k) * 4) * read_float(world + (k * 4 + c) * 4);
    }
    memcpy(to_view.m[r], to, sizeof to_view.m[r]), place[r] = to[3];
  }
  for (int bone = HEAD; bone >= 0; bone = f->bones[bone].parent) {
    const uint32_t turn = pose + (uint32_t)bone * POSE_FLOATS * 4 + 12;
    const float x = read_float(turn), y = read_float(turn + 4), z = read_float(turn + 8), w = read_float(turn + 12);
    head = times((Turn){{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)}, {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)}, {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}}, head);
  }
  // Towards the camera or away from it, as on the Xbox 360, where the side goes over as soon as it passes the middle. Here a
  // little later, so that it doesn't go to and fro.
  const Turn turns = times(head, back(rest_turn(&f->bones[HEAD])));
  const Point left = unit(turned(times(to_view, turns), point(1, 0, 0)));
  if (fabsf(left.z) > 0.03f) side = left.z > 0 ? 1 : -1;
  const Point from = turned(back(to_view), point(-place[0], -place[1], -place[2]));
  camera = atan2f(from.x, from.z), above = atan2f(from.y - 0.8f, hypotf(from.x, from.z));
  const Point face = unit(turned(back(turns), point(from.x, from.y - 0.8f, from.z)));
  over = face.z > 0 ? asinf(fmaxf(-1, fminf(1, face.y))) : 0;
}

void modern_face_pose(uint32_t model, float seconds) {
  posed = 0;
  if (!model || model != his || !modern_controls_on()) return;
  Face *f = face_of(read_word(model + MODEL_NODES));
  if (!f) return;
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  parted = towards(parted, wanted || smiles > 0, seconds / OPENS);
  lower = towards(lower, ease(0.05f, 0.6f, over), seconds * 5);
  set_mouth(f, stays > 0 ? 1 : side, parted), set_teeth(f, model, parted < 0.4f), set_eyes(f, model, shut > 0, lower);
  if (stays > 0) stays--;
  if (smiles > 0) smiles--;
  if (shut > 0) shut--;
  posed = 1;
}
uint32_t modern_face_shown(uint32_t shown, uint32_t first) {
  enum { PLAIN = 13, SMILES = 14 };
  if (!posed || first + SMILES > 31) return shown;
  posed = 0, wanted = shown >> (first + SMILES) & 1;
  return (shown & ~(3u << (first + PLAIN))) | 1u << (first + SMILES);
}

// The model's pieces have a number, more than 0 for those that take turns such as his hands, and the bits of what is shown start
// at `first`. The game asks about each when it draws him, and for his shadow it doesn't, so there he has all his hands at once.
enum { MODEL_SHOWN = 480, SHOWN_BITS = 4, SHOWN_FIRST = 8, SHOWN_ON = 12, PIECE_LOOKS = 28, LOOKS_NUMBER = 88 };
static uint32_t shadow_shows;
void modern_shadow_of(uint32_t model) {
  const int on = in_memory(model) && video_settings_frame_rate() > 30;
  shadow_shows = on && read_word(model + MODEL_SHOWN + SHOWN_ON) ? model + MODEL_SHOWN : 0;
}
int modern_shadow_hides(uint32_t piece) {
  if (!shadow_shows) return 0;
  const uint32_t looks = in_memory(piece) ? read_word(piece + PIECE_LOOKS) : 0, kind = in_memory(looks) ? read_word(looks) : 0;
  if (kind != 0x1ffff && kind != 0x3ffff && kind != 0x7ffff && kind != 0xfffff && kind != 0x1fffff) return 0;
  const uint32_t values = read_word(looks + 4);
  if (!in_memory(values) || !(read_word(values) & 0x80000000u)) return 0;
  const uint32_t number = read_word(values + LOOKS_NUMBER) & 0xff, bit = number + read_word(shadow_shows + SHOWN_FIRST);
  return number && (bit > 31 || !(read_word(shadow_shows + SHOWN_BITS) >> bit & 1));
}
