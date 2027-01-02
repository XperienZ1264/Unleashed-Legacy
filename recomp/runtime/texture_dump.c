// The game's own textures as PNGs (texture_dump.h), in folders that say what they are of.
//
// The game's .onz files hold others by name, one inside another, down to Sega's pictures ("GVRT"):
// "load_main_game/stage011/common_save.onz/gimmick_stage011.one/archive.one/texture.one/barricade.gvr".
// That tells where a picture goes, and its own name goes before the one a pack needs. One that is in
// many places is written once: in its stage's folder, or its country's, or the one for all the stages.
#include "texture_dump.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "disc_pack.h"
#include "gx.h"
#include "texture_files.h"
#include "texture_names.h"

enum { ROOM = 1024, WORKERS = 4, SEEN = 1 << 16, MOST = 1024, LONGEST = 250 };
typedef const char *Words[2];  // In Spanish and in English.
static int english;

// ---- What is what.
enum { APOTOS, MAZURI, HOLOSKA, SPAGONIA, CHUN_NAN, SHAMAR, ADABAT, EGGMANLAND, COUNTRIES };
static const char *const countries[COUNTRIES] = {"Apotos", "Mazuri", "Holoska", "Spagonia", "Chun-nan", "Shamar", "Adabat", "Eggmanland"};
static const struct { int number, country; Words name; } stages[] = {
  {11, APOTOS, {"Día 1", "Day 1"}}, {12, APOTOS, {"Día 2", "Day 2"}}, {111, APOTOS, {"Noche 1", "Night 1"}}, {112, APOTOS, {"Noche 2", "Night 2"}}, {116, APOTOS, {"Templo", "Temple"}},
  {15, MAZURI, {"Jefe Egg Beetle", "Boss Egg Beetle"}},
  {21, HOLOSKA, {"Día 1", "Day 1"}}, {22, HOLOSKA, {"Día 2", "Day 2"}}, {121, HOLOSKA, {"Noche 1", "Night 1"}}, {122, HOLOSKA, {"Noche 2", "Night 2"}}, {125, HOLOSKA, {"Jefe Dark Moray", "Boss Dark Moray"}}, {126, HOLOSKA, {"Templo", "Temple"}},
  {31, SPAGONIA, {"Día 1", "Day 1"}}, {32, SPAGONIA, {"Día 2", "Day 2"}}, {33, SPAGONIA, {"Día 3", "Day 3"}}, {35, SPAGONIA, {"Jefe Egg Devil Ray", "Boss Egg Devil Ray"}}, {131, SPAGONIA, {"Noche 1", "Night 1"}}, {136, SPAGONIA, {"Templo", "Temple"}},
  {41, CHUN_NAN, {"Día 1", "Day 1"}}, {42, CHUN_NAN, {"Día 2", "Day 2"}}, {43, CHUN_NAN, {"Día 3", "Day 3"}}, {45, CHUN_NAN, {"Día 5", "Day 5"}}, {141, CHUN_NAN, {"Noche 1", "Night 1"}}, {142, CHUN_NAN, {"Noche 2", "Night 2"}},
  {145, CHUN_NAN, {"Jefe Dark Gaia Phoenix", "Boss Dark Gaia Phoenix"}}, {146, CHUN_NAN, {"Templo", "Temple"}},
  {51, SHAMAR, {"Día 1", "Day 1"}}, {52, SHAMAR, {"Día 2", "Day 2"}}, {151, SHAMAR, {"Noche 1", "Night 1"}}, {152, SHAMAR, {"Noche 2", "Night 2"}}, {155, SHAMAR, {"Jefe Dark Guardian", "Boss Dark Guardian"}}, {156, SHAMAR, {"Templo", "Temple"}},
  {61, ADABAT, {"Día 1", "Day 1"}}, {62, ADABAT, {"Día 2", "Day 2"}}, {65, ADABAT, {"Jefe Egg Lancer", "Boss Egg Lancer"}}, {161, ADABAT, {"Noche 1", "Night 1"}}, {162, ADABAT, {"Noche 2", "Night 2"}}, {166, ADABAT, {"Templo", "Temple"}},
  {71, EGGMANLAND, {"Día 1", "Day 1"}}, {72, EGGMANLAND, {"Día 2", "Day 2"}}, {75, EGGMANLAND, {"Jefe Dark Gaia", "Boss Dark Gaia"}}, {171, EGGMANLAND, {"Noche 1", "Night 1"}}, {172, EGGMANLAND, {"Noche 2", "Night 2"}},
  {174, EGGMANLAND, {"Jefe Egg Dragoon", "Boss Egg Dragoon"}}, {175, EGGMANLAND, {"Jefe Dark Gaia, segunda forma", "Boss Dark Gaia, second form"}}, {176, EGGMANLAND, {"Templo", "Temple"}},
};
enum { STAGES = sizeof stages / sizeof stages[0] };

