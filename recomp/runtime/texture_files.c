// The files of texture packs (texture_files.h).
//
// A .zip is read where it is (texture_pack.c). A .rar can have its files packed one after another as
// a whole, so one can't be read without the ones before it: its pictures are unpacked once, into
// "texturas-rar". It's read with the library Windows has for its own tar and Explorer (archiveint.dll,
// which is libarchive), so nothing has to come with the game.
#include "texture_files.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "texture_names.h"

enum { ROOM = 1024 };
static const char UNPACKED[] = "texturas-rar", WHOLE[] = "completo";

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>

static int widened(const char *path, wchar_t out[ROOM]) { return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, ROOM) > 0; }

int pack_kind(const char *path) {
  wchar_t name[ROOM];
  DWORD a = widened(path, name) ? GetFileAttributesW(name) : INVALID_FILE_ATTRIBUTES;
  return a == INVALID_FILE_ATTRIBUTES ? PACK_IS_NONE : a & FILE_ATTRIBUTE_DIRECTORY ? PACK_IS_FOLDER : PACK_IS_FILE;
}

FILE *pack_open(const char *path) {
  wchar_t name[ROOM];
  return widened(path, name) ? _wfopen(name, L"rb") : 0;
}

void pack_each(const char *folder, void (*see)(void *of, const char *name, int is_folder, uint64_t size), void *of) {
  char all[ROOM], name[MAX_PATH * 4];
  wchar_t pattern[ROOM];
  struct _wfinddata64_t item;
  if (snprintf(all, sizeof all, "%s/*", folder) >= (int)sizeof all || !widened(all, pattern)) return;
  intptr_t search = _wfindfirst64(pattern, &item);
  if (search == -1) return;
  do {
    if (!wcscmp(item.name, L".") || !wcscmp(item.name, L"..") || !WideCharToMultiByte(CP_UTF8, 0, item.name, -1, name, sizeof name, 0, 0)) continue;
    see(of, name, (item.attrib & _A_SUBDIR) != 0, (uint64_t)item.size);
  } while (!_wfindnext64(search, &item));
  _findclose(search);
}

FILE *pack_create(const char *path) {
  wchar_t name[ROOM];
  return widened(path, name) ? _wfopen(name, L"wb") : 0;
}
void pack_make_folder(const char *path) {
  wchar_t name[ROOM];
  if (widened(path, name)) _wmkdir(name);
}

// What is used of libarchive, as its archive.h and archive_entry.h say.
typedef struct archive Archive;
typedef struct archive_entry ArchiveEntry;
static struct {
  Archive *(*read_new)(void);
  int (*read_free)(Archive *), (*rar)(Archive *), (*rar5)(Archive *), (*open)(Archive *, const wchar_t *, size_t), (*next)(Archive *, ArchiveEntry **);
  ptrdiff_t (*data)(Archive *, void *, size_t);
  const wchar_t *(*name)(ArchiveEntry *);
  int64_t (*size)(ArchiveEntry *);
  const char *(*error)(Archive *);
} library;

