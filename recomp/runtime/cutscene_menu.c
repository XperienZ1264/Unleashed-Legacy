// The pause menu in Sonic Unleashed's cutscenes (cutscene_menu.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "cutscene_menu.h"
#include "menu_letters.h"
#include "mouse_pointer.h"
#include "pause_menu.h"
#include "strap_skip.h"
#include "timeline.h"
#include "video_menu.h"

// The menu, in the game's scripting language (Squirrel). Its pictures are the day stages'
// pause screen, cp_so_pause.one, and their pointer, both inside cockpit_sonic.one. A script
// function that waits calls ::suspend(), which gives the frame back to the game.
static const char menu_script[] =
"class CCutscenePause\n{\n"
"	ok_ = 0;\n	open_ = 0;\n	shown_ = 0;\n	row_ = 0;\n"
"	data_ = null;\n	obj_ = null;\n	cursor_data_ = null;\n	cursor_ = null;\n	cursor_on_ = 0;\n	rate_ = 1.0;\n"
"	constructor() {}\n"
"	function Ask( n ) { return ::g_CMainSeqManager.CheckSkipMovie( 1000 + n ); }\n"
"	function File() { return \"load_main_game/etc/cockpit_sonic.one\"; }\n"
"	function Row( i ) { return i ? \"so_pause_index02\" : \"so_pause_index01\"; }\n"
"	function Load()\n	{\n"
"		local one = ::allone_.at( File() );\n"
"		while( !::allone_.isLoad() ) ::suspend();\n"
"		local i = one.GetChildIndex( \"cp_so_pause.one\" );\n"
"		local c = one.GetChildIndex( \"ui_pointer.one\" );\n"
"		if( i < 0 || c < 0 ) return;\n"
// Now, since what follows takes its own copy of the pictures.
"		if( !Ask( 0 ) ) return;\n"
"		data_ = Anim2dDataMan();\n"
"		data_.AddFromOneInstance( one.at( i ) );\n"
"		obj_ = CAnim2dObject();\n"
"		obj_.RegistProject( data_, \"cp_so_pause\" );\n"
"		cursor_data_ = Anim2dDataMan();\n"
"		cursor_data_.AddFromOneInstance( one.at( c ) );\n"
"		cursor_ = CAnim2dObject();\n"
"		cursor_.RegistProject( cursor_data_, \"ui_pointer\" );\n"
"		foreach( o in [ obj_, cursor_ ] ) { o.PlayAll(); o.StopAll(); o.HideAll(); }\n"
"		ok_ = 1;\n"
"	}\n"
"	function End()\n	{\n"
"		if( obj_ != null ) { obj_.StopAll(); obj_.HideAll(); cursor_.StopAll(); cursor_.HideAll(); }\n"
"		shown_ = 0;\n"
"		::suspend();\n"
"		obj_ = null;\n		data_ = null;\n		cursor_ = null;\n		cursor_data_ = null;\n"
"		::allone_.erase( File() );\n"
"	}\n"
"	function Update()\n	{\n"
"		if( shown_ ) { obj_.Update( ::dtime_ * rate_ ); cursor_.Update( ::dtime_ ); }\n"
"	}\n"
"	function Draw()\n	{\n"
"		if( !shown_ ) return;\n"
"		obj_.Draw( 0.0 );\n"
"		if( cursor_on_ ) cursor_.Draw( 0.0 );\n"
"	}\n"
// Its pictures come and go at four times their speed, since nothing can be chosen meanwhile.
"	function Wait( scene )\n	{\n"
"		for( local i = 0; i < 90; i++ )\n		{\n"
"			::suspend();\n"
"			if( obj_.CheckStop( scene ) ) return;\n"
"		}\n"
"	}\n"
"	function Light()\n	{\n"
"		obj_.Play( Row( row_ ), \"select\" );\n"
"		obj_.Play( Row( 1 - row_ ), \"idle\" );\n"
"	}\n"
// The row the mouse is on, or -1, and the pointer where the mouse is.
"	function Point()\n	{\n"
"		local x = Ask( 2 );\n"
"		if( x < 0 )\n		{\n"
"			if( cursor_on_ ) cursor_.Hide( \"sonic_pointer\" );\n"
"			cursor_on_ = 0;\n"
"			return -1;\n"
"		}\n"
"		local y = Ask( 3 );\n"
"		if( !cursor_on_ )\n		{\n"
"			cursor_.Appear( \"sonic_pointer\" );\n"
"			cursor_.Play( \"sonic_pointer\", \"idle\", \"REPEAT\" );\n"
"			cursor_on_ = 1;\n"
"		}\n"
"		cursor_.SetPos( \"sonic_pointer\", x.tofloat(), y.tofloat() );\n"
"		for( local i = 0; i < 2; i++ )\n		{\n"
"			local a = obj_.GetPos( Row( i ), \"hit_lu\" );\n"
"			local b = obj_.GetPos( Row( i ), \"hit_rd\" );\n"
"			if( a.x <= x && x <= b.x && a.y <= y && y <= b.y ) return i;\n"
"		}\n"
"		return -1;\n"
"	}\n"
"	function Pressed( key ) { return ::g_CScenarioManager.CheckPadInfo( \"PRESS\", key ); }\n"
// The same with the port's own menu, which is drawn over the picture: the script only tells it
// what is chosen. Returns what was.
"	function Modern()\n	{\n"
"		local choice = -1;\n"
"		while( choice < 0 )\n		{\n"
"			::suspend();\n"
"			local on = Ask( 9 + row_ );\n"
"			local to = on & 1;\n"
"			if( to == row_ && ( Pressed( \"UP\" ) || Pressed( \"DOWN\" ) ) ) to = 1 - row_;\n"
"			if( to != row_ ) { row_ = to; Ask( 5 ); }\n"
"			if( Pressed( \"START\" ) || Pressed( \"CANCEL\" ) ) { row_ = 0; choice = 0; }\n"
"			else if( Pressed( \"OK\" ) && !( on & 2 ) ) choice = row_;\n"
"		}\n"
"		Ask( choice ? 6 : 7 );\n"
"		for( local i = 0; i < 10; i++ ) { Ask( 11 + choice ); ::suspend(); }\n"
"		Ask( 13 );\n"
"		return choice;\n"
"	}\n"
// Returns 1 when the cutscene is to be skipped. It stays stopped then, since going on for
// the frame before it ends would be heard.
"	function Run()\n	{\n"
"		if( !Ask( 1 ) ) return 0;\n"
"		::g_MovieManager.Pause();\n"
"		open_ = 1;\n		row_ = 0;\n"
"		Ask( 4 );\n"
"		if( Ask( 8 ) )\n		{\n"
"			if( Modern() ) return 1;\n"
"			::g_MovieManager.Resume();\n"
"			open_ = 0;\n"
"			return 0;\n"
"		}\n"
"		shown_ = 1;\n		rate_ = 4.0;\n"
"		foreach( scene in [ \"BG_effect\", \"cp_so_pause_mf\", Row( 0 ), Row( 1 ) ] )\n		{\n"
"			obj_.Appear( scene );\n"
"			obj_.Play( scene, scene == \"BG_effect\" ? \"open_gy2_out\" : \"open\" );\n"
"		}\n"
"		Wait( Row( 1 ) );\n"
"		obj_.Play( \"cp_so_pause_mf\", \"idle\" );\n"
"		obj_.Play( \"BG_effect\", \"idle_gy2_out\" );\n"
"		rate_ = 1.0;\n"
"		Light();\n"
"		local choice = -1;\n"
"		while( choice < 0 )\n		{\n"
"			::suspend();\n"
"			local on = Point();\n"
"			local to = row_;\n"
"			if( 0 <= on ) to = on;\n"
"			else if( Pressed( \"UP\" ) || Pressed( \"DOWN\" ) ) to = 1 - row_;\n"
"			if( to != row_ ) { row_ = to; Light(); Ask( 5 ); }\n"
"			if( Pressed( \"START\" ) || Pressed( \"CANCEL\" ) ) { row_ = 0; choice = 0; Light(); }\n"
"			else if( Pressed( \"OK\" ) && ( 0 <= on || !cursor_on_ ) ) choice = row_;\n"
"		}\n"
"		rate_ = 4.0;\n"
"		Ask( choice ? 6 : 7 );\n"
"		obj_.Play( Row( choice ), \"decide\" );\n"
"		Wait( Row( choice ) );\n"
"		cursor_on_ = 0;\n"
"		obj_.Play( Row( choice ), \"sel_close\" );\n"
"		obj_.Play( Row( 1 - choice ), \"nsel_close\" );\n"
"		obj_.Play( \"cp_so_pause_mf\", \"close\" );\n"
"		obj_.Play( \"BG_effect\", \"close_gy2_out\" );\n"
"		foreach( scene in [ Row( 0 ), Row( 1 ), \"cp_so_pause_mf\", \"BG_effect\" ] )\n		{\n"
"			if( !obj_.CheckStop( scene ) ) Wait( scene );\n"
"			obj_.Hide( scene );\n"
"		}\n"
"		shown_ = 0;\n"
"		if( choice ) return 1;\n"
"		::g_MovieManager.Resume();\n"
"		open_ = 0;\n"
"		return 0;\n"
"	}\n"
"};\n"
"function CMovie::CheckPause( movie_no )\n{\n"
"	if( pause_ == null || !pause_.ok_ ) return ::g_CMainSeqManager.CheckSkipMovie( movie_no );\n"
"	pause_.Ask( 3 );\n"  // Each frame, to say the cutscene goes on.
"	if( !::g_CScenarioManager.CheckPadInfo( \"PRESS\", \"START\" ) ) return 0;\n"
"	return pause_.Run();\n"
"}\n";

