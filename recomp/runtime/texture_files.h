// The files of texture packs, with names in UTF-8 on every system (texture_files.c).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum { PACK_IS_NONE, PACK_IS_FILE, PACK_IS_FOLDER };
int pack_kind(const char *path);
FILE *pack_open(const char *path);  // To read, as bytes.
FILE *pack_create(const char *path);
void pack_make_folder(const char *path);
void pack_each(const char *folder, void (*see)(void *of, const char *name, int is_folder, uint64_t size), void *of);
// The folder the packs are in, made if it isn't there: "Textures", beside the game's own folders.
const char *pack_folder(void);
// The pictures of a .rar, in a folder they stay in while the .rar is there as it was. Returns 0 if it can't be read.
void pack_clean(void);  // Deletes the ones of .rar files that are gone or changed.
int pack_unrar(const char *path, char *folder, size_t room, int (*stop)(void *of), void *of);