// The first whose text is in the path is right. In a stage's files, the kind of thing it is.
typedef struct { const char *in; Words folder; } Rule;
static const Rule kinds[] = {
  {"/stage_texture", {"Escenario", "Scenery"}}, {"/enemy_life_gauge", {"Marcadores", "Counters"}}, {"/enemy_", {"Enemigos", "Enemies"}}, {"/gimmick_", {"Objetos", "Objects"}}, {"/radar", {"Marcadores", "Counters"}},
  {"/stage_item", {"Avisos", "Notices"}}, {"/common_save_local", {"Avisos", "Notices"}}, {"", {"Efectos", "Effects"}},
};
// For the rest, the whole folder, from what matters the most to the least: a picture in several goes by the first.
static const Rule places[] = {
  {"/cmn_sv_sonic", {"Personajes/Sonic", "Characters/Sonic"}}, {"/cmn_sv_evil", {"Personajes/Werehog", "Characters/Werehog"}}, {"/cmn_sv_super", {"Personajes/Super Sonic", "Characters/Super Sonic"}},
  {"/cmn_sv_entrance", {"Personajes/Sonic en los templos", "Characters/Sonic in the temples"}},
  {"/load_main_game/stage", {0, 0}},  // By its stage.
  {"/model_chip", {"Personajes/Chip", "Characters/Chip"}}, {"/model_item_chip", {"Personajes/Chip", "Characters/Chip"}}, {"/model_tornado", {"Personajes/Tornado", "Characters/Tornado"}}, {"/model_npc", {"Personajes/Gente", "Characters/People"}},
  {"/model_item", {"Objetos para coleccionar", "Collectibles"}}, {"/model_ring", {"Objetos para coleccionar", "Collectibles"}}, 
  {"worldmap", {"Mapa del mundo", "World map"}}, {"/world/", {"Mapa del mundo", "World map"}}, {"ui_world", {"Mapa del mundo", "World map"}},
  {"/cockpit_evil", {"Marcadores/Werehog", "Counters/Werehog"}}, {"/cockpit_sonic", {"Marcadores/Sonic", "Counters/Sonic"}}, {"/cockpit_ssonic", {"Marcadores/Super Sonic", "Counters/Super Sonic"}}, {"/cockpit_entrance", {"Marcadores/Templos", "Counters/Temples"}},
  {"_result", {"Marcadores/Resultados", "Counters/Results"}}, {"_start", {"Marcadores/Comienzo del nivel", "Counters/Stage start"}}, {"_qte", {"Marcadores/Botones de acción rápida", "Counters/Quick-time buttons"}},
  {"/capital/ui_capital_mykonos", {"Ciudades/Apotos", "Towns/Apotos"}}, {"/capital/ui_capital_africa", {"Ciudades/Mazuri", "Towns/Mazuri"}}, {"/capital/ui_capital_tundra", {"Ciudades/Holoska", "Towns/Holoska"}},
  {"/capital/ui_capital_eu", {"Ciudades/Spagonia", "Towns/Spagonia"}}, {"/capital/ui_capital_china", {"Ciudades/Chun-nan", "Towns/Chun-nan"}}, {"/capital/ui_capital_petra", {"Ciudades/Shamar", "Towns/Shamar"}}, {"/capital/ui_capital_beach", {"Ciudades/Adabat", "Towns/Adabat"}},
  {"/npctalk_bgchar_tbg_myk", {"Ciudades/Apotos/Charlas", "Towns/Apotos/Talks"}}, {"/npctalk_bgchar_tbg_afr", {"Ciudades/Mazuri/Charlas", "Towns/Mazuri/Talks"}}, {"/npctalk_bgchar_tbg_tun", {"Ciudades/Holoska/Charlas", "Towns/Holoska/Talks"}},
  {"/npctalk_bgchar_tbg_eu", {"Ciudades/Spagonia/Charlas", "Towns/Spagonia/Talks"}}, {"/npctalk_bgchar_tbg_chi", {"Ciudades/Chun-nan/Charlas", "Towns/Chun-nan/Talks"}}, {"/npctalk_bgchar_tbg_pet", {"Ciudades/Shamar/Charlas", "Towns/Shamar/Talks"}},
  {"/npctalk_bgchar_tbg_bea", {"Ciudades/Adabat/Charlas", "Towns/Adabat/Talks"}}, {"/csd_ui_cap", {"Ciudades/Comunes", "Towns/Common"}}, {"/npctalk_bgchar", {"Ciudades/Comunes", "Towns/Common"}},
  {"/npctalk_talk", {"Textos/@/Charlas", "Texts/@/Talks"}}, {"/movie_Subtitle", {"Textos/@/Subtítulos", "Texts/@/Subtitles"}}, {"/strap", {"Textos/@/Aviso de la correa", "Texts/@/Strap notice"}},
  {"/gallery/texture/exbg_art", {"Galería/Ilustraciones", "Gallery/Illustrations"}}, {"/gallery/texture/exbg_bgm", {"Galería/Música", "Gallery/Music"}}, {"/gallery/texture/exbg_doc", {"Galería/Documentos", "Gallery/Documents"}},
  {"/gallery/font", {"Textos/@/Galería", "Texts/@/Gallery"}}, {"/gallery/", {"Galería", "Gallery"}}, {"/credit_", {"Créditos", "Credits"}},
  {"/title/", {"Menús/Título", "Menus/Title"}}, {"/option/", {"Menús/Opciones", "Menus/Options"}}, {"/file_select/", {"Menús/Partidas", "Menus/Save files"}}, {"/save/", {"Menús/Partidas", "Menus/Save files"}}, {"caution", {"Menús/Advertencias", "Menus/Warnings"}},
  {"/work/ui_mainmenu", {"Menús/Menú principal", "Menus/Main menu"}}, {"/work/ui_extra", {"Menús/Extras", "Menus/Extras"}}, {"/work/ui_medal", {"Menús/Medallas", "Menus/Medals"}}, {"/startup_save", {"Menús/Carga", "Menus/Loading"}},
  {"/font/", {"Textos/@/Menús y avisos", "Texts/@/Menus and notices"}}, {"cnv", {"Textos/@/Otros", "Texts/@/Others"}},
  {"/talkqte", {"Ciudades/Comunes", "Towns/Common"}}, {"/cockpit/", {"Menús/Otros", "Menus/Others"}}, {"/itemget", {"Menús/Otros", "Menus/Others"}}, {"/work/ui_", {"Menús/Otros", "Menus/Others"}}, {"/csd_", {"Menús/Otros", "Menus/Others"}}, {"", {"Otros", "Others"}},
};
enum { PLACES = sizeof places / sizeof places[0], BY_LANGUAGE = PLACES };
// The files of one language, or of one alone among them.
static const Rule languages[] = {{"one_wii_lUS/", {"Inglés", "English"}}, {"one_wii_lSPA/", {"Español", "Spanish"}}, {"one_wii_lFRA/", {"Francés", "French"}}, {"one_wii_lGER/", {"Alemán", "German"}}, {"one_wii_lITA/", {"Italiano", "Italian"}},
  {"_US.onz", {"Inglés", "English"}}, {"_UK.onz", {"Inglés", "English"}}, {"_SPA.onz", {"Español", "Spanish"}}, {"_FRA.onz", {"Francés", "French"}}, {"_GER.onz", {"Alemán", "German"}}, {"_ITA.onz", {"Italiano", "Italian"}}, {"_JAP.onz", {"Japonés", "Japanese"}},
  {"_NET.onz", {"Holandés", "Dutch"}},
  {"", {"Japonés", "Japanese"}}};  // The ones with no language are the first version's.
