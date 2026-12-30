// Which setjmp slot may be given to a new buffer once all are taken (threads.c).
//
// A game can pass setjmp a new buffer every time, from memory it just allocated, so
// keeping one slot per buffer forever runs out (Sonic Unleashed did after a few minutes
// at 60 frames a second). A slot that only records where its setjmp was called from, and
// whose host stack nothing runs on, holds nothing but that record. Its record is dead once
// the function that called setjmp has returned, as C's longjmp to a returned function is
// undefined: on the same stack, a frame below the one calling now (stacks grow down) is
// gone. Those go first, the longest unused of them. If none is provably gone, the longest
// unused record goes, since an error handler set long ago and still wanted is rare next to
// a stream of short-lived ones. A slot running code on a host stack of its own (a
// coroutine) is never given away.
#pragma once
#include <stdint.h>

typedef struct {
  int record_only;        // No host stack of its own, nothing running or saved on one.
  int same_stack;         // Saved while the code now running was running.
  uint32_t saved_stack;   // The guest stack pointer when it was saved.
  uint64_t used;          // When it was last set or jumped to.
} JumpCandidate;

// The index to give away, or -1 if every slot is a coroutine's.
static inline int jump_slot_to_reuse(const JumpCandidate *slots, int count, uint32_t stack_now) {
  int gone = -1, oldest = -1;
  for (int i = 0; i < count; i++) {
    const JumpCandidate *c = &slots[i];
    if (!c->record_only) continue;
    if (c->same_stack && c->saved_stack < stack_now && (gone < 0 || c->used < slots[gone].used)) gone = i;
    if (oldest < 0 || c->used < slots[oldest].used) oldest = i;
  }
  return gone >= 0 ? gone : oldest;
}
