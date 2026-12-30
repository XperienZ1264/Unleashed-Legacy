// The names of Sonic Unleashed's stages (stage_names.h).
//
// They are in one_wii<language>/font/stage_select.onz: a folder of files packed with Nintendo's
// LZ11, holding a text (.fco) and the letters it is written with (.fte). The text has a group for
// each country, by name, and the letters are numbers: places on a picture, in the order they were
// first needed, which is different in every language. So which letter each one is was read off
// those pictures, once, and is written down here. What a mission asks for is in stage_call.onz, the
// same way, by a number of its own; in Japanese it has the readings of its characters after it.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "disc_pack.h"
#include "guest_memory.h"
#include "options_words.h"
#include "stage_names.h"

static const char *const letters[WORDS_LANGUAGES] = {  // A space has no picture and isn't here.
  "まずはジャンプでゴールを目指せ!カブドリフトきめろホミグアタック次々決ス敵飛ばライディくぐりぬけテさ12ピ集ノダメへ向かえム急げシュ&のび腕レチョコボ攻撃繰出つん投ちらウェハマAct月光街ポ裏通3風ふ星空丘ビ先手必勝ロ舞い上がれ究極殺技ガ逆う者無しモにな-BOS『エ・』降下障害物壊オ雪原大氷河神殿乱闘ネ何も三角跳パニ漆黒路地水道橋ペ宝探面浮ぶ寺院登竜滝闇夜続聖獣キ黄砂都灼熱岩山死霊谷4忘却祭壇満天渦潮海岸深緑遺跡サ第層本拠潜入製造工場あるゼ5最部融合炉前\?",
  "Usejumptorachglin!SDfCHAkBwdby12GRT,LW-I:M'vPEO[]FJqxVNZ\?DodgenaimwthQuckSp!Rlr",
  "SauteporindlRg'vé!FscmbAqMTàx.âCI:PFaisdeDérpgonqu!PlbtcÉvmAR'12CEfj-LWHl:VBwhkMêOS[]NGTy.èxJUàz\?",
  "SpringezumZl!Ntdoc-DfbKvRhVsaGHW12EUAkBwI:Mü'PäCößO[]yqFxLTJ\?SamleRingbvorGschwdk.!ftuzpEZ,",
  "Usailtopervgud!DSncFmbAhfPE12RàzMqW-HI:CVBwkùO[]N'TyGxL\?Arivaltgudosenzb!VcW-phmFSà",
  "¡UsaltopregRindm!HzucbqLvW-EúáAó¡Usaeldrpncuv!DgoimSPbjtázEVhR12CLñAyqW-HI:wkéJFf[B]NGMóxíZ\?",
};
static const char *const mission_letters[WORDS_LANGUAGES] = {
  "tesジャンプを使って、ゴールリグに向かおう!ドフトカブ華麗通過しよ!ホミアタック到達スエネ蹴散らそ目指せライディ狭い場所くぐり抜け10コ集め一度もダメ受ず制限時間内ウェの特徴覚えレチろんなショ格闘ボ攻撃マつで投げる冒険や戦幅広2必殺技新た習得力試みピ道切開こ5氷が隠され宝テム見何壊残少体…生きど着あふ敵すべ倒わ三角跳び気持ち壁登2ツュ伝移動738つかむれいうとたけちめさせまはしょぬあどけんじなくおほこきはひろっさわらゅみりにのすてもべ",
  "tesUjumpoakyrwhglin!ScDfbzHAB-dC10RGWvI'MxP5,FQJ2L738",
  "tesFaidupornl'vé!DgqAUTbm-Gfch.R10âàEÇxMîPy5,jÉS2C73Ramse280ing!",
  "tesGlangmiSprüzuZ!Ndoc-Df,KvEhVbP10RÜWLTkHMCäF5wBA2.73Samle280Ring!",
  "tesSalprgiundo!UDcfvAhm.-R10TzbIÈ'MàP,52E73Racogli280n!",
  "tes¡DaloprgRindm!UScuvq-ízhObé10AñLCófEáyxjMP5273¡Obtén280Rigs!",
};
static const char *const mission_group = "UNIQID";
static const char *const groups[STAGE_COUNTRIES] = {"mykonos", "africa", "tundra", "eu", "china", "petra", "beach", "eggman"};

enum { NAME_BYTES = 160, MISSIONS = 119, MOST_GLYPHS = 400, FIRST_CODE = 10 };
static char names[STAGE_COUNTRIES][STAGE_NAMES][NAME_BYTES], missions[MISSIONS][NAME_BYTES];

#define big disc_big

