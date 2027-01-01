// Las funciones de GLFW que usa la consola, hechas con SDL3: una sola ventana que ocupa la pantalla.
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <android/native_window_jni.h>
#include <pthread.h>
#include "tactil.h"
#include "ventana.h"
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>

struct GLFWwindow { SDL_Window *sdl; };
struct GLFWmonitor { int unused; };
static struct GLFWwindow the_window;
static struct GLFWmonitor the_monitor;
static GLFWkeyfun key_call;
static GLFWcursorposfun move_call;
static GLFWmousebuttonfun click_call;
static GLFWwindowfocusfun focus_call;
static GLFWscrollfun wheel_call;
static atomic_int closing;
static Uint32 wake;

// SDL_WaitEventTimeout no sirve para esperar: los botones tactiles son un mando simulado, y cada consulta deja
// un aviso de "mando actualizado" que la da por terminada en el acto. El hilo daba vueltas sin parar y ocupaba un nucleo.
// Aca solo despiertan lo que se atiende aqui y los mandos que llegan o se van; lo demas se mira en cada vuelta.
static const Uint32 ranges[][2] = {{SDL_EVENT_QUIT, SDL_EVENT_WINDOW_LAST}, {SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_REMOVED}, {SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_CANCELED}};
static SDL_Semaphore *noticed;
static bool notice(void *unused, SDL_Event *e) {
  bool ours = e->type == wake || e->type == SDL_EVENT_GAMEPAD_ADDED || e->type == SDL_EVENT_GAMEPAD_REMOVED;
  for (int r = 0; r < 3; r++) ours |= e->type >= ranges[r][0] && e->type <= ranges[r][1];
  if (ours && !SDL_GetSemaphoreValue(noticed)) SDL_SignalSemaphore(noticed);
  return true;
}

// La ventana de Android. Se va al salir de la aplicacion y al volver es otra.
static pthread_mutex_t native_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t native_there = PTHREAD_COND_INITIALIZER;
static ANativeWindow *native;
static unsigned native_serial, native_used;

JNIEXPORT void JNICALL Java_org_unleashed_legacy_Juego_ventana(JNIEnv *env, jclass type, jobject surface) {
  pthread_mutex_lock(&native_lock);
  if (native) ANativeWindow_release(native);
  native = surface ? ANativeWindow_fromSurface(env, surface) : 0;
  native_serial++;
  pthread_cond_broadcast(&native_there);
  pthread_mutex_unlock(&native_lock);
}
int android_window_changed(void) {
  pthread_mutex_lock(&native_lock);
  const int changed = native_serial != native_used;
  pthread_mutex_unlock(&native_lock);
  return changed;
}

int glfwInit(void) {
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
  SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) { fprintf(stderr, "sdl: %s\n", SDL_GetError()); return 0; }
  wake = SDL_RegisterEvents(1);
  noticed = SDL_CreateSemaphore(0);
  SDL_AddEventWatch(notice, 0);
  return 1;
}
void glfwInitHint(int hint, int value) {}
void glfwInitVulkanLoader(PFN_vkGetInstanceProcAddr loader) {}
void glfwWindowHint(int hint, int value) {}
int glfwVulkanSupported(void) { return 1; }
double glfwGetTime(void) { return (double)SDL_GetTicksNS() / 1e9; }
void glfwPostEmptyEvent(void) { SDL_Event event = {.type = wake}; SDL_PushEvent(&event); }