// Where the script calls the menu: a piece of it that is there once, and what goes in its
// place. "@" is the menu's own text above. The gallery keeps its own keys, Start among them.
static const struct { const char *from, *to; } changes[] = {
  {"class CMovie\n{\n", "class CMovie\n{\n	pause_ = null;\n"},
  {"	LoadKeyNavi();\nMyDebugPrint(", "	LoadKeyNavi();\n	if( !IsMovieGallery() ) { pause_ = CCutscenePause(); pause_.Load(); }\nMyDebugPrint("},
  {"			if( ::g_CMainSeqManager.CheckSkipMovie( movie_no ) )", "			if( CheckPause( movie_no ) )"},
  {"	EndKeyNavi();\n				MyDebugComment(", "	if( pause_ != null ) { pause_.End(); pause_ = null; }\n	EndKeyNavi();\n				MyDebugComment("},
  // Running the movie sets it going again, so it isn't run while the menu is open.
  {"	::g_MovieManager.Exec();\n", "	if( pause_ == null || !pause_.open_ ) ::g_MovieManager.Exec();\n	if( pause_ != null ) pause_.Update();\n"},
  {"	if (obj_navi_ != null) obj_navi_.Draw(0.0);\n", "	if (obj_navi_ != null) obj_navi_.Draw(0.0);\n	if( pause_ != null ) pause_.Draw();\n"},
  {"function Construct() {", "@function Construct() {"},
};
enum { CHANGES = sizeof changes / sizeof changes[0] };