static const Rule *rule_for(const Rule *rules, const char *path) { while (!strstr(path, rules->in)) rules++; return rules; }

static int stage_of(const char *path) {
  const char *at = strstr(path, "/load_main_game/stage");
  const int number = at ? atoi(at + 21) : 0;
  for (int i = 0; i < STAGES; i++) if (stages[i].number == number) return i;
  return -1;
}

// ---- Every picture, once.
typedef struct {
  TextureName name;
  int levels, place;       // `place` counts up in `places`, and past them for the files of one language.
  char *path;              // Where it was found, by the best of its places.
  uint64_t stages;         // The stages it is in, if that is its place.
  uint8_t *png;
  size_t size;
} Picture;
static Picture *pictures;
static int pictures_count, slots[SEEN];
static char **files;
static int files_count, files_room, next_file, failed;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, decoder = PTHREAD_MUTEX_INITIALIZER;

static void find(void *of, const char *name, int is_folder, uint64_t size) {
  char path[ROOM];
  size_t length = strlen(name);
  (void)size;
  if (snprintf(path, sizeof path, "%s/%s", (const char *)of, name) >= (int)sizeof path) return;
  if (is_folder) { pack_each(path, find, path); return; }
  if (length < 5 || strcmp(name + length - 4, ".onz")) return;
  if (files_count == files_room) {
    char **more = realloc(files, (size_t)(files_room = files_room ? files_room * 2 : 1024) * sizeof *files);
    if (!more) exit(1);
    files = more;
  }
  files[files_count++] = strdup(path);
}

