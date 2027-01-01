// Le cuenta a Android cuanto trabajo lleva cada cuadro y en cuanto deberia estar, para que suba o baje
// la velocidad del procesador y de la tarjeta grafica lo que haga falta (PerformanceHintManager).
// No fija velocidades: si el telefono se calienta, Android sigue mandando.
#include "velocidad.h"

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#include "options_state.h"

int velocidad_pedida;
static _Atomic uint64_t grafica_ns;
static atomic_int hilo_graficos;

typedef struct Sesion Sesion;
typedef struct Trabajo Trabajo;
static struct {
  void *(*administrador)(void);
  Sesion *(*crear)(void *, const int32_t *, size_t, int64_t);
  int (*meta)(Sesion *, int64_t);
  int (*informar)(Sesion *, int64_t);
  void (*cerrar)(Sesion *);
  int (*ahorrar)(Sesion *, bool);
  int (*informar_todo)(Sesion *, Trabajo *);
  Trabajo *(*trabajo)(void);
  void (*inicio)(Trabajo *, int64_t), (*total)(Trabajo *, int64_t), (*procesador)(Trabajo *, int64_t), (*tarjeta)(Trabajo *, int64_t);
} api;

static int buscar(void) {
  static int hecho;
  if (hecho) return hecho > 0;
  void *lib = dlopen("libandroid.so", RTLD_NOW);
#define TOMA(campo, nombre) api.campo = lib ? dlsym(lib, nombre) : 0
  TOMA(administrador, "APerformanceHint_getManager"), TOMA(crear, "APerformanceHint_createSession"), TOMA(meta, "APerformanceHint_updateTargetWorkDuration");
  TOMA(informar, "APerformanceHint_reportActualWorkDuration"), TOMA(cerrar, "APerformanceHint_closeSession"), TOMA(ahorrar, "APerformanceHint_setPreferPowerEfficiency");
  TOMA(informar_todo, "APerformanceHint_reportActualWorkDuration2"), TOMA(trabajo, "AWorkDuration_create"), TOMA(inicio, "AWorkDuration_setWorkPeriodStartTimestampNanos");
  TOMA(total, "AWorkDuration_setActualTotalDurationNanos"), TOMA(procesador, "AWorkDuration_setActualCpuDurationNanos"), TOMA(tarjeta, "AWorkDuration_setActualGpuDurationNanos");
#undef TOMA
  hecho = api.administrador && api.crear && api.meta && api.informar && api.cerrar && api.administrador() ? 1 : -1;
  if (hecho < 0) fprintf(stderr, "velocidad: este Android no tiene como pedirla\n");
  return hecho > 0;
}

void velocidad_hilo_graficos(void) { if (!atomic_load(&hilo_graficos)) atomic_store(&hilo_graficos, gettid()); }
void velocidad_grafica(uint64_t ns) { atomic_fetch_add(&grafica_ns, ns); }

void velocidad_cuadro(float cuadro_ms, float ocioso_ms) {
  static Sesion *sesion;
  static Trabajo *trabajo;
  static int64_t meta;
  static int fallo;
  const uint64_t grafica = atomic_exchange(&grafica_ns, 0);
  if (!velocidad_pedida || !atomic_load(&hilo_graficos)) {
    if (sesion) api.cerrar(sesion), sesion = 0, fprintf(stderr, "velocidad: ya no se pide\n");
    fallo = 0;
    return;
  }
  if (fallo || !buscar()) return;
  // Un poco menos que el cuadro, para que quede lugar a los que llevan mas.
  const int64_t quiere = (int64_t)(1e9 / options_state.frame_rate * 0.85);
  if (!sesion) {
    const int32_t hilos[2] = {gettid(), atomic_load(&hilo_graficos)};
    sesion = api.crear(api.administrador(), hilos, 2, meta = quiere);
    fallo = !sesion;
    if (sesion && api.ahorrar) api.ahorrar(sesion, false);
    if (!trabajo && api.trabajo && api.informar_todo && api.inicio && api.total && api.procesador && api.tarjeta) trabajo = api.trabajo();
    fprintf(stderr, "velocidad: %s, cuadros en %.1f ms%s\n", sesion ? "pedida" : "Android no la dio", (double)meta / 1e6, trabajo ? ", con la tarjeta" : "");
    return;
  }
  if (meta != quiere) api.meta(sesion, meta = quiere);
  if (cuadro_ms > 200) return;  // Una carga o una vuelta de otra aplicacion.
  float juego = cuadro_ms - ocioso_ms;
  if (juego < 0.1f) juego = 0.1f;
  const int64_t de_juego = (int64_t)(juego * 1e6f), de_grafica = grafica ? (int64_t)grafica : 1, mayor = de_juego > de_grafica ? de_juego : de_grafica;
  int mal;
  if (trabajo) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    api.inicio(trabajo, t.tv_sec * 1000000000ll + t.tv_nsec - (int64_t)(cuadro_ms * 1e6f));
    api.total(trabajo, mayor), api.procesador(trabajo, de_juego), api.tarjeta(trabajo, de_grafica);
    mal = api.informar_todo(sesion, trabajo);
  } else mal = api.informar(sesion, mayor);
  static int cuantos, dichos;
  static double suma_juego, suma_grafica;
  if (mal && dichos++ < 3) fprintf(stderr, "velocidad: Android no tomo el informe (%d)\n", mal);
  suma_juego += juego, suma_grafica += (double)grafica / 1e6;
  if (++cuantos == 300) fprintf(stderr, "velocidad: por cuadro, juego %.1f ms y tarjeta %.1f\n", suma_juego / 300, suma_grafica / 300), cuantos = 0, suma_juego = suma_grafica = 0;
}
