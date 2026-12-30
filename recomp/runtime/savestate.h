// Save states: the whole console written to a file at one moment, and loaded back later,
// in the same run or another, even after the game was translated again. savestate.c says
// how; each part of the console names the state it keeps with STATE_KEEP below.
//
// They are a tool for making the port: a release is built with NO_SAVESTATES (release/make_kit.py),
// which leaves them out altogether, with their keys, their commands and their files.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifndef NO_SAVESTATES
// A part of the console names its state once, as the program starts. Names are kept in the
// file with each value, so a value whose size changed between builds is left as it is.
void state_keep(const char *name, void *at, size_t bytes);
void state_keep_pointed(const char *name, void **at, size_t bytes);  // Memory allocated later.
// State that needs turning into something a file can hold, such as a pointer.
void state_keep_custom(const char *name, size_t bytes, void (*save)(void *to), void (*load)(const void *from));
// Run after everything is loaded, for state worked out from what was loaded.
void state_after_load(void (*run)(void));

#define STATE_KEEP(part) __attribute__((constructor)) static void state_keep_##part(void)
#define KEEP(part, value) state_keep(part "." #value, (void *)&(value), sizeof(value))

// Asked from any thread (the window's keys, the control pipe); done on the game's thread
// at its next switch between threads, where every thread's state is in the game's memory.
enum { SAVESTATE_SAVE = 1, SAVESTATE_LOAD = 2 };
void savestate_request(int what, int slot);
void savestate_select(int slot);  // 1 to 4; past either end it goes round.
int savestate_selected(void);
extern volatile int savestate_wanted;
void savestate_at_switch(void);  // threads.c, as a context loads. A load doesn't return.
extern int savestate_loaded;  // A state was loaded in this run.
const char *savestate_notice(uint64_t now);  // What to say about the last one, or 0.
#else
#define STATE_KEEP(part) __attribute__((unused)) static void state_keep_##part(void)
#define KEEP(part, value) ((void)0)
#define state_keep(...) ((void)0)
#define state_keep_pointed(...) ((void)0)
#define state_keep_custom(...) ((void)0)
#define state_after_load(...) ((void)0)
enum { savestate_wanted, savestate_loaded = 0 };
enum { SAVESTATE_SAVE = 1, SAVESTATE_LOAD = 2 };
static inline void savestate_at_switch(void) {}
static inline void savestate_request(int what, int slot) { (void)what, (void)slot; }
static inline const char *savestate_notice(uint64_t now) { (void)now; return 0; }
#endif
