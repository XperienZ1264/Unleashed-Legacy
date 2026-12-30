// The pictures of the map's screens (map_screens.c), drawn from shapes: a sign and a view for each
// country, the two Sonics' marks, the ranks' letters and what the extras are.
#pragma once
#include "ui_canvas.h"

enum { ART_APOTOS, ART_MAZURI, ART_HOLOSKA, ART_SPAGONIA, ART_CHUN_NAN, ART_SHAMAR, ART_ADABAT, ART_EGGMANLAND, ART_COUNTRIES };
void map_art_sign(UiCanvas *c, int country, float x, float y, float r);  // -1 for one still unknown.
enum { ART_DAY, ART_NIGHT, ART_BOSS };
void map_art_view(UiCanvas *c, int country, int when, float x, float y, float w, float h);
void map_art_when(UiCanvas *c, int when, float x, float y, float r);  // A sun, a moon or a warning.
void map_art_rank(UiCanvas *c, int rank, float x, float y, float high);  // 0 for C, to 3 for S.
void map_art_extra(UiCanvas *c, int which, float x, float y, float r);  // Art, music, videos and documents.