static int library_there(void) {
  HMODULE file = LoadLibraryExW(L"archiveint.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!file) return 0;
#define FIND(field, symbol) (*(FARPROC *)&library.field = GetProcAddress(file, symbol))
  FIND(rar5, "archive_read_support_format_rar5");  // Not in the first Windows 10s: the older .rar still can be read.
  return FIND(read_new, "archive_read_new") && FIND(read_free, "archive_read_free") && FIND(rar, "archive_read_support_format_rar") &&
         FIND(open, "archive_read_open_filename_w") && FIND(next, "archive_read_next_header") && FIND(data, "archive_read_data") &&
         FIND(name, "archive_entry_pathname_w") && FIND(size, "archive_entry_size") && FIND(error, "archive_error_string");
#undef FIND
}

// The folder a .rar is unpacked in, by its path, size and date.
static int folder_of(const char *path, char out[40]) {
  wchar_t name[ROOM];
  struct _stat64 about;
  if (!widened(path, name) || _wstat64(name, &about)) return 0;
  uint64_t which = xxh64((const uint8_t *)path, strlen(path)) ^ xxh64((const uint8_t *)&about.st_size, sizeof about.st_size) * 3 ^ xxh64((const uint8_t *)&about.st_mtime, sizeof about.st_mtime) * 7;
  snprintf(out, 40, "%016llx", (unsigned long long)which);
  return 1;
}

// Whether a .rar in the packs' folder still uses this one.
typedef struct { const char *folder; int used; } Using;
static void see_rar(void *of, const char *name, int is_folder, uint64_t size) {
  Using *u = of;
  char path[ROOM], folder[40];
  size_t length = strlen(name);
  (void)size;
  if (is_folder || length < 4 || _stricmp(name + length - 4, ".rar") || snprintf(path, sizeof path, "%s/%s", pack_folder(), name) >= (int)sizeof path) return;
  if (folder_of(path, folder) && !strcmp(folder, u->folder)) u->used = 1;
}

// Only what this file writes is deleted.
static void clean_file(void *of, const char *name, int is_folder, uint64_t size) {
  char path[ROOM];
  (void)size;
  if (!is_folder && (!strncmp(name, "tex1_", 5) || !strcmp(name, WHOLE)) && snprintf(path, sizeof path, "%s/%s", (const char *)of, name) < (int)sizeof path) remove(path);
}
static void clean_folder(void *of, const char *name, int is_folder, uint64_t size) {
  char path[ROOM];
  (void)of, (void)size;
  Using mine = {name, 0};
  if (!is_folder || snprintf(path, sizeof path, "%s/%s", UNPACKED, name) >= (int)sizeof path) return;
  pack_each(pack_folder(), see_rar, &mine);
  if (mine.used) return;
  pack_each(path, clean_file, path);
  _rmdir(path);
}

void pack_clean(void) { pack_each(UNPACKED, clean_folder, 0); }

int pack_unrar(const char *path, char *folder, size_t room, int (*stop)(void *of), void *of) {
  enum { MOST = 128 << 20 };
  wchar_t name[ROOM];
  char file[ROOM], which[40];
  if (!widened(path, name) || !folder_of(path, which)) return 0;
  snprintf(folder, room, "%s/%s", UNPACKED, which);
  snprintf(file, sizeof file, "%s/%s", folder, WHOLE);
  if (pack_kind(file) == PACK_IS_FILE) return 1;
  if (!library_there()) { fprintf(stderr, "texture pack: this Windows can't open .rar files\n"); return 0; }
  pack_make_folder(UNPACKED);
  pack_make_folder(folder);
  Archive *rar = library.read_new();
  if (!rar) return 0;
  library.rar(rar);
  if (library.rar5) library.rar5(rar);
  ArchiveEntry *entry;
  int result = library.open(rar, name, 1 << 16), stopped = 0;
  uint8_t *bytes = 0;
  // 0 is right, 1 the end and -20 only a warning.
  while ((result == 0 || result == -20) && ((result = library.next(rar, &entry)) == 0 || result == -20)) {
    if ((stopped = stop(of))) break;
    const wchar_t *full = library.name(entry);
    char said[256];
    TextureName known;
    int any;
    if (!full) continue;
    for (const wchar_t *p = full; *p; p++) if (*p == '/' || *p == '\\') full = p + 1;
    int64_t size = library.size(entry), done = 0;
    if (!WideCharToMultiByte(CP_UTF8, 0, full, -1, said, sizeof said, 0, 0) || !texture_name_read(said, &known, &any) || strpbrk(said, ":*?\"<>|") || size <= 0 || size > MOST) continue;
    uint8_t *more = realloc(bytes, (size_t)size);
    if (!more) { result = -30; break; }
    bytes = more;
    for (ptrdiff_t got; done < size && (got = library.data(rar, bytes + done, (size_t)(size - done))) != 0; done += got) if (got < 0) { result = (int)got; break; }
    if (done != size) { if (result >= 0) result = -30; break; }
    snprintf(file, sizeof file, "%s/%s", folder, texture_name_start(said));
    FILE *to = fopen(file, "wb");
    int wrote = to && fwrite(bytes, 1, (size_t)size, to) == (size_t)size;
    if (to && fclose(to)) wrote = 0;
    if (!wrote) { fprintf(stderr, "texture pack: can't write %s\n", file); result = -30; break; }
  }
  if (result < 0 && result != -20) fprintf(stderr, "texture pack: the .rar can't be read: %s\n", library.error(rar) ? library.error(rar) : "no reason given");
  library.read_free(rar);
  free(bytes);
  if (stopped || result != 1) return 0;
  snprintf(file, sizeof file, "%s/%s", folder, WHOLE);
  FILE *mark = fopen(file, "wb");
  if (mark) fclose(mark);
  return 1;
}
#else
#include <dirent.h>

int pack_kind(const char *path) {
  struct stat about;
  return stat(path, &about) ? PACK_IS_NONE : S_ISDIR(about.st_mode) ? PACK_IS_FOLDER : PACK_IS_FILE;
}
FILE *pack_open(const char *path) { return fopen(path, "rb"); }
void pack_each(const char *folder, void (*see)(void *of, const char *name, int is_folder, uint64_t size), void *of) {
  DIR *dir = opendir(folder);
  struct dirent *item;
  while (dir && (item = readdir(dir))) {
    char path[ROOM];
    struct stat about;
    if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, "..") || snprintf(path, sizeof path, "%s/%s", folder, item->d_name) >= (int)sizeof path || stat(path, &about)) continue;
    see(of, item->d_name, S_ISDIR(about.st_mode), (uint64_t)about.st_size);
  }
  if (dir) closedir(dir);
}
FILE *pack_create(const char *path) { return fopen(path, "wb"); }
void pack_make_folder(const char *path) { mkdir(path, 0755); }
void pack_clean(void) {}
int pack_unrar(const char *path, char *folder, size_t room, int (*stop)(void *of), void *of) {
  (void)path, (void)folder, (void)room, (void)stop, (void)of, (void)UNPACKED, (void)WHOLE;
  return 0;
}
#endif

const char *pack_folder(void) {
  static const char *folder;
  if (folder) return folder;
  const char *named = getenv("WII_RECOMP_TEXTURES");
  // An installed game runs from the folder "runtime" inside its own (release/launcher).
  const char *found = named && *named ? named : pack_kind("../install.json") == PACK_IS_FILE ? "../Textures" : "Textures";
  pack_make_folder(found);
  return folder = found;
}
