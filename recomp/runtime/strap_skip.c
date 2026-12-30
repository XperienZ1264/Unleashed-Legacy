// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: no Wii Remote strap warning
// at start-up, not even for a frame. The warning has nothing to do with a PC controller
// and waited about twenty seconds before the logos.
//
// The game's start-up script (Squirrel) shows the warning and asks the game's native
// CheckStrapCancel, at 0x802c9ebc, whether the player pressed a button to skip it. That
// function is only ever reached through the script's table of natives, an indirect call,
// so filling its dispatch slot with one that always answers "yes" skips the warning the
// moment the script first asks, as if the player had pressed A. The name was found in the
// game's table of natives (f_802caaf4 registers it with a method pointer at 0x807212e0),
// and the function's words are checked before anything is replaced, so another version
// of the game, or another game, is left alone. WII_RECOMP_STRAP_WARNING=1 keeps it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cpu.h"
#include "dispatch.h"
#include "guest_memory.h"
#include "modules.h"
#include "strap_skip.h"

#define CHECK_STRAP_CANCEL 0x802c9ebcu

// stwu r1,-16(r1); mflr r0; stw r0,20(r1); bl 0x802c9c40; lwz r0,20(r1); mtlr r0; addi r1,r1,16; blr
static const uint32_t expected[] = {0x9421fff0u, 0x7c0802a6u, 0x90010014u, 0x4bfffd79u, 0x80010014u, 0x7c0803a6u, 0x38210010u, 0x4e800020u};

// The script only asks once the warning has faded in and stayed a moment, and fades it out
// after the answer, so the window shows black from start-up until the fade has ended
// (strap_skip_hiding). Black is what the screen holds then anyway, between loading and the
// next screen. If the question never comes, the picture comes back after a while.
static const double FADE_OUT_SECONDS = 1.0, LONGEST_SECONDS = 30;
static _Atomic int installed;
static _Atomic double asked_at, installed_at;

static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}

static void strap_cancelled(void) {
  cpu.r[3] = 1;
  if (!asked_at) asked_at = seconds_now();
}

int strap_skip_hiding(void) {
  if (!installed) return 0;
  double now = seconds_now(), asked = asked_at;
  int hiding = asked ? now - asked < FADE_OUT_SECONDS : now - installed_at < LONGEST_SECONDS;
  if (!hiding) installed = 0;
  return hiding;
}

void strap_skip_install(void) {
  const char *keep = getenv("WII_RECOMP_STRAP_WARNING");
  if (keep && strcmp(keep, "0")) return;
  if (memcmp(GUEST_BASE, "RSVE8P", 6)) return;
  for (unsigned i = 0; i < sizeof expected / sizeof *expected; i++) {
    if (rd32(CHECK_STRAP_CANCEL + 4 * i) != expected[i]) return;
  }
  dispatch_register(CHECK_STRAP_CANCEL, strap_cancelled);
  installed_at = seconds_now();
  installed = 1;
  fprintf(stderr, "strap warning: skipped (WII_RECOMP_STRAP_WARNING=1 shows it)\n");
}

// Answering CheckStrapCancel still left the script fading the warning in, waiting and fading
// it out, about 2.5 seconds of black. The start-up script, attract.nut, compiled from text,
// shows it with one call, StrapAttention(), on a Wii (::ps2_ 0) and the first time only.
// That call becomes spaces, so the script goes straight on to the logos. The function it
// calls only sets the pad up for the warning (SetPad 1) and back (SetPad 0) around it.
void strap_skip_script(uint32_t text, uint32_t name) {
  static const char wanted[] = "data/etc/adventure/attract.nut", call[] = "StrapAttention();";
  if (!installed || !name || !text || !host(name) || strncmp((const char *)host(name), wanted, sizeof wanted)) return;
  char *script = (char *)host(text), *at = strstr(script, call);
  if (!at || strstr(at + 1, call)) {
    fprintf(stderr, "strap warning: attract.nut isn't the one expected, so the warning is only answered\n");
    return;
  }
  memset(at, ' ', sizeof call - 1);
  installed = 0;  // Nothing to hide: the warning never comes.
  fprintf(stderr, "strap warning: taken out of the start-up script\n");
}
