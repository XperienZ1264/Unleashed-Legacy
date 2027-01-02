// wii-recomp --extract-textures <the disc's folder> <where to> [en]: the game's own textures as PNGs, for
// whoever makes a texture pack out of their own copy (texture_dump.c). Returns the program's result.
#pragma once
int texture_dump(const char *disc, const char *to, int english);