// Leaves out comments, spaces at the ends of lines and empty lines, which makes the room for
// the menu: the new text goes where the old one was. Returns the new length.
static size_t without_comments(const char *from, char *to) {
  size_t length = 0, line = 0;
  char quote = 0;
  while (*from) {
    if (!quote && from[0] == '/' && from[1] == '/') {
      while (*from && *from != '\n') from++;
    } else if (!quote && from[0] == '/' && from[1] == '*') {
      const char *end = strstr(from + 2, "*/");
      from = end ? end + 2 : from + strlen(from);
    } else if (*from == '\r') {
      from++;
    } else if (*from == '\n') {
      while (length > line && (to[length - 1] == ' ' || to[length - 1] == '\t')) length--;
      if (length > line) to[length++] = '\n', line = length;
      quote = 0, from++;
    } else {
      if (*from == '"' && (from[-1] != '\\' || !quote)) quote = !quote;
      to[length++] = *from++;
    }
  }
  to[length] = 0;
  return length;
}

// Puts the menu in a plain copy of the script, which has room. Returns 0 when it isn't the
// script this was made for.
static int add_menu(char *text, size_t room) {
  for (int i = 0; i < CHANGES; i++) {
    char *at = strstr(text, changes[i].from);
    if (!at || strstr(at + 1, changes[i].from)) return 0;
    const char *to = changes[i].to, *menu = "";
    if (*to == '@') to++, menu = menu_script;
    size_t old = strlen(changes[i].from), words = strlen(to), added = strlen(menu) + words;
    if (strlen(text) + added - old + 1 > room) return 0;
    memmove(at + added, at + old, strlen(at + old) + 1);
    memcpy(at, menu, strlen(menu));
    memcpy(at + strlen(menu), to, words);
  }
  return 1;
}