// Notes one more place a picture is in. Returns its number if it is new and still has to be made, or -1.
static int noted(const TextureName *name, int levels, const char *path) {
  const int stage = stage_of(path), only = !strncmp(path, "/one_wii_l", 10);
  const int place = only ? BY_LANGUAGE : (int)(rule_for(places, path) - places);
  const uint64_t bit = stage >= 0 && !only ? 1ull << stage : 0;
  uint32_t at = (uint32_t)((name->picture ^ name->palette * 3) >> 16) % SEEN;
  int fresh = -1;
  pthread_mutex_lock(&lock);
  for (; slots[at]; at = (at + 1) % SEEN) {
    const TextureName *other = &pictures[slots[at] - 1].name;
    if (other->picture == name->picture && other->palette == name->palette && other->width == name->width && other->height == name->height && other->format == name->format) break;
  }
  if (!slots[at] && pictures_count < SEEN / 2) {
    fresh = pictures_count++, slots[at] = fresh + 1;
    pictures[fresh] = (Picture){.name = *name, .levels = levels, .place = place, .path = strdup(path)};
  }
  if (slots[at]) {
    Picture *p = &pictures[slots[at] - 1];
    p->stages |= bit;
    if (place < p->place || (place == p->place && strcmp(path, p->path) < 0)) free(p->path), p->path = strdup(path), p->place = place;
  }
  pthread_mutex_unlock(&lock);
  return fresh;
}