GLFWwindow *glfwCreateWindow(int width, int height, const char *title, GLFWmonitor *monitor, GLFWwindow *share) {
  the_window.sdl = SDL_CreateWindow(title, width, height, SDL_WINDOW_VULKAN | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!the_window.sdl) { fprintf(stderr, "sdl: %s\n", SDL_GetError()); return 0; }
  SDL_DisableScreenSaver();
  return &the_window;
}
void glfwGetFramebufferSize(GLFWwindow *w, int *width, int *height) { SDL_GetWindowSizeInPixels(w->sdl, width, height); }
void glfwGetWindowSize(GLFWwindow *w, int *width, int *height) { SDL_GetWindowSizeInPixels(w->sdl, width, height); }
void glfwGetWindowPos(GLFWwindow *w, int *x, int *y) { *x = 0, *y = 0; }
GLFWmonitor **glfwGetMonitors(int *count) { static GLFWmonitor *all[1] = {&the_monitor}; *count = 1; return all; }
GLFWmonitor *glfwGetPrimaryMonitor(void) { return &the_monitor; }
const GLFWvidmode *glfwGetVideoMode(GLFWmonitor *monitor) {
  static GLFWvidmode mode = {.redBits = 8, .greenBits = 8, .blueBits = 8, .refreshRate = 60};
  if (the_window.sdl) SDL_GetWindowSizeInPixels(the_window.sdl, &mode.width, &mode.height);
  const SDL_DisplayMode *now = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
  if (now && now->refresh_rate > 0) mode.refreshRate = (int)lroundf(now->refresh_rate);
  return &mode;
}
void glfwGetMonitorPos(GLFWmonitor *monitor, int *x, int *y) { *x = 0, *y = 0; }
void glfwGetMonitorWorkarea(GLFWmonitor *monitor, int *x, int *y, int *width, int *height) {
  *x = 0, *y = 0;
  const GLFWvidmode *mode = glfwGetVideoMode(monitor);
  *width = mode->width, *height = mode->height;
}
void glfwSetWindowMonitor(GLFWwindow *w, GLFWmonitor *monitor, int x, int y, int width, int height, int rate) {}
void glfwSetWindowAspectRatio(GLFWwindow *w, int wide, int high) {}
void glfwSetWindowAttrib(GLFWwindow *w, int name, int value) {}
int glfwGetWindowAttrib(GLFWwindow *w, int name) { return 0; }
void glfwSetWindowSize(GLFWwindow *w, int width, int height) {}
void glfwSetWindowPos(GLFWwindow *w, int x, int y) {}
void glfwShowWindow(GLFWwindow *w) { SDL_ShowWindow(w->sdl); }
void glfwFocusWindow(GLFWwindow *w) {}
static int cursor_mode = GLFW_CURSOR_NORMAL;
void glfwSetInputMode(GLFWwindow *w, int name, int value) { cursor_mode = value; }
int glfwGetInputMode(GLFWwindow *w, int name) { return cursor_mode; }
int glfwWindowShouldClose(GLFWwindow *w) { return atomic_load(&closing); }
void glfwSetWindowShouldClose(GLFWwindow *w, int value) { atomic_store(&closing, value); }
const char *glfwGetKeyName(int key, int scancode) { return 0; }
void glfwSwapInterval(int interval) {}
void glfwSwapBuffers(GLFWwindow *w) {}
void glfwMakeContextCurrent(GLFWwindow *w) {}

GLFWkeyfun glfwSetKeyCallback(GLFWwindow *w, GLFWkeyfun call) { key_call = call; return 0; }
GLFWcursorposfun glfwSetCursorPosCallback(GLFWwindow *w, GLFWcursorposfun call) { move_call = call; return 0; }
GLFWmousebuttonfun glfwSetMouseButtonCallback(GLFWwindow *w, GLFWmousebuttonfun call) { click_call = call; return 0; }
GLFWcursorenterfun glfwSetCursorEnterCallback(GLFWwindow *w, GLFWcursorenterfun call) { return 0; }
GLFWscrollfun glfwSetScrollCallback(GLFWwindow *w, GLFWscrollfun call) { wheel_call = call; return 0; }
GLFWwindowfocusfun glfwSetWindowFocusCallback(GLFWwindow *w, GLFWwindowfocusfun call) { focus_call = call; return 0; }