void cutscene_menu_script(uint32_t text, uint32_t name) {
  strap_skip_script(text, name);  // The start-up script passes here too (strap_skip.c).
  static const char wanted[] = "data/etc/adventure/movie.nut";
  if (!name || !text || !host(name) || strncmp((const char *)host(name), wanted, sizeof wanted)) return;
  char *script = (char *)host(text);
  size_t length = strlen(script), room = length * 2 + sizeof menu_script + 4096;
  if (strstr(script, "CCutscenePause")) return;  // The game kept it from the last cutscene.
  char *copy = malloc(room);
  if (!copy) return;
  without_comments(script, copy);
  int added = add_menu(copy, room);
  size_t now = strlen(copy);
  if (added && now <= length) {
    memcpy(script, copy, now);
    memset(script + now, '\n', length - now);
    fprintf(stderr, "cutscene menu: added to the script (%zu of %zu bytes)\n", now, length);
  } else {
    fprintf(stderr, "cutscene menu: %s, so cutscenes have no menu\n", added ? "it doesn't fit in the script" : "the script isn't the one expected");
  }
  free(copy);
}

// The words: white on black, in a sheet a language of four lines, 256 by 128, with 4 bits a
// pixel and a palette of greys (RGB565) in no order. "Restart Stage", the second line, gives
// its place to the added row's in this cutscene's own copy, which goes when the cutscene does.
enum { SHEET_WIDE = 256, SHEET_HIGH = 128, SHEET_BYTES = SHEET_WIDE * SHEET_HIGH / 2, LINE_TOP = 28, LINE_HIGH = 28, COLORS = 16 };
static const struct { uint64_t hash; const char *words; } sheets[] = {
  {0x69e9544553238988ull, "ムービーをスキップ"},
  {0x406bec2c937cb4b7ull, "Skip Cutscene"},
  {0xf43caf5fced112ecull, "Passer la cinématique"},
  {0x74d268806df75326ull, "Sequenz überspringen"},
  {0x1d88abd557d51583ull, "Saltar cinemática"},
  {0x01eb0071710d62edull, "Salta filmato"},
};
enum { SHEETS = sizeof sheets / sizeof sheets[0] };

static uint64_t fnv(const uint8_t *data, uint32_t bytes) {
  uint64_t value = 1469598103934665603ull;
  for (uint32_t i = 0; i < bytes; i++) value = (value ^ data[i]) * 1099511628211ull;
  return value;
}

