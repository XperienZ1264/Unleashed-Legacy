// Sound timing and delivery. The audio DMA reads the game's sound from memory, 32 bytes
// for every 8 samples' time, as Dolphin's DSP.cpp does (UpdateAudioDMA), and interrupts
// when its blocks run out. The game answers by having the audio processor (dsp.c) mix
// the next buffer, so whatever program made the sound, it's heard the same way. The
// samples then wait in a ring for the output thread, and neither side ever waits for
// the other: a full ring drops samples, and an empty one plays silence.
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "boost_sound.h"
#include "cpu.h"
#include "debug.h"
#include "dsp.h"
#include "gaps.h"
#include "hardware.h"
#include "wii_speaker.h"
#include "savestate.h"

#define TIME_BASE_HZ 60750000ull
#define BLOCK_BYTES 32u
#define BLOCK_SAMPLES 8u  // Stereo 16-bit samples in a block.
// Blocks only move between the game's slow steps, such as waiting on the graphics
// card, so they're made up right after. Past this, that time is let go.
#define MAX_BLOCKS_BEHIND 1200u  // 300 ms.
// How long the game may take to answer the DMA's interrupt before its time is let go.
#define ANSWER_BLOCKS 160u  // 40 ms, inside what the output's ring holds.
// Dolphin waits 200 processor cycles before the first interrupt of a new DMA: some
// games crash if it comes sooner (DSP.cpp, AUDIO_DMA_CONTROL_LEN).
#define START_INTERRUPT_TICKS 17u
// The registers, as Dolphin's DSP.cpp lays them out. The start address keeps 29 bits on
// a Wii, 32-byte aligned; the control register has the enable bit over the block count.
#define INTERRUPTS_ENABLED 0x8000u  // MSR[EE].
#define DMA_START_HIGH 0xcc005030u
#define DMA_START_LOW 0xcc005032u
#define DMA_CONTROL 0xcc005036u
#define DMA_BLOCKS_LEFT 0xcc00503au
#define DMA_ENABLE 0x8000u
#define DMA_BLOCKS 0x7fffu
#define AI_CONTROL 0xcc006c00u
#define AI_DMA_32KHZ 0x40u  // AIDFR: clear means 48 kHz.

#define RING_SAMPLES 16384u  // A power of two, so positions can wrap freely.
#define START_TARGET_SAMPLES 2400u  // 75 ms: what the ring holds to ride out a slow step.
#define TARGET_STEP_SAMPLES 800u  // When the ring keeps running dry, the target rises by 25 ms...
#define MAX_TARGET_SAMPLES 6400u  // ...up to 200 ms, to stay close to the picture.
#define DRIFT_MARGIN 480u  // Past this distance from the target, nudge the position.
#define CALM_SAMPLES (10u * AUDIO_SAMPLE_RATE)  // Running dry twice in this long raises the target, and twice this long without it brings it down.
#define CUT_SAMPLES (AUDIO_SAMPLE_RATE / 5u)  // For this long after a stop, what is made up of it is left out.
#define SILENCE 4  // As loud as a sample can be and not be heard.
#define BLEND 64u  // 2 ms from the sound before a cut to the one after, so it doesn't click.
#define NUDGE_EVERY 128u  // A ring too full gives up one sample in these: 8 ms a second, too slight to hear.

#define WAVE_HEADER_BYTES 44

static uint32_t dma_start, dma_control, dma_address, dma_left;
static uint64_t dma_clock_start, dma_blocks_done, start_interrupt_at;
static int16_t ring[RING_SAMPLES * AUDIO_CHANNELS];
static _Atomic uint32_t written, played;
static uint32_t target = START_TARGET_SAMPLES;  // These four are the output side's.
static int refilling = 1;
static uint32_t cutting;  // The sound stopped, and for this many samples what is made up for that time is left out.
static uint32_t calm = CALM_SAMPLES;  // How long the ring has gone without running dry.
static FILE *wave;
static uint32_t wave_bytes;
// What the ring went through, counted by whichever side sees it and read once a second
// (audio_take_counts). Nothing here steers the sound.
static _Atomic uint32_t ran_dry, silence_played, samples_dropped, times_let_go, fill_low = UINT32_MAX, fill_high;
static int sound_began;  // The output side's: silence before the game's first sound isn't a gap.

