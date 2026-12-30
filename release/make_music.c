// The installer's music, written and played here: every note and every sound of it is made by
// this program, and nothing comes out of a game or of anybody's recording.
//
//   make_music <file.wav>
//
// "Around the World": 40 bars in D that go round without a seam. It begins at night, with an
// electric piano, a bass and a far bell, and the sun comes up: drums, a plucked figure that
// runs along, and a lead over them. The last bars let go again, back to the night.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RATE = 32000, BARS = 40, STEPS = 16 };
#define TEMPO 124.0
#define TAU 6.283185307179586
static const double STEP = 60 / TEMPO / 4;
static int length;
static float *dry[2], *far[2], *under[2];  // Heard as it is, sent to the room as well, and giving way to the kick drum.

static double pitch(double note) { return 440 * pow(2, (note - 69) / 12); }
static double limit(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static uint32_t seed = 2463534242u;
static double noise(void) { seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; return seed / 2147483648.0 - 1; }
static double bend(double t, double dt) {  // Takes the edge off a saw's jump, which would ring otherwise.
  if (t < dt) { t /= dt; return t + t - t * t - 1; }
  if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
  return 0;
}
static double saw(double *at, double hz) {
  const double dt = hz / RATE, v = 2 * *at - 1 - bend(*at, dt);
  *at += dt, *at -= floor(*at);
  return v;
}
// It ends where it begins: what is still sounding at the end goes on over the start.
static void put(float **into, int at, double value, double side) {
  at = ((at % length) + length) % length;
  into[0][at] += (float)(value * sqrt(0.5 * (1 - side))), into[1][at] += (float)(value * sqrt(0.5 * (1 + side)));
}
static int when(double bar, double step) { return (int)((bar * STEPS + step) * STEP * RATE + 0.5); }

typedef struct { double low, band; } Filter;
static double through(Filter *f, double in, double hz, double q) {  // What is under hz.
  const double g = tan(3.14159265 * limit(hz, 20, RATE * 0.45) / RATE), k = 1 / q, a = 1 / (1 + g * (g + k)), high = (in - (g + k) * f->band - f->low) * a;
  const double band = g * high + f->band, low = g * band + f->low;
  f->band = g * high + band, f->low = g * band + low;
  return low;
}

// ---- The instruments. at: a sample; steps: how long it is held; loud: 0 to 1.
static void keys(int at, double note, double steps, double loud, double side) {
  const double hz = pitch(note), held = steps * STEP;
  for (int i = 0; i < (int)((held + 0.35) * RATE); i++) {
    const double t = (double)i / RATE, end = t > held ? exp(-(t - held) * 14) : 1, body = exp(-t * 1.5) * end * fmin(1, t * 400);
    const double tine = 1.5 * exp(-t * 5) * loud * sin(TAU * hz * t), bell = 0.12 * exp(-t * 14) * sin(TAU * hz * 14 * t) * (hz * 14 < RATE / 2);
    const double v = (sin(TAU * hz * t + tine) + bell) * body * loud, sway = side + 0.35 * sin(TAU * 4.1 * (at + i) / RATE);
    put(under, at + i, v * 0.8, limit(sway, -1, 1)), put(far, at + i, v * 0.22, side);
  }
}
static void pad(int at, double note, double steps, double loud, double bright) {
  double phase[4];
  Filter left = {0}, right = {0};
  for (int k = 0; k < 4; k++) phase[k] = fabs(noise());
  const double held = steps * STEP, hz = pitch(note);
  for (int i = 0; i < (int)((held + 0.7) * RATE); i++) {
    const double t = (double)i / RATE, v = loud * fmin(1, t / 0.35) * (t > held ? limit(1 - (t - held) / 0.7, 0, 1) : 1);
    const double a = saw(&phase[0], hz * 0.9965) + saw(&phase[1], hz * 1.002), b = saw(&phase[2], hz * 0.998) + saw(&phase[3], hz * 1.0038);
    const double open = bright * (1 + 0.25 * sin(TAU * 0.13 * t));
    const double l = through(&left, a, open, 0.8) * v, r = through(&right, b, open, 0.8) * v;
    put(under, at + i, l, -0.8), put(under, at + i, r, 0.8), put(far, at + i, (l + r) * 0.3, 0);
  }
}
static void bass(int at, double note, double steps, double loud) {
  double phase = 0;
  Filter f = {0};
  const double held = steps * STEP * 0.92, hz = pitch(note);
  for (int i = 0; i < (int)((held + 0.05) * RATE); i++) {
    const double t = (double)i / RATE, v = loud * fmin(1, t * 500) * (t > held ? limit(1 - (t - held) / 0.05, 0, 1) : 1);
    put(under, at + i, (through(&f, saw(&phase, hz), 220 + 900 * exp(-t * 9), 1.1) * 0.7 + 0.75 * sin(TAU * hz * t)) * v, 0);
  }
}
static void pluck(int at, double note, double loud, double side, double open) {
  double phase = 0, other = 0.4;
  Filter f = {0};
  const double hz = pitch(note);
  for (int i = 0; i < (int)(0.4 * RATE); i++) {
    const double t = (double)i / RATE, v = loud * fmin(1, t * 900) * exp(-t * 9) * limit((0.4 - t) * 20, 0, 1);
    const double s = through(&f, saw(&phase, hz) + 0.7 * saw(&other, hz * 1.005), 300 + open * exp(-t * 11), 1.6) * v;
    put(under, at + i, s, side), put(far, at + i, s * 0.3, -side);
  }
}
static void bell(int at, double note, double loud, double side) {
  const double hz = pitch(note);
  for (int i = 0; i < (int)(1.8 * RATE); i++) {
    const double t = (double)i / RATE, v = loud * fmin(1, t * 300) * exp(-t * 2.6) * limit((1.8 - t) * 5, 0, 1);
    const double s = sin(TAU * hz * t + 1.1 * exp(-t * 6) * sin(TAU * hz * 3.5 * t)) * v;
    put(dry, at + i, s * 0.6, side), put(far, at + i, s * 0.6, -side);
  }
}
// The one that sings. It comes to its note from the one before, and trembles when it is held.
static void lead(int at, double from, double note, double steps, double loud) {
  double phase[3] = {0, 0.3, 0.6};
  Filter f = {0};
  const double held = steps * STEP * 0.94;
  for (int i = 0; i < (int)((held + 0.12) * RATE); i++) {
    const double t = (double)i / RATE, v = loud * fmin(1, t * 90) * (0.82 + 0.18 * exp(-t * 6)) * (t > held ? limit(1 - (t - held) / 0.12, 0, 1) : 1);
    const double hz = pitch(note + (from - note) * exp(-t * 55) + 0.22 * limit((t - 0.18) * 4, 0, 1) * sin(TAU * 5.6 * t));
    const double s = saw(&phase[0], hz) + 0.75 * saw(&phase[1], hz * 1.006) + 0.5 * saw(&phase[2], hz * 0.5);
    const double out = tanh(through(&f, s, 1500 + 1900 * exp(-t * 7) + hz, 0.9) * 1.3) * v;
    put(dry, at + i, out, 0.05), put(far, at + i, out * 0.4, 0);
  }
}

static double *pressed;  // How much the kick drum holds the rest down.
static void kick(int at, double loud) {
  double turn = 0;
  for (int i = 0; i < (int)(0.32 * RATE); i++) {
    const double t = (double)i / RATE;
    turn += (46 + 130 * exp(-t * 34)) / RATE;
    put(dry, at + i, loud * (sin(TAU * turn) * exp(-t * 9) + 0.25 * noise() * exp(-t * 300)) * limit((0.32 - t) * 30, 0, 1), 0);
    const int k = (at + i) % length;
    pressed[k] = fmax(pressed[k], loud * exp(-t * 11));
  }
}
static void snare(int at, double loud) {
  Filter f = {0};
  for (int i = 0; i < (int)(0.24 * RATE); i++) {
    const double t = (double)i / RATE, n = noise(), s = loud * ((n - through(&f, n, 1300, 0.7)) * exp(-t * 17) * 0.8 + sin(TAU * 188 * t) * exp(-t * 26) * 0.7) * limit((0.24 - t) * 30, 0, 1);
    put(dry, at + i, s, 0), put(far, at + i, s * 0.25, 0);
  }
}
static void hat(int at, double loud, double lasts, double side) {
  Filter f = {0};
  for (int i = 0; i < (int)(lasts * 5 * RATE); i++) {
    const double t = (double)i / RATE, n = noise();
    put(dry, at + i, loud * (n - through(&f, n, 7500, 0.8)) * exp(-t / lasts), side);
  }
}
static void crash(int at, double loud) {
  Filter f = {0};
  for (int i = 0; i < (int)(2.2 * RATE); i++) {
    const double t = (double)i / RATE, n = noise(), s = loud * (n - through(&f, n, 4200, 0.7)) * exp(-t * 2.2) * limit((2.2 - t) * 4, 0, 1);
    put(dry, at + i, s, 0.3 * sin(t * 7)), put(far, at + i, s * 0.3, 0);
  }
}
static void rise(int at, double steps, double loud) {  // Wind before the drums come in.
  Filter f = {0};
  const double held = steps * STEP;
  for (int i = 0; i < (int)(held * RATE); i++) {
    const double t = (double)i / RATE / held, n = noise(), s = loud * t * t * (through(&f, n, 300 + 6500 * t * t, 2.2));
    put(dry, at + i, s, 0.5 * sin(t * 9)), put(far, at + i, s * 0.4, 0);
  }
}

// ---- The song. D is 62.
typedef struct { int root, notes[4]; } Chord;
enum { D, A, Bm, G, Em, Fsm, Asus };
static const Chord chords[] = {
  [D] = {38, {62, 66, 69, 76}}, [A] = {33, {61, 64, 69, 71}}, [Bm] = {35, {62, 66, 71, 73}}, [G] = {31, {62, 67, 71, 74}},
  [Em] = {40, {64, 67, 71, 74}}, [Fsm] = {30, {61, 66, 69, 76}}, [Asus] = {33, {62, 64, 69, 74}},
};
static const uint8_t song[BARS] = {
  Bm, G, D, A,  Bm, G, Em, Asus,                // Night.
  D, A, Bm, G,  D, A, G, Asus,                  // The sun comes up.
  D, Fsm, G, A,  Bm, Fsm, G, Asus,              // Running.
  D, Fsm, G, A,  Bm, G, Em, A,                  // And over the sea.
  G, A, Bm, D,  G, Em, Asus, A,                 // Down to the night again.
};
typedef struct { double at, steps; int note; } Note;  // From the part's beginning, in steps.
static const Note rises[] = {  // Bars 8 to 15: short calls, with room between them.
  {0, 3, 69}, {3, 3, 74}, {6, 6, 73}, {12, 4, 71},  {16, 6, 69}, {22, 2, 64}, {24, 6, 66},
  {32, 3, 66}, {35, 3, 71}, {38, 6, 73}, {44, 4, 74},  {48, 10, 71},
  {64, 3, 69}, {67, 3, 74}, {70, 6, 76}, {76, 4, 78},  {80, 6, 76}, {86, 2, 73}, {88, 6, 69},
  {96, 3, 71}, {99, 3, 74}, {102, 4, 79}, {106, 4, 78}, {110, 2, 74},  {112, 14, 76},
};
static const Note runs[] = {  // Bars 16 to 23, and again to 31 a little higher at its end.
  {0, 6, 78}, {6, 2, 76}, {8, 4, 74}, {12, 4, 69},  {16, 6, 73}, {22, 6, 76}, {28, 4, 73},
  {32, 6, 74}, {38, 2, 76}, {40, 4, 78}, {44, 4, 79},  {48, 8, 76}, {56, 3, 73}, {59, 5, 69},
  {64, 6, 78}, {70, 2, 79}, {72, 4, 81}, {76, 4, 78},  {80, 6, 76}, {86, 6, 73}, {92, 4, 69},
  {96, 4, 71}, {100, 4, 74}, {104, 4, 79}, {108, 4, 78},  {112, 12, 76},
};
static const Note over[] = {
  {0, 6, 78}, {6, 2, 76}, {8, 4, 74}, {12, 4, 69},  {16, 6, 73}, {22, 6, 76}, {28, 4, 81},
  {32, 6, 79}, {38, 2, 78}, {40, 4, 74}, {44, 4, 71},  {48, 8, 73}, {56, 3, 76}, {59, 5, 81},
  {64, 6, 83}, {70, 2, 81}, {72, 4, 78}, {76, 4, 74},  {80, 6, 79}, {86, 6, 78}, {92, 4, 74},
  {96, 4, 76}, {100, 4, 79}, {104, 4, 83}, {108, 4, 81},  {112, 14, 81},
};
static void sing(int bar, const Note *notes, int count, double loud) {
  for (int i = 0; i < count; i++) {
    const int close = i && notes[i].at - notes[i - 1].at - notes[i - 1].steps < 0.5;
    lead(when(bar, notes[i].at), close ? notes[i - 1].note : notes[i].note - 1, notes[i].note, notes[i].steps, loud);
  }
}
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

static void play(void) {
  static const int figure[16] = {0, 2, 1, 3, 2, 1, 0, 2, 1, 3, 2, 0, 1, 2, 3, 1};
  for (int bar = 0; bar < BARS; bar++) {
    const Chord *c = &chords[song[bar]];
    const int part = bar / 8, in = bar % 8, night = part == 0 || part == 4;
    // The chords: long at night, and off the beat once it runs.
    for (int k = 0; k < 4; k++) {
      pad(when(bar, 0), c->notes[k] - (k == 3 ? 12 : 0), STEPS, night ? 0.05 : 0.042, night ? 700 + (part ? 0 : 60 * in) : part == 1 ? 1300 + 90 * in : 2300);
      const double side = -0.45 + 0.3 * k;
      if (night) keys(when(bar, 0) + k * RATE / 90, c->notes[k], 7, 0.17, side), keys(when(bar, 10) + k * RATE / 120, c->notes[k], 5, 0.11, side);
      else {
        static const double hits[] = {0, 3, 6, 10, 13};
        for (int h = 0; h < 5; h++) keys(when(bar, hits[h]), c->notes[k], h == 3 ? 2.5 : 1.6, h ? 0.10 : 0.14, side);
      }
    }
    // The bass.
    if (night) {
      bass(when(bar, 0), c->root, 10, 0.24), bass(when(bar, 10), c->root + 12, 2, 0.13), bass(when(bar, 12), c->root + 7, 4, 0.17);
    } else for (int s = 0; s < STEPS; s += 2)
      bass(when(bar, s), c->root + (s % 8 == 6 ? 12 : s == 12 && part > 1 ? 7 : 0), part == 1 ? 1.6 : 1.9, s % 4 ? 0.24 : 0.2);
    // The figure that runs along, further open as the day goes on.
    if (part || in >= 4) for (int s = 0; s < STEPS; s++) {
      if (night && s % 2) continue;
      const double open = part == 0 ? 500 + 250 * (in - 4) : part == 1 ? 1500 + 200 * in : part == 4 ? 1800 - 190 * in : 3400;
      pluck(when(bar, s), c->notes[figure[s]] + (part > 1 && s % 8 == 3 ? 24 : 12), (s % 4 ? 0.075 : 0.1) * (part == 4 ? 1 - 0.09 * in : 1), s % 2 ? 0.55 : -0.55, open);
    }
    // A far bell answers.
    if (night) bell(when(bar, 6), c->notes[in % 2 ? 2 : 3] + 12, 0.075, in % 2 ? 0.5 : -0.5), bell(when(bar, 9), c->notes[in % 2 ? 1 : 2] + 12, 0.05, in % 2 ? -0.3 : 0.3);
    // The drums.
    if (part >= 1 && part <= 3) {
      const int last = in == 7;
      for (int s = 0; s < STEPS; s++) {
        if (s % 4 == 0 || (part > 1 && s == 14 && in % 2)) if (!(last && s == 12)) kick(when(bar, s), s % 4 ? 0.4 : 0.55);
        if (s % 8 == 4 && (part > 1 || in >= 4)) snare(when(bar, s), 0.36);
        hat(when(bar, s), (s % 4 == 2 ? 0.12 : s % 2 ? 0.035 : 0.06) * (part > 1 ? 1 : 0.8), s % 4 == 2 && part > 1 ? 0.06 : 0.018, s % 2 ? 0.35 : -0.25);
        if (last && s >= 10 && s != 12) snare(when(bar, s), 0.1 + 0.035 * (s - 10));
      }
    } else if (part == 4 && in < 4) {  // Only a pulse is left, and then not that.
      for (int s = 0; s < STEPS; s += 4) kick(when(bar, s), 0.36 - 0.05 * in), hat(when(bar, s + 2), 0.07 - 0.014 * in, 0.03, 0.2);
    }
    if (in == 0 && !night) crash(when(bar, 0), 0.16);
    if (part == 4 && !in) crash(when(bar, 0), 0.12);
    if (part == 0 && in == 7) rise(when(bar, 0), 16, 0.22);
  }
  sing(8, rises, COUNT(rises), 0.15), sing(16, runs, COUNT(runs), 0.17), sing(24, over, COUNT(over), 0.17);
}

// The room: eight echoes that feed one another, twice round the song so that the end is in the start.
static void room(void) {
  static const int size[8] = {1117, 1361, 1543, 1789, 1999, 2221, 2437, 2693};
  static float line[8][2693];
  int at[8] = {0};
  double damp[8] = {0};
  for (int i = 0; i < 2 * length; i++) {
    double out[8], sum = 0;
    for (int k = 0; k < 8; k++) damp[k] += 0.42 * (line[k][at[k]] - damp[k]), out[k] = damp[k] * 0.86, sum += out[k];
    const int n = i % length;
    for (int k = 0; k < 8; k++) {
      line[k][at[k]] = (float)(out[k] - sum / 4 + far[k & 1][n] * 0.5);
      at[k] = (at[k] + 1) % size[k];
    }
    if (i >= length) for (int side = 0; side < 2; side++) dry[side][n] += (float)(0.55 * (out[side] - out[side + 2] + out[side + 4] - out[side + 6]));
  }
}

int main(int count, char **words) {
  if (count != 2) return fprintf(stderr, "make_music <file.wav>\n"), 1;
  length = when(BARS, 0);
  for (int i = 0; i < 2; i++) dry[i] = calloc(length, 4), far[i] = calloc(length, 4), under[i] = calloc(length, 4);
  pressed = calloc(length, sizeof *pressed);
  play();
  for (int i = 0; i < length; i++) for (int s = 0; s < 2; s++) dry[s][i] += (float)(under[s][i] * (1 - 0.75 * pressed[i]));
  room();
  double most = 0;
  int16_t *out = malloc((size_t)length * 4);
  for (int turn = 0; turn < 2; turn++) for (int i = 0; i < length; i++) for (int s = 0; s < 2; s++) {
    const double v = tanh(dry[s][i] * 1.15);  // Peaks lean over instead of breaking.
    if (!turn) most = fmax(most, fabs(v));
    else out[i * 2 + s] = (int16_t)lrint(v / most * 0.85 * 32767);
  }
  FILE *file = fopen(words[1], "wb");
  if (!file) return perror(words[1]), 1;
  const uint32_t bytes = (uint32_t)length * 4, all = bytes + 36, kind = 16, rate = RATE, second = RATE * 4;
  const uint16_t plain = 1, sides = 2, frame = 4, bits = 16;
  fwrite("RIFF", 1, 4, file), fwrite(&all, 4, 1, file), fwrite("WAVEfmt ", 1, 8, file), fwrite(&kind, 4, 1, file), fwrite(&plain, 2, 1, file), fwrite(&sides, 2, 1, file);
  fwrite(&rate, 4, 1, file), fwrite(&second, 4, 1, file), fwrite(&frame, 2, 1, file), fwrite(&bits, 2, 1, file), fwrite("data", 1, 4, file), fwrite(&bytes, 4, 1, file);
  fwrite(out, 4, (size_t)length, file);
  return fclose(file) ? 1 : 0;
}
