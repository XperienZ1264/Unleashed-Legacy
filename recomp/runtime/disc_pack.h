// Files of the game's disc for the screens the port draws itself: Sonic Unleashed's .onz are folders
// of files packed with Nintendo's LZ11.
#pragma once
#include <stdint.h>

// Where the files are that are different in each language (WORDS_JAPANESE and on).
const char *disc_folder(int language);
// On the game's thread, which is the one that reads the disc: the folder unpacked, to free, or 0.
uint8_t *disc_unpacked(const char *path, uint32_t *bytes);
// Also there: reads and unpacks it ahead, on another thread, for disc_unpacked to have it at once. A few are kept for good.
void disc_prepare(const char *path);
// The same from bytes already read.
uint8_t *disc_unpack(const uint8_t *packed, uint32_t size, uint32_t *bytes);
// The first of its files whose name ends that way, or 0.
const uint8_t *disc_inside(const uint8_t *all, uint32_t bytes, const char *ending, uint32_t *size);

static inline uint32_t disc_big(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline uint32_t disc_little(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