static void put_le(uint8_t *to, uint32_t value, int bytes) {
  for (int i = 0; i < bytes; i++) to[i] = (uint8_t)(value >> (i * 8));
}

static void write_wave_header(void) {
  uint8_t h[WAVE_HEADER_BYTES] = "RIFF....WAVEfmt ";
  put_le(h + 4, wave_bytes + WAVE_HEADER_BYTES - 8, 4);
  put_le(h + 16, 16, 4);
  put_le(h + 20, 1, 2);
  put_le(h + 22, AUDIO_CHANNELS, 2);
  put_le(h + 24, AUDIO_SAMPLE_RATE, 4);
  put_le(h + 28, AUDIO_SAMPLE_RATE * AUDIO_CHANNELS * sizeof(int16_t), 4);
  put_le(h + 32, AUDIO_CHANNELS * sizeof(int16_t), 2);
  put_le(h + 34, 16, 2);
  memcpy(h + 36, "data", 4);
  put_le(h + 40, wave_bytes, 4);
  rewind(wave);
  fwrite(h, 1, sizeof h, wave);
  fseek(wave, 0, SEEK_END);
}

// Set WII_RECOMP_AUDIO_WAV=<path> to keep what the speakers get, to listen to or measure.
// It's what Dolphin's DumpAudio keeps as dspdump.wav, silence included.
static void save_samples(const int16_t *samples, uint32_t count) {
  uint32_t bytes = count * AUDIO_CHANNELS * sizeof(int16_t);
  fwrite(samples, 1, bytes, wave);  // Both this Mac and the Pi are little-endian.
  wave_bytes += bytes;
  write_wave_header();
}

void audio_start(void) {
  const char *path = getenv("WII_RECOMP_AUDIO_WAV");
  if (path) wave = fopen(path, "wb");
  if (wave) write_wave_header();
  if (getenv("WII_RECOMP_MUTE")) return;
  if (!audio_output_open()) fprintf(stderr, "no sound output: the game carries on silently\n");
}

static void push_samples(const int16_t *samples, uint32_t count) {
  uint32_t position = atomic_load_explicit(&written, memory_order_relaxed);
  if (position - atomic_load_explicit(&played, memory_order_acquire) + count > RING_SAMPLES) {
    atomic_fetch_add_explicit(&samples_dropped, count, memory_order_relaxed);
    return;
  }
  for (uint32_t i = 0; i < count; i++) {
    uint32_t at = (position + i) % RING_SAMPLES * AUDIO_CHANNELS;
    ring[at] = samples[i * AUDIO_CHANNELS];
    ring[at + 1] = samples[i * AUDIO_CHANNELS + 1];
  }
  atomic_store_explicit(&written, position + count, memory_order_release);
}

// The output device's clock drifts from ours. Skipping or repeating one sample per
// request keeps the ring near its target, too slightly to hear.
static _Atomic int gain = 256;  // In 256ths.

// After the clock ran fast at start-up (interrupts.c) the ring is full of what was made at
// that speed, which left the sound half a second behind the picture. All of it is dropped
// at once, and the ring refills from the game's sound at real speed.
static _Atomic int catching_up;
static _Atomic uint32_t catch_up_to;

void audio_catch_up(void) {
  catch_up_to = atomic_load(&written);
  catching_up = 1;
}

// The clock runs fast only while the game is silent: its first sound slows it down, before
// the sound goes in the ring, so the sound plays whole and at its pace. (Sonic Unleashed's
// controller warning sounds as it begins to fade in, a few frames before it's fully drawn.)
static void slow_down_for_sound(const int16_t *samples, uint32_t count) {
  if (time_speed() == 1) return;
  for (uint32_t i = 0; i < count * AUDIO_CHANNELS; i++) {
    if (samples[i]) { time_speed_set(1); return; }
  }
}

void audio_set_volume(int percent) { gain = (percent < 0 ? 0 : percent > 100 ? 100 : percent) * 256 / 100; }