static size_t chunk(uint8_t *to, const char *type, const uint8_t *data, uint32_t size) {
  memcpy(to + 4, type, 4);
  if (size) memcpy(to + 8, data, size);
  const uint32_t sum = (uint32_t)crc32(crc32(0, to + 4, 4), to + 8, size);
  for (int i = 0; i < 4; i++) to[i] = (uint8_t)(size >> (24 - i * 8)), to[8 + size + (uint32_t)i] = (uint8_t)(sum >> (24 - i * 8));
  return size + 12;
}

static void make_png(Picture *p, const uint8_t *rgba) {
  const uint32_t width = p->name.width, height = p->name.height;
  const size_t row = (size_t)width * 4;
  uLongf size = compressBound((uLong)((row + 1) * height));
  uint8_t *lines = malloc((row + 1) * height), *packed = malloc(size), *png = 0;
  const uint8_t head[13] = {0, 0, (uint8_t)(width >> 8), (uint8_t)width, 0, 0, (uint8_t)(height >> 8), (uint8_t)height, 8, 6};
  if (lines && packed) {
    for (uint32_t y = 0; y < height; y++) lines[(row + 1) * y] = 0, memcpy(lines + (row + 1) * y + 1, rgba + row * y, row);
    if (compress2(packed, &size, lines, (uLong)((row + 1) * height), 6) == Z_OK && (png = malloc(size + 64))) {
      size_t at = 8;
      memcpy(png, "\x89PNG\r\n\x1a\n", 8);
      at += chunk(png + at, "IHDR", head, 13), at += chunk(png + at, "IDAT", packed, (uint32_t)size), at += chunk(png + at, "IEND", head, 0);
      pthread_mutex_lock(&lock);
      pictures[p - pictures].png = png, pictures[p - pictures].size = at;
      pthread_mutex_unlock(&lock);
    }
  }
  free(lines), free(packed);
}

static void look_through(const uint8_t *all, uint32_t bytes, const char *path, uint8_t *rgba) {
  int number = 0, several = 0;
  for (uint32_t i = 0; i + 16 < bytes; i++) several += all[i] == 'G' && !memcmp(all + i, "GVRT", 4);
  for (uint32_t i = 0; i + 16 < bytes; i++) {
    const uint8_t *p = all + i;
    if (p[0] != 'G' || memcmp(p, "GVRT", 4)) continue;
    const int flags = p[10], format = p[11], own_palette = format == 8 || format == 9;
    const uint32_t width = (uint32_t)p[12] << 8 | p[13], height = (uint32_t)p[14] << 8 | p[15], colors = !own_palette ? 0 : format == 8 ? 32 : 512;
    if (!width || !height || width > MOST || height > MOST || format > 14 || format == 7 || (format > 9 && format != 14) || (own_palette && !(flags & 8))) continue;
    const uint32_t much = gx_decode_picture(0, 0, 0, format, width, height, 0);
    if (!much || (uint64_t)i + 16 + colors + much > bytes) continue;
    const uint8_t *data = p + 16 + colors, *palette = own_palette ? p + 16 : 0;
    const TextureName name = texture_name(data, much, palette, format, width, height);
    char own[ROOM];
    number++;
    if (several > 1) snprintf(own, sizeof own, "%s_%02d", path, number);
    const int fresh = noted(&name, flags & 1, several > 1 ? own : path);
    if (fresh < 0) continue;
    memset(rgba, 0, (size_t)width * height * 4);
    pthread_mutex_lock(&decoder);
    gx_decode_picture(data, palette, flags >> 4 & 3, format, width, height, rgba);
    pthread_mutex_unlock(&decoder);
    make_png(&pictures[fresh], rgba);
  }
}