const char **glfwGetRequiredInstanceExtensions(uint32_t *count) { return (const char **)SDL_Vulkan_GetInstanceExtensions(count); }
VkResult glfwCreateWindowSurface(VkInstance instance, GLFWwindow *w, const VkAllocationCallbacks *allocator, VkSurfaceKHR *surface) {
  pthread_mutex_lock(&native_lock);
  while (!native) pthread_cond_wait(&native_there, &native_lock);  // Con la aplicacion fuera de la pantalla el juego espera aqui.
  const VkAndroidSurfaceCreateInfoKHR info = {.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, .window = native};
  PFN_vkCreateAndroidSurfaceKHR create = (PFN_vkCreateAndroidSurfaceKHR)vkGetInstanceProcAddr(instance, "vkCreateAndroidSurfaceKHR");
  VkResult result = create ? create(instance, &info, allocator, surface) : VK_ERROR_EXTENSION_NOT_PRESENT;
  native_used = native_serial;
  pthread_mutex_unlock(&native_lock);
  return result;
}

static int key_of(SDL_Scancode s) {
  if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return GLFW_KEY_A + (s - SDL_SCANCODE_A);
  if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return GLFW_KEY_1 + (s - SDL_SCANCODE_1);
  if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) return GLFW_KEY_F1 + (s - SDL_SCANCODE_F1);
  switch (s) {
    case SDL_SCANCODE_0: return GLFW_KEY_0;
    case SDL_SCANCODE_RETURN: return GLFW_KEY_ENTER;
    case SDL_SCANCODE_ESCAPE: return GLFW_KEY_ESCAPE;
    case SDL_SCANCODE_BACKSPACE: return GLFW_KEY_BACKSPACE;
    case SDL_SCANCODE_TAB: return GLFW_KEY_TAB;
    case SDL_SCANCODE_SPACE: return GLFW_KEY_SPACE;
    case SDL_SCANCODE_UP: return GLFW_KEY_UP;
    case SDL_SCANCODE_DOWN: return GLFW_KEY_DOWN;
    case SDL_SCANCODE_LEFT: return GLFW_KEY_LEFT;
    case SDL_SCANCODE_RIGHT: return GLFW_KEY_RIGHT;
    case SDL_SCANCODE_LSHIFT: return GLFW_KEY_LEFT_SHIFT;
    case SDL_SCANCODE_RSHIFT: return GLFW_KEY_RIGHT_SHIFT;
    case SDL_SCANCODE_LCTRL: return GLFW_KEY_LEFT_CONTROL;
    case SDL_SCANCODE_RCTRL: return GLFW_KEY_RIGHT_CONTROL;
    case SDL_SCANCODE_LALT: return GLFW_KEY_LEFT_ALT;
    case SDL_SCANCODE_MINUS: return GLFW_KEY_MINUS;
    case SDL_SCANCODE_EQUALS: return GLFW_KEY_EQUAL;
    default: return GLFW_KEY_UNKNOWN;
  }
}

static void take(const SDL_Event *e) {
  switch (e->type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_TERMINATING: atomic_store(&closing, 1); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: if (focus_call) focus_call(&the_window, 0); break;
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
      if (e->key.scancode == SDL_SCANCODE_AC_BACK) { touch_start_pressed(e->key.down); break; }
      const int key = key_of(e->key.scancode);
      if (key_call && key != GLFW_KEY_UNKNOWN) key_call(&the_window, key, 0, e->key.repeat ? GLFW_REPEAT : e->key.down ? GLFW_PRESS : GLFW_RELEASE, 0);
      break;
    }
    default: break;
  }
}

// Lo de la ventana, el teclado y los dedos se atiende aqui; lo de los mandos queda en la cola para pads.c.
void glfwWaitEventsTimeout(double seconds) {
  const Sint32 most = seconds > 0.05 || !(seconds >= 0) ? 50 : (Sint32)(seconds * 1000);
  SDL_WaitSemaphoreTimeout(noticed, most);
  SDL_PumpEvents();
  SDL_Event events[32];
  for (int r = 0; r < 3; r++) {
    int got;
    while ((got = SDL_PeepEvents(events, 32, SDL_GETEVENT, ranges[r][0], ranges[r][1])) > 0) for (int i = 0; i < got; i++) take(&events[i]);
  }
  SDL_FlushEvent(wake);
}
