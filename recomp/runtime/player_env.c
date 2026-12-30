// What a release listens to in the environment. The console has many settings there for
// making the port: logs, recordings, a pipe that takes commands, ways to turn a part off to
// compare. They aren't for playing, so a release is built with every getenv a call to this
// one instead (release/make_kit.py), which knows only the ones that say where things are.
#ifdef NO_DEVELOPER_TOOLS
#undef getenv
#include <string.h>
char *getenv(const char *name);

char *player_getenv(const char *name) {
  static const char *const known[] = {"WII_RECOMP_SAVES", "WII_RECOMP_LANGUAGE", "WII_RECOMP_SHADER_CACHE", "WII_RECOMP_TITLE_DATA", "WII_RECOMP_CACHE",
    "WII_RECOMP_GAPS", "WII_RECOMP_REMOTE_SLOTS", "WII_RECOMP_REMOTES", "WII_RECOMP_CONTROLLERS", "WII_RECOMP_CERTIFICATES", "WII_RECOMP_MEMORY_CARD_A",
    "WII_RECOMP_SHOP_SERVER", "HOME", "APPDATA", "LOCALAPPDATA", "USERPROFILE", "TEMP", "TMP", "PATH", "VK_DRIVER_FILES"};
  for (unsigned i = 0; i < sizeof known / sizeof *known; i++) if (!strcmp(name, known[i])) return getenv(name);
  return 0;
}
#endif
