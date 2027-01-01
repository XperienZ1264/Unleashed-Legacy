// El arranque en Android: carpeta de datos, registro y ajustes, y despues el main de la consola.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int console_main(int count, char **arguments);
void letras_start(void);

// El idioma del celular, con el numero que le da la Wii; otro queda en ingles.
static void language(void) {
  static const char *const known[] = {"ja", "en", "de", "fr", "es", "it"};
  int count = 0, chosen = 1;
  SDL_Locale **list = SDL_GetPreferredLocales(&count);
  for (int i = 0; list && count > 0 && i < 6; i++) if (!strcmp(list[0]->language, known[i])) chosen = i;
  SDL_free(list);
  setenv("WII_RECOMP_LANGUAGE", (char[]){(char)('0' + chosen), 0}, 1);
}

// Quedan los registros de las ultimas cinco sesiones, contando la que empieza; el mas viejo se pierde.
// Tras un cierre lo primero que se hace es volver a abrir el juego, y ese registro es el que hace falta.
static void keep_logs(void) {
  enum { SESSIONS = 5 };
  char from[32], to[32];
  for (int i = SESSIONS; i > 1; i--) {
    snprintf(to, sizeof to, "registro-%d.txt", i);
    if (i > 2) snprintf(from, sizeof from, "registro-%d.txt", i - 1);
    else snprintf(from, sizeof from, "registro.txt");
    rename(from, to);
  }
}

int SDL_main(int count, char **arguments) {
  const char *files = SDL_GetAndroidExternalStoragePath(), *own = SDL_GetAndroidInternalStoragePath();
  char path[1024], program[1024], disc[1024];
#ifndef NO_DEVELOPER_TOOLS
  char line[256], name[64], value[180];
#endif
  if (!files || !own) return 1;
  chdir(files);
  keep_logs();
  snprintf(path, sizeof path, "%s/registro.txt", files);
  int log = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0660);
  if (log >= 0) dup2(log, 2), dup2(log, 1), close(log);
  setvbuf(stderr, 0, _IOLBF, 4096);
  snprintf(program, sizeof program, "%s/wii-recomp", files);
  close(open(program, O_WRONLY | O_CREAT, 0660));
  snprintf(path, sizeof path, "%s/control", own);
  setenv("WII_RECOMP_CONTROL", path, 1);
  snprintf(path, sizeof path, "%s/shader-cache", own), setenv("WII_RECOMP_SHADER_CACHE", path, 1);
  snprintf(path, sizeof path, "%s/opciones-video.ini", files), setenv("WII_RECOMP_VIDEO_SETTINGS", path, 1);
  // El juego armado en el propio aparato (Armado.java), o el que trae la app de las pruebas.
  snprintf(path, sizeof path, "%s/libtitle.so", own);
  setenv("WII_RECOMP_NATIVE", access(path, R_OK) ? "libtitle.so" : path, 1);
  language();
  setenv("WII_RECOMP_SHOP_SERVER", "off", 1);
#ifndef NO_DEVELOPER_TOOLS
  // entorno.txt: una variable por linea, NOMBRE=valor, para las pruebas.
  FILE *extra = fopen("entorno.txt", "r");
  while (extra && fgets(line, sizeof line, extra)) if (sscanf(line, "%63[^=]=%179[^\r\n]", name, value) == 2) setenv(name, value, 1);
  if (extra) fclose(extra);
#endif
  snprintf(disc, sizeof disc, "%s/DATA/sys", files);
  char *list[] = {program, disc, 0};
  fprintf(stderr, "android: %s\n", files);
  letras_start();
  return console_main(2, list);
}
