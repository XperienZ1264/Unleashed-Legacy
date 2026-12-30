// Taken rings for Sonic Unleashed's modern Sonic (modern_rings.h). On the Wii a ring he touches
// is gone at once. On the Xbox 360 it is counted at once too, but it stays by him for a moment,
// so that a row of them trails around him, and then flies to the ring of the counter, at the
// bottom left, which glows.
//
// While he boosts he takes rings from further away, as there (modern_rings_touched). The rest is
// only drawing: the game counts the ring, plays its sound and leaves its sparkles as always. The game draws all rings of a kind
// together, from a list of matrices it makes anew each frame, and these are added at the lists'
// ends just before, so they look the same. A list that is full leaves them out.
//
// The flight is worked out on the screen, so the camera's movement doesn't bend it: the ring
// goes straight to the counter while it comes near the camera, to be in front of everything,
// and as much smaller, to end up as large as the counter's ring.
#include <math.h>
#include <string.h>

#include "guest_memory.h"
#include "gx.h"
#include "modern_rings.h"
#include "pad_ps2.h"

enum { RINGS = 48, KINDS = 7, RING_MATRIX = 192, RING_KIND = 388, RING_SCALE = 392, MATRIX_BYTES = 48, PICTURE_GLOW = GX_EXTRA_OVER, GLOW_SIDE = 64 };
// Where each kind's matrices are in the game's object, and how many there are now: a 16-bit
// number, with the most there can be after it.
static const uint32_t matrices_at[KINDS] = {25616, 34912, 38832, 42752, 45104, 47072, 49040}, count_at[KINDS] = {31760, 35680, 39600, 43520, 45488, 47456, 49424};
// By him, and on the way; how soon a ring falls in with him, where it is then, and how it spins.
// They leave him one after another, APART at least, unless that would keep one LONGEST by him.
static const float STAY = 0.28f, APART = 0.06f, LONGEST = 0.8f, FLIGHT = 0.3f, FALL_IN = 0.16f, MIDDLE = 0.55f, AROUND = 0.42f, SPIN = 9;
// The counter's ring on the screen, from -1 to 1 each way, how large a ring gets there from its
// size a metre away, and how near the camera it ends.
static const float COUNTER_X = -0.8f, COUNTER_Y = -0.711f, COUNTER_SIZE = 0.12f, COUNTER_AWAY = 1.2f;
static const float RING_WIDTH = 0.45f;  // Around its middle, with some to spare.
static const float GLOW_SECONDS = 0.25f, GLOW_SIZE = 0.15f;  // The size, of half the screen's height.

typedef struct { float row[3][4]; } Matrix;
typedef struct {
  int kind;
  float age, stay, scale, spin;  // Not there from stay + FLIGHT on.
  float place[3], from[3], by[3];  // In the world; and from him, when taken and once by him.
  int leaving;                   // On its way, from here on the screen, this far and this large.
  float x, y, away, size;
} Ring;
static Ring rings[RINGS];
static int next_ring, started;
static uint32_t whose;
static float until_next;  // The soonest the next one may leave him, from now.
static float his[3], his_up[3] = {0, 1, 0}, since_drawn = 1, glowing = 1;
static int moving;  // The rings were updated since they were last drawn: the game isn't paused.

static uint32_t read_word(uint32_t address) {
  uint32_t word;
  memcpy(&word, GUEST_BASE + (address & 0x3fffffffu), 4);
  return __builtin_bswap32(word);
}
static uint32_t read_half(uint32_t address) {
  uint16_t half;
  memcpy(&half, GUEST_BASE + (address & 0x3fffffffu), 2);
  return __builtin_bswap16(half);
}
static float read_float(uint32_t address) {
  union { uint32_t bits; float value; } word = {read_word(address)};
  return word.value;
}
static void write_float(uint32_t address, float value) {
  union { float value; uint32_t bits; } word = {value};
  word.bits = __builtin_bswap32(word.bits);
  memcpy(GUEST_BASE + (address & 0x3fffffffu), &word.bits, 4);
}

static int there(const Ring *ring) { return started && ring->age < ring->stay + FLIGHT; }
static float smooth(float part) { return part <= 0 ? 0 : part >= 1 ? 1 : part * part * (3 - 2 * part); }

void modern_rings_sonic(uint32_t sonic) { whose = sonic; }
void modern_rings_sonic_at(uint32_t sonic, uint32_t world) {
  if (!sonic || sonic != whose) return;
  for (uint32_t i = 0; i < 3; i++) his[i] = read_float(world + i * 16 + 12), his_up[i] = read_float(world + i * 16 + 4);
  since_drawn = 0;
}