static int silent_at(uint32_t position) {
  const int16_t *sample = ring + position % RING_SAMPLES * AUDIO_CHANNELS;
  return sample[0] >= -SILENCE && sample[0] <= SILENCE && sample[1] >= -SILENCE && sample[1] <= SILENCE;
}

// The ring begins full: the fast start leaves half a second of sound to make up, and the first sound is in it, to be played
// whole. Giving up a sample per request took over two minutes, with every sound late meanwhile. So silence is left
// out at once, and it nudges faster.
// A game that stops for a moment to load runs the ring dry, and then makes up the sound of that time at once. Played, it
// kept all that came after as late as the stop was long. And each stop raised the target for good: after a few
// screens a menu's sounds came 200 ms after the move. So the late sound is left out, one stop alone doesn't raise the
// target, and it comes back down when there are no more.
void audio_pull(int16_t *output, uint32_t samples) {
  int scale = gain;
  uint32_t position = atomic_load_explicit(&played, memory_order_relaxed);
  uint32_t waiting = atomic_load_explicit(&written, memory_order_acquire) - position;
  uint32_t done = 0;
  if (atomic_exchange(&catching_up, 0)) {
    uint32_t skip = atomic_load(&catch_up_to) - position;
    if (skip <= waiting) position += skip, waiting -= skip, refilling = 1;
  }
  if (refilling && waiting >= target) refilling = 0;
  uint32_t before_cut = 0;  // How far back the sound that would have played is.
  if (!refilling && cutting) {
    if (waiting > target + DRIFT_MARGIN) before_cut = waiting - target, position += before_cut, waiting = target;
    cutting = cutting > samples ? cutting - samples : 0;
  }
  if (!refilling) {
    calm = calm < 2 * CALM_SAMPLES ? calm + samples : calm;
    if (calm >= 2 * CALM_SAMPLES && target > START_TARGET_SAMPLES) target -= TARGET_STEP_SAMPLES, calm = CALM_SAMPLES;
    sound_began = 1;
    if (waiting < atomic_load_explicit(&fill_low, memory_order_relaxed)) atomic_store_explicit(&fill_low, waiting, memory_order_relaxed);
    if (waiting > atomic_load_explicit(&fill_high, memory_order_relaxed)) atomic_store_explicit(&fill_high, waiting, memory_order_relaxed);
    const int full = waiting > target + DRIFT_MARGIN;
    if (full) {
      position++; waiting--;
      while (waiting > target && silent_at(position)) position++, waiting--;
    }
    else if (waiting < target - DRIFT_MARGIN && waiting > 0) { position--; waiting++; }
    for (; done < samples && waiting; done++, waiting--, position++) {
      if (full && done % NUDGE_EVERY == NUDGE_EVERY - 1 && waiting > target) position++, waiting--;
      uint32_t at = position % RING_SAMPLES * AUDIO_CHANNELS;
      for (uint32_t side = 0; side < AUDIO_CHANNELS; side++) {
        int value = ring[at + side];
        if (before_cut && done < BLEND) value = (ring[(position - before_cut) % RING_SAMPLES * AUDIO_CHANNELS + side] * (int)(BLEND - done) + value * (int)done) / (int)BLEND;
        output[done * AUDIO_CHANNELS + side] = (int16_t)(value * scale / 256);
      }
    }
    atomic_store_explicit(&played, position, memory_order_release);
  }
  if (done < samples) {
    if (!refilling) atomic_fetch_add_explicit(&ran_dry, 1, memory_order_relaxed);
    if (sound_began) atomic_fetch_add_explicit(&silence_played, samples - done, memory_order_relaxed);
    if (!refilling) {
      if (calm < CALM_SAMPLES && target < MAX_TARGET_SAMPLES) target += TARGET_STEP_SAMPLES;
      calm = 0, cutting = CUT_SAMPLES;
    }
    refilling = 1;
    memset(output + done * AUDIO_CHANNELS, 0, (samples - done) * AUDIO_CHANNELS * sizeof(int16_t));
  }
}

