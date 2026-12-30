// Which setjmp slot goes to a new buffer once all are taken (jump_reuse.h).
#include <stdio.h>

#include "jump_reuse.h"

static int failures;
static void expect(int got, int wanted, const char *what) {
  if (got != wanted) {
    printf("%s: got %d, wanted %d\n", what, got, wanted);
    failures++;
  }
}

int main(void) {
  // A coroutine's slot is never given away, however old.
  JumpCandidate coroutines[2] = {{0, 1, 0x100, 1}, {0, 0, 0x100, 2}};
  expect(jump_slot_to_reuse(coroutines, 2, 0x200), -1, "only coroutines");

  // A record from a function that has returned (below the stack now) goes first,
  // even when an older record is still live.
  JumpCandidate mixed[3] = {{1, 1, 0x300, 1}, {1, 1, 0x100, 5}, {0, 1, 0x80, 0}};
  expect(jump_slot_to_reuse(mixed, 3, 0x200), 1, "returned before live");

  // Of several returned, the longest unused.
  JumpCandidate returned[3] = {{1, 1, 0x100, 9}, {1, 1, 0x120, 4}, {1, 1, 0x140, 7}};
  expect(jump_slot_to_reuse(returned, 3, 0x200), 1, "oldest returned");

  // Another stack's record can't be told returned: with nothing provably gone, the
  // longest unused record goes.
  JumpCandidate other[2] = {{1, 0, 0x100, 6}, {1, 1, 0x300, 3}};
  expect(jump_slot_to_reuse(other, 2, 0x200), 1, "oldest record");

  // The stream that ran Sonic Unleashed out: a new buffer every call, from the same depth.
  // Full table, every slot a record at the stack now: the oldest goes, so it never stops.
  enum { COUNT = 1024 };
  static JumpCandidate stream[COUNT];
  for (int i = 0; i < COUNT; i++) stream[i] = (JumpCandidate){1, 1, 0x200, (uint64_t)i + 10};
  for (int round = 0; round < 5000; round++) {
    int reuse = jump_slot_to_reuse(stream, COUNT, 0x200);
    if (reuse < 0) { expect(reuse, 0, "stream"); break; }
    stream[reuse].used = (uint64_t)COUNT + 10 + (uint64_t)round;
  }
  if (!failures) printf("ok\n");
  return failures != 0;
}