// On the Xbox 360 what takes things for him is a cylinder from his feet up, wider in his boost (its
// numbers 126 and 127), and a ring is a ball. Here it goes the way he has gone since the last frame.
static const float REACH = 0.75f, REACH_HIGH = 1, RING_BALL = 0.3f, LONGEST_WAY = 10;
static float reach_from[3], reach_to[3], since_reach = 1;
static int reaching;
void modern_rings_reach(int boosts, const float *place) {
  float way = 0;
  for (int i = 0; i < 3; i++) reach_from[i] = reach_to[i], reach_to[i] = place[i], way += (reach_to[i] - reach_from[i]) * (reach_to[i] - reach_from[i]);
  if (since_reach > 0.1f || way > LONGEST_WAY * LONGEST_WAY) memcpy(reach_from, reach_to, sizeof reach_from);  // He was put somewhere else.
  reaching = boosts, since_reach = 0;
}
int modern_rings_touched(uint32_t matrix) {
  if (!reaching || since_reach > 0.1f) return 0;
  float way[3], from[3], along = 0, most = 0, up = 0, away = 0;
  for (uint32_t i = 0; i < 3; i++) way[i] = reach_to[i] - reach_from[i], from[i] = read_float(matrix + i * 16 + 12) - reach_from[i], along += way[i] * from[i], most += way[i] * way[i];
  const float part = most > 0 ? fmaxf(0, fminf(1, along / most)) : 1;
  for (int i = 0; i < 3; i++) from[i] -= way[i] * part, up += from[i] * his_up[i];
  for (int i = 0; i < 3; i++) from[i] -= his_up[i] * up, away += from[i] * from[i];
  const float over = fmaxf(0, fmaxf(-up, up - REACH_HIGH)), beside = fmaxf(0, sqrtf(away) - REACH);
  return over * over + beside * beside < RING_BALL * RING_BALL;
}

void modern_rings_taken(uint32_t ring) {
  uint32_t kind = read_word(ring + RING_KIND);
  if (!modern_controls_on() || since_drawn > 0.1f || kind >= KINDS) return;  // Not Sonic's, or not modern.
  if (!started) {
    for (int i = 0; i < RINGS; i++) rings[i].age = LONGEST + FLIGHT;
    started = 1;
  }
  int number = next_ring++ % RINGS;
  Ring *taken = &rings[number];
  // Each has its own place around him, a golden angle from the last, so they are apart.
  float angle = (float)number * 2.399963f;
  memset(taken, 0, sizeof *taken);
  taken->stay = fminf(fmaxf(STAY, until_next), LONGEST);
  until_next = taken->stay + APART;
  taken->kind = (int)kind, taken->scale = read_float(ring + RING_SCALE), taken->spin = angle;
  for (uint32_t i = 0; i < 3; i++) taken->from[i] = read_float(ring + RING_MATRIX + i * 16 + 12) - his[i];
  taken->by[0] = cosf(angle) * AROUND, taken->by[1] = MIDDLE + sinf(angle * 1.7f) * 0.25f, taken->by[2] = sinf(angle) * AROUND;
}

void modern_rings_update(float seconds) {
  if (seconds < 0 || seconds > 0.1f) seconds = 0.1f;
  since_drawn += seconds, since_reach += seconds;
  moving = 1;
  glowing += seconds;
  until_next -= seconds;
  for (int i = 0; i < RINGS; i++) {
    if (!there(&rings[i])) continue;
    rings[i].age += seconds;
    if (!there(&rings[i])) glowing = 0;
  }
}

void modern_rings_forget(void) {
  started = 0;
  glowing = GLOW_SECONDS;
}

int modern_rings_flying(void) {
  for (int i = 0; i < RINGS; i++) if (there(&rings[i])) return 1;
  return started && glowing < GLOW_SECONDS;
}

// A soft disc with a brighter ring in it, over the counter's.
static void draw_glow(const float *lens) {
  static int made;
  if (!made) {
    static uint8_t rgba[GLOW_SIDE * GLOW_SIDE * 4];
    for (int y = 0; y < GLOW_SIDE; y++) {
      for (int x = 0; x < GLOW_SIDE; x++) {
        float r = hypotf((float)x + 0.5f - GLOW_SIDE / 2, (float)y + 0.5f - GLOW_SIDE / 2) / (GLOW_SIDE / 2);
        float edge = r < 1 ? 1 - r * r : 0, light = edge * (0.45f + 0.55f * expf(-(r - 0.42f) * (r - 0.42f) / 0.02f));
        uint8_t *pixel = &rgba[(y * GLOW_SIDE + x) * 4];
        pixel[0] = 255, pixel[1] = 226, pixel[2] = 130, pixel[3] = (uint8_t)(255 * light);
      }
    }
    gx_extra_picture(PICTURE_GLOW, GLOW_SIDE, GLOW_SIDE, rgba);
    made = 1;
  }
  static const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  Vertex vertices[6];
  memset(vertices, 0, sizeof vertices);
  float part = glowing / GLOW_SECONDS, size = GLOW_SIZE * (1 + 0.35f * part);
  for (int i = 0; i < 6; i++) {
    Vertex *v = &vertices[i];
    v->position[0] = (COUNTER_X / lens[0] + corner[i][0] * size / lens[1]) * COUNTER_AWAY;
    v->position[1] = (COUNTER_Y + corner[i][1] * size) / lens[1] * COUNTER_AWAY;
    v->position[2] = -COUNTER_AWAY;
    v->uv[0][0] = (corner[i][0] + 1) / 2, v->uv[0][1] = (corner[i][1] + 1) / 2;
    v->color[0][0] = v->color[0][1] = v->color[0][2] = 1, v->color[0][3] = 1 - part;
  }
  gx_extra_draw(PICTURE_GLOW, vertices, 6);
}