static int read_names(const uint8_t *text, uint32_t text_size, const uint8_t *font, uint32_t font_size, const char *letter, const char *const *group_names, int group_count, char (*to)[NAME_BYTES], uint32_t each) {
  // The letters: some pictures, by name, and then where each is on them.
  static const char *glyph[MOST_GLYPHS];
  static uint8_t glyph_bytes[MOST_GLYPHS];
  uint32_t at = 12, count;
#define LEFT(size, need) (at <= (size) && (need) <= (size) - at)
  if (font_size < 16 || text_size < 16) return 0;
  for (uint32_t i = big(font + 8); i; i--) {
    if (!LEFT(font_size, 4u) || big(font + at) > 256) return 0;
    at += 4 + (big(font + at) + 3) / 4 * 4 + 8;
  }
  if (!LEFT(font_size, 4u) || (count = big(font + at)) > MOST_GLYPHS) return 0;
  at += 4;
  if (!LEFT(font_size, count * 20)) return 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t *box = font + at + i * 20;
    float top, bottom;
    uint32_t bits = big(box + 8);
    memcpy(&top, &bits, 4), bits = big(box + 16), memcpy(&bottom, &bits, 4);
    if (bottom - top < 0.001f) { glyph[i] = " ", glyph_bytes[i] = 1; continue; }
    if (!*letter) return 0;
    uint8_t first = (uint8_t)*letter;
    glyph[i] = letter, glyph_bytes[i] = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    letter += glyph_bytes[i];
  }
  if (*letter) return 0;  // Another version of the game would have others.
  at = 12;
  int found = 0;
  for (uint32_t group = big(text + 8); group; group--) {
    if (!LEFT(text_size, 4u)) return 0;
    uint32_t bytes = big(text + at), padded = (bytes + 3) / 4 * 4;
    if (bytes > 64 || !LEFT(text_size, 8 + padded)) return 0;
    int country = -1;
    for (int i = 0; i < group_count; i++) if (strlen(group_names[i]) == bytes && !memcmp(group_names[i], text + at + 4, bytes)) country = i;
    at += 4 + padded;
    uint32_t cells = big(text + at);
    at += 4;
    for (uint32_t cell = 0; cell < cells; cell++) {
      if (!LEFT(text_size, 4u) || big(text + at) > 256) return 0;
      at += 4 + (big(text + at) + 3) / 4 * 4;
      if (!LEFT(text_size, 4u)) return 0;
      uint32_t codes = big(text + at);
      at += 4;
      if (codes > 1024 || !LEFT(text_size, (codes + 19) * 4)) return 0;
      if (country >= 0 && cell < each) {
        char *out = to[(uint32_t)country * each + cell];
        size_t used = 0;
        for (uint32_t i = 0; i < codes; i++) {
          uint32_t code = big(text + at + i * 4) - FIRST_CODE;
          if (code == 0u - FIRST_CODE && used && used + 2 < NAME_BYTES) { out[used++] = '\n'; continue; }  // Another line.
          if (code >= count) return 0;
          if (used + 5 > NAME_BYTES || (glyph[code][0] == ' ' && (!used || out[used - 1] == ' ' || out[used - 1] == '\n'))) continue;
          memcpy(out + used, glyph[code], glyph_bytes[code]), used += glyph_bytes[code];
        }
        while (used && out[used - 1] == ' ') used--;
        if (used == 1 && out[0] == '-') used = 0;  // Nothing in this place.
        out[used] = 0, found++;
      }
      at += (codes + 19) * 4;
      for (uint32_t readings = big(text + at - 4); readings; readings--) {
        if (!LEFT(text_size, 12u) || big(text + at + 8) > 256) return 0;
        at += 12 + big(text + at + 8) * 4;
      }
    }
  }
#undef LEFT
  return found;
}

// One of the folders with names, whose groups go one after another in `to`.
static int read_file(int language, const char *file, const char *letter, const char *const *group_names, int group_count, char (*to)[NAME_BYTES], uint32_t each) {
  char path[80];
  snprintf(path, sizeof path, "%s/font/%s.onz", disc_folder(language), file);
  uint32_t bytes = 0, text_size = 0, font_size = 0;
  uint8_t *all = disc_unpacked(path, &bytes);
  memset(to, 0, (size_t)group_count * each * NAME_BYTES);
  const uint8_t *text = all ? disc_inside(all, bytes, ".fco", &text_size) : 0, *font = all ? disc_inside(all, bytes, ".fte", &font_size) : 0;
  const int worked = text && font && read_names(text, text_size, font, font_size, letter, group_names, group_count, to, each) > 0;
  if (!worked) memset(to, 0, (size_t)group_count * each * NAME_BYTES);
  fprintf(stderr, worked ? "map: the stages' names, from %s\n" : "map: the stages' names aren't as expected in %s\n", path);
  free(all);
  return worked;
}

int stage_names_ready(int language) {
  static int have = -1, worked;
  if (have == language) return worked;
  if (language < 0 || language >= WORDS_LANGUAGES) return 0;
  have = language;
  worked = read_file(language, "stage_select", letters[language], groups, STAGE_COUNTRIES, names[0], STAGE_NAMES);
  read_file(language, "stage_call", mission_letters[language], &mission_group, 1, missions, MISSIONS);
  return worked;
}

const char *stage_name(int country, int item) { return country >= 0 && country < STAGE_COUNTRIES && item >= 0 && item < STAGE_NAMES ? names[country][item] : ""; }

// The game numbers the missions in one way and their texts in another.
enum { NUMBERS_AT = 0x8066dc28, NUMBERS = 220 };
int mission_text(uint32_t number) { return number < NUMBERS ? (int)rd16(NUMBERS_AT + 2 * number) : 0; }
const char *mission_says(int text) { return text >= 0 && text < MISSIONS ? missions[text] : ""; }