void audio_take_counts(AudioCounts *counts) {
  counts->ran_dry = atomic_exchange_explicit(&ran_dry, 0, memory_order_relaxed);
  counts->silence = atomic_exchange_explicit(&silence_played, 0, memory_order_relaxed);
  counts->dropped = atomic_exchange_explicit(&samples_dropped, 0, memory_order_relaxed);
  counts->let_go = atomic_exchange_explicit(&times_let_go, 0, memory_order_relaxed);
  counts->fill_low = atomic_exchange_explicit(&fill_low, UINT32_MAX, memory_order_relaxed);
  counts->fill_high = atomic_exchange_explicit(&fill_high, 0, memory_order_relaxed);
}

static uint32_t blocks_per_second(void) {
  return (hw_peek(AI_CONTROL, 4) & AI_DMA_32KHZ ? 32000u : 48000u) / BLOCK_SAMPLES;
}

static uint64_t block_time(uint64_t block) { return dma_clock_start + block * TIME_BASE_HZ / blocks_per_second(); }

// A new pass over the buffer waits for the game to answer the last interrupt, which is
// when it mixes the next buffer. On a Wii the game always answers in time, but here a
// slow step can leave it behind, and making up the time would play the same few
// milliseconds over and over, which sounds like a buzz. Silence is better.
static int waiting_for_game(void) {
  return (dma_control & DMA_ENABLE) && dma_left == (dma_control & DMA_BLOCKS) && audio_dma_interrupt_unanswered();
}

// Answering is more than taking the interrupt: only later in the same step, or once the
// audio processor reports its mix done, does the game name the buffer that comes next. On a
// Wii that has a whole pass (3 ms) to happen in. Here, making up time after a slow step got
// through a pass in a tenth of a millisecond, with the old buffer still named, and played it
// again: Sonic Unleashed clicked at every change of screen. The step is over when the
// game lets interrupts in again. A game that never does is waited for only so long.
static int game_still_answering(void) {
  return (dma_control & DMA_ENABLE) && dma_left == (dma_control & DMA_BLOCKS) && audio_dma_interrupt_wanted() &&
         (!(cpu.msr & INTERRUPTS_ENABLED) || dsp_reply_due());
}

// One block: 32 bytes from memory, or silence while the DMA is off. In memory each
// sample is big-endian, right channel first. The count runs down, and at zero the
// DMA starts over from the start address with the count written last, and interrupts.
static void play_block(void) {
  int16_t samples[BLOCK_SAMPLES * AUDIO_CHANNELS] = {0};
  if (dma_control & DMA_ENABLE) {
    uint8_t *from = host(dma_address), *last = host(dma_address + BLOCK_BYTES - 1);
    if (from && last == from + BLOCK_BYTES - 1) {
      for (uint32_t i = 0; i < BLOCK_SAMPLES; i++) {
        samples[i * 2] = (int16_t)(from[i * 4 + 2] << 8 | from[i * 4 + 3]);
        samples[i * 2 + 1] = (int16_t)(from[i * 4] << 8 | from[i * 4 + 1]);
      }
    } else {
      gap_hit("hw.audio_dma_start_length", dma_address);
    }
    if (dma_left) {
      dma_left--;
      dma_address += BLOCK_BYTES;
    }
    if (!dma_left) {
      dma_address = dma_start;
      dma_left = dma_control & DMA_BLOCKS;
      audio_dma_interrupt();
    }
  }
  speaker_mix(samples, BLOCK_SAMPLES);  // A simulated Wii Remote's speaker, heard beside the TV.
  boost_sound_mix(samples, BLOCK_SAMPLES);  // Sonic Unleashed's modern boost, with the Xbox 360's sound.
  slow_down_for_sound(samples, BLOCK_SAMPLES);
  push_samples(samples, BLOCK_SAMPLES);
  if (wave) save_samples(samples, BLOCK_SAMPLES);
}

