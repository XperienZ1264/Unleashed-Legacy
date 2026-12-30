// Surround sound for ordinary headphones. In its surround setting a game mixes four
// channels, front and rear, and only at the end folds the rear pair into the front one for a
// Dolby Pro Logic II decoder: 3 ms late, and with the right one upside down. Headphones have
// no decoder, so that is heard as odd phases and not as a place. Here the four channels are
// taken before they're folded, so nothing has to be decoded or guessed.
//
// Each pair is heard as two loudspeakers, 30 degrees to the front and 110 to the rear. The
// head is a sphere: the far ear hears a sound later (Woodworth's formula) and duller (Brown
// and Duda, "A structural model for binaural sound synthesis", 1998). No measured data.
//
// As the loudspeakers stand symmetrically, what a pair has in common and what differs between
// its sides each need a single filter, not one for each ear. The front pair's common part
// goes through untouched, so voices and music keep their sound. The rear is given the color
// that tells back from front: more around 1 kHz, less above 3 kHz (Blauert's bands).
#include <complex.h>
#include <math.h>
#include <string.h>

#include "binaural.h"

#define TAPS 64
#define EARLY 8        // Samples of delay, for the part of a filter that comes before its peak.
#define POINTS 512     // Of the frequency response each filter is made from.
#define RATE 32000.0
#define HEAD_TIME (0.0875 / 343.0)  // Seconds for sound to go the head's radius.
#define FRONT_ANGLE 30.0
#define REAR_ANGLE 110.0
#define REAR_LEVEL 1.5  // Decibels, for what its color takes away.
#define MOST_WIDTH 1.1  // The sides' part never gets louder than this, where the sphere would make it.

static const double pi = 3.14159265358979323846;

enum { FRONT_SIDES, REAR_COMMON, REAR_SIDES, FILTERS };
static float filters[FILTERS][TAPS];  // Last tap first, as the samples lie in memory.
static float past[FILTERS + 1][TAPS - 1 + BINAURAL_SAMPLES];
static int ready;

// How the sphere dulls a sound that comes from this angle off the ear's own axis.
static double complex shadow(double w, double angle) {
  double alpha = 1.05 + 0.95 * cos(angle * 180.0 / 150.0 * pi / 180.0);
  return (1.0 + I * alpha * w * HEAD_TIME / 2.0) / (1.0 + I * w * HEAD_TIME / 2.0);
}

// What the sides' difference is multiplied by, beside the common part left as it is.
static double complex sides(double w, double angle) {
  double from_middle = (angle > 90.0 ? 180.0 - angle : angle) * pi / 180.0;
  double later = HEAD_TIME * (from_middle + sin(from_middle));
  double complex near = shadow(w, fabs(90.0 - angle)), far = shadow(w, 90.0 + (angle > 90.0 ? 180.0 - angle : angle)) * cexp(-I * w * later);
  double complex ratio = (near - far) / (near + far);
  double size = cabs(ratio);
  return ratio / pow(1.0 + pow(size / MOST_WIDTH, 4.0), 0.25);
}

// One bell in the rear's color, in decibels, by octaves from its middle.
static double bell(double hz, double middle, double octaves, double decibels) {
  double away = log2((hz + 1.0) / middle) / octaves;
  return decibels * exp(-away * away);
}

static double rear_color(double hz) {
  double decibels = REAR_LEVEL + bell(hz, 1100.0, 0.9, 1.5) + bell(hz, 4200.0, 0.8, -6.0) + bell(hz, 9000.0, 0.6, -5.0) - 2.0 / (1.0 + pow(3000.0 / (hz + 1.0), 4.0));
  return pow(10.0, decibels / 20.0);
}

static void make_filters(void) {
  for (int which = 0; which < FILTERS; which++) {
    double made[TAPS], windows[TAPS], total = 0, room = 0;
    for (int tap = 0; tap < TAPS; tap++) {
      double sum = 0;
      for (int point = 0; point <= POINTS / 2; point++) {
        double hz = point * RATE / POINTS, w = 2.0 * pi * hz;
        double complex response = which == FRONT_SIDES ? sides(w, FRONT_ANGLE) : rear_color(hz) * (which == REAR_SIDES ? sides(w, REAR_ANGLE) : 1.0);
        double complex turned = response * cexp(I * w * (tap - EARLY) / RATE);
        sum += creal(turned) * (point && point < POINTS / 2 ? 2.0 : 1.0);
      }
      double window = tap < EARLY ? 0.5 - 0.5 * cos(pi * (tap + 1) / (EARLY + 1)) : 0.5 + 0.5 * cos(pi * (tap - EARLY) / (TAPS - EARLY));
      made[tap] = sum / POINTS * window, windows[tap] = window;
      total += made[tap], room += window;
    }
    // A pair's lowest sounds reach both ears alike. Cutting the filter short upsets that, so it's put right.
    double most = which == REAR_COMMON ? rear_color(0) : 0.0;
    for (int tap = 0; tap < TAPS; tap++) filters[which][TAPS - 1 - tap] = (float)(made[tap] + (most - total) * windows[tap] / room);
  }
}

static void run(const float *filter, const float *input, float *output) {
  for (int i = 0; i < BINAURAL_SAMPLES; i++) {
    float sum[8] = {0};
    for (int tap = 0; tap < TAPS; tap += 8) {
      for (int lane = 0; lane < 8; lane++) sum[lane] += filter[tap + lane] * input[i + tap + lane];
    }
    output[i] = sum[0] + sum[1] + sum[2] + sum[3] + sum[4] + sum[5] + sum[6] + sum[7];
  }
}

void binaural_mix(int32_t *left, int32_t *right, const int32_t *rear_left, const int32_t *rear_right, const uint16_t *volumes) {
  if (!ready) make_filters(), ready = 1;
  enum { FRONT_COMMON = FILTERS };
  for (int i = 0; i < BINAURAL_SAMPLES; i++) {
    float volume = volumes[i] / 65536.0f;  // Halved, as common and sides are half a sum.
    float *at[FILTERS + 1];
    for (int which = 0; which <= FILTERS; which++) at[which] = past[which] + TAPS - 1 + i;
    *at[FRONT_COMMON] = ((float)left[i] + right[i]) * volume;
    *at[FRONT_SIDES] = ((float)left[i] - right[i]) * volume;
    *at[REAR_COMMON] = ((float)rear_left[i] + rear_right[i]) * volume;
    *at[REAR_SIDES] = ((float)rear_left[i] - rear_right[i]) * volume;
  }
  float out[FILTERS][BINAURAL_SAMPLES];
  for (int which = 0; which < FILTERS; which++) run(filters[which], past[which], out[which]);
  for (int i = 0; i < BINAURAL_SAMPLES; i++) {
    float common = past[FRONT_COMMON][TAPS - 1 - EARLY + i] + out[REAR_COMMON][i];
    float side = out[FRONT_SIDES][i] + out[REAR_SIDES][i];
    left[i] = (int32_t)lrintf(common + side);
    right[i] = (int32_t)lrintf(common - side);
  }
  for (int which = 0; which <= FILTERS; which++) memmove(past[which], past[which] + BINAURAL_SAMPLES, (TAPS - 1) * sizeof(float));
}