static void write_words(uint8_t *palette, const char *words) {
  static uint8_t cover[MENU_LETTERS_HEAVY_HIGH][MENU_LETTERS_HEAVY_WIDE];
  uint8_t *pixels = palette + COLORS * 2, nearest[256];
  menu_letters_heavy(words, (uint8_t)words[0] >= 0xe0, cover);
  for (int light = 0; light < 256; light++) {
    int best = 256;
    for (int i = 0; i < COLORS; i++) {
      int green = ((palette[i * 2] & 7) << 3 | palette[i * 2 + 1] >> 5) * 255 / 63, off = abs(green - light);
      if (off < best) best = off, nearest[light] = (uint8_t)i;
    }
  }
  for (uint32_t y = 0; y < LINE_HIGH; y++) {
    for (uint32_t x = 0; x < SHEET_WIDE; x++) {
      uint32_t row = LINE_TOP + y;
      uint8_t *at = pixels + ((row / 8) * (SHEET_WIDE / 8) + x / 8) * 32 + (row % 8) * 4 + (x % 8) / 2;
      uint8_t index = nearest[y < MENU_LETTERS_HEAVY_HIGH ? cover[y][x] : 0];
      *at = x & 1 ? (*at & 0xf0) | index : (*at & 15) | index << 4;
    }
  }
}

static int find_words(uint32_t from, uint32_t to) {
  static const uint8_t size[] = {SHEET_WIDE >> 8, SHEET_WIDE & 255, SHEET_HIGH >> 8, SHEET_HIGH & 255};
  int found = 0;
  for (uint32_t at = from; at < to - SHEET_BYTES - 64; at += 16) {
    uint8_t *image = (uint8_t *)host(at);
    if (memcmp(image, "GVRT", 4) || memcmp(image + 12, size, 4)) continue;
    uint64_t hash = fnv(image + 16 + COLORS * 2, SHEET_BYTES);
    for (int i = 0; i < SHEETS; i++) if (sheets[i].hash == hash) write_words(image + 16, sheets[i].words), found++;
  }
  return found;
}

// Asked about the mouse each frame of a cutscene, its menu open or not.
static _Atomic uint64_t asked_at;
int cutscene_menu_playing(void) { return asked_at && host_nanoseconds() - asked_at < 200000000ull; }

int cutscene_menu_ask(uint32_t number) {
  static float x, y;
  if (number >= CUTSCENE_MENU_ON || number == CUTSCENE_MENU_MOUSE_X || number == CUTSCENE_MENU_MOUSE_Y) asked_at = host_nanoseconds();
  switch (number) {
  case CUTSCENE_MENU_WORDS: {
    int found = find_words(0x90000000, 0x94000000) + find_words(0x80000000, 0x81800000);
    if (!found) fprintf(stderr, "cutscene menu: its words' picture isn't there, so this cutscene has no menu\n");
    return found > 0;
  }
  case CUTSCENE_MENU_MOUSE_X:
    mouse_pointer_offers();  // Which also says this is a menu, whatever is behind it.
    if (!mouse_pointer_at(&x, &y)) return -1;
    mouse_pointer_hides(0);  // The game's pointer is drawn, in place of the system's.
    return x < 0 ? 0 : (int)x;
  case CUTSCENE_MENU_MOUSE_Y:
    return (int)y;
  case CUTSCENE_MENU_MODERN:
    return video_settings_modern();
  case CUTSCENE_MENU_ON: case CUTSCENE_MENU_ON + 1: case CUTSCENE_MENU_CHOSEN: case CUTSCENE_MENU_CHOSEN + 1:
    mouse_pointer_offers();
    return pause_menu_choice(PAUSE_FILM, 0, 0, (int)(number - CUTSCENE_MENU_ON) & 1, number >= CUTSCENE_MENU_CHOSEN);
  case CUTSCENE_MENU_ENDS:
    pause_menu_choice_ends();
    return 0;
  }
  return 0;
}