// Real time sets the pace. Blocks are worked out from a fixed start, so their times
// don't drift, and the DMA's first interrupt waits its moment.
void audio_update(uint64_t now) {
  if (!dma_clock_start) dma_clock_start = now;
  if (start_interrupt_at && now >= start_interrupt_at) {
    start_interrupt_at = 0;
    audio_dma_interrupt();
  }
  if ((dma_control & DMA_ENABLE) && !(hw_peek(AI_CONTROL, 4) & AI_DMA_32KHZ)) gap_hit("hw.control", 48000);  // Played as 32 kHz.
  if (block_time(dma_blocks_done + MAX_BLOCKS_BEHIND) < now) {
    if (dma_blocks_done) atomic_fetch_add_explicit(&times_let_go, 1, memory_order_relaxed);
    dma_clock_start = now;
    dma_blocks_done = 0;
  }
  while (block_time(dma_blocks_done + 1) <= now) {
    if (waiting_for_game()) {
      // The game gets a little while to answer, and the blocks that fell due meanwhile are
      // made up once it has: its thread can be held up for a few milliseconds (waiting for
      // the graphics, a file, the host's scheduler) without having fallen behind, and
      // letting that time go each time left New Super Mario Bros. Wii a tenth short of
      // sound, heard as a fifth of a second of silence every two seconds. Only past that
      // does the clock go on without it.
      if (block_time(dma_blocks_done + 1 + ANSWER_BLOCKS) > now) break;
      atomic_fetch_add_explicit(&times_let_go, 1, memory_order_relaxed);
      dma_clock_start = now;
      dma_blocks_done = 0;
      break;
    }
    if (game_still_answering() && block_time(dma_blocks_done + 1 + ANSWER_BLOCKS) > now) break;
    dma_blocks_done++;
    play_block();
  }
}

// When the next interrupt is due, for the game's idle sleep, or 0 if none is.
uint64_t audio_next_due(void) {
  if (start_interrupt_at) return start_interrupt_at;
  if (!(dma_control & DMA_ENABLE)) return 0;
  return block_time(dma_blocks_done + (dma_left ? dma_left : 1));
}

void audio_dma_reset(void) {
  dma_control = 0;
  start_interrupt_at = 0;
}

// Turning the DMA on loads its address and count at once; while it runs, new values
// wait for the current blocks to run out.
int audio_dma_write(uint32_t address, uint32_t value, int bytes) {
  if (address == DMA_START_HIGH && bytes == 4) {
    dma_start = value & 0x1fffffe0u;
  } else if (address == DMA_START_HIGH) {
    dma_start = (dma_start & 0xffffu) | (value & 0x1fffu) << 16;
  } else if (address == DMA_START_LOW) {
    dma_start = (dma_start & 0xffff0000u) | (value & 0xffe0u);
  } else if (address == DMA_CONTROL) {
    int was_on = (dma_control & DMA_ENABLE) != 0;
    dma_control = value & 0xffffu;
    if (!was_on && (dma_control & DMA_ENABLE)) {
      dma_address = dma_start;
      dma_left = dma_control & DMA_BLOCKS;
      start_interrupt_at = time_base() + START_INTERRUPT_TICKS;
    }
  } else if (address == DMA_BLOCKS_LEFT) {
    gap_hit("hw.audio_dma_blocks_left", value);  // Read only.
  } else {
    return 0;
  }
  return 1;
}

// The count left is zero-based, as Dolphin reads it: some games wait for it to reach 0.
int audio_dma_read(uint32_t address, int bytes, uint32_t *value) {
  if (address == DMA_START_HIGH) *value = bytes == 4 ? dma_start : dma_start >> 16;
  else if (address == DMA_START_LOW) *value = dma_start & 0xffffu;
  else if (address == DMA_CONTROL) *value = dma_control;
  else if (address == DMA_BLOCKS_LEFT) *value = dma_left ? dma_left - 1 : 0;
  else return 0;
  return 1;
}

// Save states (savestate.c): the state this part keeps.
STATE_KEEP(audio) {
  KEEP("audio", dma_start); KEEP("audio", dma_control); KEEP("audio", dma_address); KEEP("audio", dma_left);
  KEEP("audio", dma_clock_start); KEEP("audio", dma_blocks_done); KEEP("audio", start_interrupt_at);
}