// A file of files begins with "one.", how many, and for each 56 letters of name, where it is and its size.
static void look_in(const uint8_t *all, uint32_t bytes, const char *path, uint8_t *rgba, int depth) {
  enum { ENTRY = 64, NAME = 56 };
  const uint32_t count = bytes > 8 && !memcmp(all, "one.", 4) ? (uint32_t)all[7] << 24 | (uint32_t)all[6] << 16 | (uint32_t)all[5] << 8 | all[4] : 0;
  if (!count || count > (bytes - 8) / ENTRY || depth > 8) { look_through(all, bytes, path, rgba); return; }
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t *e = all + 8 + i * ENTRY, *n = e + NAME;
    const uint32_t at = (uint32_t)n[3] << 24 | (uint32_t)n[2] << 16 | (uint32_t)n[1] << 8 | n[0], size = (uint32_t)n[7] << 24 | (uint32_t)n[6] << 16 | (uint32_t)n[5] << 8 | n[4];
    char inside[ROOM];
    if (at > bytes || size > bytes - at || snprintf(inside, sizeof inside, "%s/%.*s", path, NAME, (const char *)e) >= (int)sizeof inside) continue;
    look_in(all + at, size, inside, rgba, depth + 1);
  }
}

static void look(const char *path, uint8_t *rgba) {
  FILE *file = pack_open(path);
  long size = file && !fseek(file, 0, SEEK_END) ? ftell(file) : 0;
  uint8_t *packed = size > 0 ? malloc((size_t)size) : 0, *all = 0;
  uint32_t bytes = 0;
  if (packed && !fseek(file, 0, SEEK_SET) && fread(packed, 1, (size_t)size, file) == (size_t)size) all = disc_unpack(packed, (uint32_t)size, &bytes);
  if (file) fclose(file);
  free(packed);
  const char *inside = strstr(path, "/files/");
  if (all) look_in(all, bytes, inside ? inside + 6 : path, rgba, 0);
  free(all);
}

static void *work(void *nothing) {
  uint8_t *rgba = malloc(MOST * MOST * 4);
  while (rgba) {
    pthread_mutex_lock(&lock);
    int at = next_file < files_count ? next_file++ : -1;
    if (at >= 0 && at % 200 == 0) printf("%d / %d\n", at, files_count), fflush(stdout);
    pthread_mutex_unlock(&lock);
    if (at < 0) break;
    look(files[at], rgba);
  }
  free(rgba);
  return nothing;
}

// ---- Writing them.
static void folder_of(const Picture *p, char out[ROOM]) {
  const char *language = rule_for(languages, p->path)->folder[english];
  if (p->place == BY_LANGUAGE) { snprintf(out, ROOM, "%s/%s/%s", english ? "Texts" : "Textos", language, strstr(p->path, "/npctalk") ? english ? "Talks" : "Charlas" : english ? "Menus and notices" : "Menús y avisos"); return; }
  const char *folder = places[p->place].folder[english];
  if (!folder) {
    const char *kind = rule_for(kinds, p->path)->folder[english], *all = english ? "Stages" : "Niveles";
    int country = -1, stage = -1, several = 0;
    for (int i = 0; i < STAGES; i++) {
      if (!(p->stages >> i & 1)) continue;
      if (country >= 0 && country != stages[i].country) { snprintf(out, ROOM, "%s/%s/%s", all, english ? "In several countries" : "En varios países", kind); return; }
      several += stage >= 0, country = stages[i].country, stage = i;
    }
    if (stage < 0) snprintf(out, ROOM, "%s/%s", all, kind);
    else if (several) snprintf(out, ROOM, "%s/%s/%s/%s", all, countries[country], english ? "In several stages" : "En varios niveles", kind);
    else snprintf(out, ROOM, "%s/%s/%s (stage%03d)/%s", all, countries[country], stages[stage].name[english], stages[stage].number, kind);
    return;
  }
  const char *at = strchr(folder, '@');
  if (at) snprintf(out, ROOM, "%.*s%s%s", (int)(at - folder), folder, language, at + 1);
  else snprintf(out, ROOM, "%s", folder);
}

static void make_folders(char *path, size_t from) {
  for (char *p = path + from; *p; p++) if (*p == '/') *p = 0, pack_make_folder(path), *p = '/';
}