// Where a ring is seen from the camera, how it is turned there and its size.
static void place_ring(Ring *ring, const Matrix *view, const float *lens, float *seen, float *turn, float *scale) {
  float near_him = smooth(ring->age / FALL_IN);
  for (int i = 0; i < 3; i++) ring->place[i] = his[i] + ring->from[i] + (ring->by[i] - ring->from[i]) * near_him;
  for (int i = 0; i < 3; i++) seen[i] = view->row[i][0] * ring->place[0] + view->row[i][1] * ring->place[1] + view->row[i][2] * ring->place[2] + view->row[i][3];
  *scale = ring->scale;
  *turn = ring->spin + ring->age * SPIN;
  if (ring->age < ring->stay) return;
  if (!ring->leaving) {
    ring->leaving = 1;
    ring->away = fmaxf(-seen[2], 0.5f);
    ring->x = seen[0] * lens[0] / ring->away, ring->y = seen[1] * lens[1] / ring->away, ring->size = ring->scale / ring->away;
  }
  float part = (ring->age - ring->stay) / FLIGHT, gone = part * part * (2 - part);  // Slow to leave him.
  float away = ring->away * powf(COUNTER_AWAY / ring->away, sqrtf(gone)), x = ring->x + (COUNTER_X - ring->x) * gone, y = ring->y + (COUNTER_Y - ring->y) * gone;
  seen[0] = x * away / lens[0], seen[1] = y * away / lens[1], seen[2] = -away;
  *scale = (ring->size + (COUNTER_SIZE - ring->size) * gone) * away;
  // It turns to face the camera, by the shorter way to a half turn.
  float start = ring->spin + ring->stay * SPIN;
  start = remainderf(start, 3.14159265f);
  *turn = start * (1 - smooth(part * 2.5f));
}

void modern_rings_draw(uint32_t list, uint32_t view_at) {
  Matrix view;
  for (uint32_t i = 0; i < 12; i++) view.row[i / 4][i % 4] = read_float(view_at + i * 4);
  gx_extra_draw(PICTURE_GLOW, 0, 0);  // To know the camera's lens.
  float lens[2];
  if (!gx_extra_lens(lens)) lens[0] = 1.3f, lens[1] = 1.73f;
  float balls[GX_KEPT_SHARP][4];
  int sharp = 0;
  _Static_assert(RINGS <= GX_KEPT_SHARP, "every ring has a ball");
  for (int i = 0; i < RINGS; i++) {
    Ring *ring = &rings[i];
    if (!there(ring)) continue;
    uint32_t count = read_half(list + count_at[ring->kind]), most = read_half(list + count_at[ring->kind] + 2);
    float seen[3], turn, scale;
    place_ring(ring, &view, lens, seen, &turn, &scale);
    memcpy(balls[sharp], seen, sizeof seen), balls[sharp++][3] = scale * RING_WIDTH;  // The boost's blur is of what stays behind.
    if (count >= most) continue;
    // By him it spins upright in the world; on its way, upright on the screen.
    float c = cosf(turn) * scale, s = sinf(turn) * scale;
    float turned[3][3] = {{c, 0, s}, {0, scale, 0}, {-s, 0, c}};
    uint32_t matrix = list + matrices_at[ring->kind] + count * MATRIX_BYTES;
    for (int row = 0; row < 3; row++) {
      for (int column = 0; column < 3; column++) {
        float value = turned[row][column];
        if (ring->leaving) value = view.row[0][row] * turned[0][column] + view.row[1][row] * turned[1][column] + view.row[2][row] * turned[2][column];
        write_float(matrix + (uint32_t)(row * 16 + column * 4), value);
      }
      float place = ring->place[row];
      if (ring->leaving) place = view.row[0][row] * (seen[0] - view.row[0][3]) + view.row[1][row] * (seen[1] - view.row[1][3]) + view.row[2][row] * (seen[2] - view.row[2][3]);
      write_float(matrix + (uint32_t)(row * 16 + 12), place);
    }
    uint16_t more = __builtin_bswap16((uint16_t)(count + 1));
    memcpy(GUEST_BASE + ((list + count_at[ring->kind]) & 0x3fffffffu), &more, 2);
  }
  if (sharp) gx_extra_keep_sharp((const float (*)[4])balls, sharp);
  if (glowing < GLOW_SECONDS && moving) draw_glow(lens);  // It would go over the pause menu.
  moving = 0;
}
