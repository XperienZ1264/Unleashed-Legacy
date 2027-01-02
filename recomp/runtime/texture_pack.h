// Texture packs: pictures of the player's own in place of the game's textures (texture_pack.c).
// A pack is a .zip, a .rar or a folder in "Textures", in the game's own folder, and its pictures
// are PNGs named after the texture they stand for (texture_names.h).
#pragma once
#include <stdint.h>

enum { TEXTURE_PACK_NAME = 200, TEXTURE_PACKS_MOST = 64, TEXTURE_PACKS_USED = 16, TEXTURE_PACKS_ROOM = TEXTURE_PACKS_USED * (TEXTURE_PACK_NAME + 1) };
#define TEXTURE_PACK_BETWEEN '|'  // Between names, as no file's has it.
typedef enum { TEXTURE_PACK_OFF, TEXTURE_PACK_READING, TEXTURE_PACK_READY, TEXTURE_PACK_EMPTY, TEXTURE_PACK_MISSING, TEXTURE_PACK_UNREADABLE } TexturePackStatus;

// For the options: the packs there are, by name and in order, and how many; which ones to use, with
// TEXTURE_PACK_BETWEEN them and "" for none, where the first that has a texture gives it; and whether
// they show, which changes at once as they stay in memory.
int texture_pack_list(char names[][TEXTURE_PACK_NAME], int most);
void texture_pack_choose(const char *names);
void texture_pack_show(int on);
TexturePackStatus texture_pack_status(const char *name, int *pictures);  // Of one in use, or with 0 of all together.
unsigned texture_pack_serial(void);  // Changes with the status.

// For the decoding of textures (gx_texture.c), on the graphics side. What tells one decoding from
// another changes with the key. `identity` is the texture as the game has it.
uint64_t texture_pack_key(uint64_t identity);
// The pack's picture and how many levels it has, or 0. The picture is good until the next call.
int texture_pack_dress(uint64_t identity, const uint8_t *data, uint32_t bytes, const uint8_t *palette, int format, int levels, uint8_t **picture, uint32_t *width, uint32_t *height);