// The name the game's makers gave it, with nothing a file's can't have.
static void own_name(const Picture *p, char *out, size_t room) {
  const char *from = strrchr(p->path, '/') + 1;
  size_t count = 0;
  for (; *from && count + 1 < room; from++) {
    if (!strncmp(from, ".gvr", 4) || !strncmp(from, ".onz", 4) || !strncmp(from, ".nep", 4)) { from += 3; continue; }
    const char c = *from;
    out[count++] = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' ? c : '_';
  }
  while (count && out[count - 1] == '_') count--;
  out[count] = 0;
}

static int by_folder(const void *a, const void *b) { return strcmp(((const Picture *)a)->path, ((const Picture *)b)->path); }

static int write_all(const char *to) {
  char path[ROOM * 3], folder[ROOM], said[96], name[64], full[ROOM * 2] = "";
  int written = 0;
#ifdef _WIN32
  if (!_fullpath(full, to, sizeof full)) *full = 0;
#endif
  pack_make_folder(to);
  snprintf(path, sizeof path, "%s/%s", to, english ? "Texture list.csv" : "Lista de texturas.csv");
  FILE *list = pack_create(path);
  if (list) fprintf(list, "\xef\xbb\xbf%s\r\n", english ? "Name;Size;Folder;Stages;File" : "Nombre;Tamaño;Carpeta;Niveles;Archivo");
  qsort(pictures, (size_t)pictures_count, sizeof *pictures, by_folder);
  for (int i = 0; i < pictures_count; i++) {
    Picture *p = &pictures[i];
    folder_of(p, folder);
    texture_name_say(&p->name, p->levels, said, sizeof said);
    // Windows takes paths of some 260 letters: the name gives way.
    int spare = LONGEST - (int)(strlen(full) + strlen(folder) + strlen(said) + 8);
    own_name(p, name, spare < 2 ? 1 : spare < (int)sizeof name ? (size_t)spare : sizeof name);
    snprintf(path, sizeof path, "%s/%s/%s%s%s.png", to, folder, name, *name ? "__" : "", said);
    FILE *file = p->png ? pack_create(path) : 0;
    if (!file && p->png) make_folders(path, strlen(to) + 1), file = pack_create(path);
    int good = file && fwrite(p->png, 1, p->size, file) == p->size;
    if (file && fclose(file)) good = 0;
    if (good) written++;
    else if (!failed++) printf("! %s\n", path);
    if (!list) continue;
    fprintf(list, "%s;%ux%u;%s;", name, p->name.width, p->name.height, folder);
    for (int k = 0, any = 0; k < STAGES; k++) if (p->stages >> k & 1) fprintf(list, "%s%s %s", any++ ? ", " : "", countries[stages[k].country], stages[k].name[english]);
    fprintf(list, ";%s.png\r\n", said);
  }
  if (list) fclose(list);
  return written;
}

int texture_dump(const char *disc, const char *to, int in_english) {
  char folder[ROOM];
  pthread_t threads[WORKERS];
  int started = 0;
  _Static_assert(STAGES <= 64, "a picture's stages are the bits of a word");
  english = in_english;
  snprintf(folder, sizeof folder, "%s/files", disc);
  pack_each(folder, find, folder);
  if (!files_count) { printf(english ? "No game files in: %s\n" : "No hay archivos del juego en: %s\n", folder); return 1; }
  if (!(pictures = calloc(SEEN / 2, sizeof *pictures))) return 1;
  while (started < WORKERS && !pthread_create(&threads[started], 0, work, 0)) started++;
  if (!started) work(0);
  while (started) pthread_join(threads[--started], 0);
  printf(english ? "%d / %d\nWriting the pictures...\n" : "%d / %d\nGuardando las imagenes...\n", files_count, files_count), fflush(stdout);
  const int written = write_all(to);
  printf(english ? "%d textures in: %s\n" : "%d texturas en: %s\n", written, to);
  if (failed) printf(english ? "%d could not be written\n" : "%d no se pudieron guardar\n", failed);
  return failed != 0;
}
