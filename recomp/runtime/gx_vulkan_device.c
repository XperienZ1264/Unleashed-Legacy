// Vulkan's start-up, memory, window images and frames.
#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include "timeline.h"
#include "gx_between.h"
#include "gx_vulkan.h"
#include "video_menu.h"

#include <GLFW/glfw3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A frame's shares of memory start small and double when a picture needs more, up to what
// every frame once had from the start: 116 MB in each of four, of which a game used a few.
enum { RING_VERTICES, RING_CONSTANTS, RING_INDICES, RING_STAGING, RING_KINDS };
static const struct { VkBufferUsageFlags usage; uint32_t first, most; const char *name; } ring_kinds[RING_KINDS] = {
  [RING_VERTICES] = {VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 4u << 20, 32u << 20, "vertices"},
  [RING_CONSTANTS] = {VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 1u << 20, 16u << 20, "constants"},
  [RING_INDICES] = {VK_BUFFER_USAGE_INDEX_BUFFER_BIT, 1u << 20, 4u << 20, "indices"},
  [RING_STAGING] = {VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, 8u << 20, 64u << 20, "uploads"},
};
static VkDeviceSize ring_bytes[RING_KINDS];  // What one frame needed, the others get as their turn comes.
enum { QUIET_TURNS = 600 };  // Turns with few uploads before a level's start gives back what it took for them.
#define VALIDATION_LAYER "VK_LAYER_KHRONOS_validation"
#define PORTABILITY_ENUMERATION "VK_KHR_portability_enumeration"
#define PORTABILITY_SUBSET "VK_KHR_portability_subset"

enum { MAX_EXTENSIONS = 16, WANTED_SWAP_IMAGES = 3, WANTED_WITH_BETWEEN = 6 };

Vulkan vk;

void vk_check(VkResult result, const char *what) {
  if (result == VK_SUCCESS) return;
  fprintf(stderr, "stop: vulkan: %s failed with %d\n", what, result);
  exit(10);
}

static int instance_has_extension(const char *name) {
  uint32_t count = 0;
  vkEnumerateInstanceExtensionProperties(0, &count, 0);
  VkExtensionProperties *found = calloc(count, sizeof *found);
  vkEnumerateInstanceExtensionProperties(0, &count, found);
  int has = 0;
  for (uint32_t i = 0; i < count; i++) has |= !strcmp(found[i].extensionName, name);
  free(found);
  return has;
}

static int instance_has_layer(const char *name) {
  uint32_t count = 0;
  vkEnumerateInstanceLayerProperties(&count, 0);
  VkLayerProperties *found = calloc(count, sizeof *found);
  vkEnumerateInstanceLayerProperties(&count, found);
  int has = 0;
  for (uint32_t i = 0; i < count; i++) has |= !strcmp(found[i].layerName, name);
  free(found);
  return has;
}

// The window's surface must be made on the window's thread on the Mac. With no window,
// there is no surface, and pictures only reach vk_picture_sink.
void vk_create_instance_and_surface(struct GLFWwindow *window) {
  if (window && !glfwVulkanSupported()) { fprintf(stderr, "stop: no Vulkan here\n"); exit(10); }
  const char *extensions[MAX_EXTENSIONS];
  uint32_t window_extensions = 0, extension_count = 0;
  const char **needed = window ? glfwGetRequiredInstanceExtensions(&window_extensions) : 0;
  for (uint32_t i = 0; i < window_extensions; i++) extensions[extension_count++] = needed[i];
  VkApplicationInfo application = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Wii Fit Plus", .apiVersion = VK_API_VERSION_1_1};
  VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &application};
  if (instance_has_extension(PORTABILITY_ENUMERATION)) {
    extensions[extension_count++] = PORTABILITY_ENUMERATION;
    info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
  }
  if (window && instance_has_extension(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) extensions[extension_count++] = VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME;
  const char *layers[] = {VALIDATION_LAYER};
  // The layer prints what it finds by itself.
  if (getenv("WII_RECOMP_VULKAN_VALIDATION")) {
    if (instance_has_layer(VALIDATION_LAYER)) {
      info.enabledLayerCount = 1;
      info.ppEnabledLayerNames = layers;
    } else {
      fprintf(stderr, "vulkan: validation asked for, but the layer isn't installed\n");
    }
  }
  info.enabledExtensionCount = extension_count;
  info.ppEnabledExtensionNames = extensions;
  vk_check(vkCreateInstance(&info, 0, &vk.instance), "creating an instance");
  if (window) vk_check(glfwCreateWindowSurface(vk.instance, window, 0, &vk.surface), "creating the window's surface");
}

static int device_has_extension(VkPhysicalDevice device, const char *name) {
  uint32_t count = 0;
  vkEnumerateDeviceExtensionProperties(device, 0, &count, 0);
  VkExtensionProperties *found = calloc(count, sizeof *found);
  vkEnumerateDeviceExtensionProperties(device, 0, &count, found);
  int has = 0;
  for (uint32_t i = 0; i < count; i++) has |= !strcmp(found[i].extensionName, name);
  free(found);
  return has;
}

// A queue that both draws and shows pictures, or -1.
static int find_queue_family(VkPhysicalDevice device) {
  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, 0);
  VkQueueFamilyProperties *families = calloc(count, sizeof *families);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families);
  int found = -1;
  for (uint32_t i = 0; i < count && found < 0; i++) {
    VkBool32 presents = vk.surface ? VK_FALSE : VK_TRUE;
    if (vk.surface) vkGetPhysicalDeviceSurfaceSupportKHR(device, i, vk.surface, &presents);
    if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presents) found = (int)i;
  }
  free(families);
  return found;
}

// Microsoft's compatibility pack for Windows adds a driver that turns Vulkan into Direct3D 12
// (Mesa's dzn). It lists the same card a second time, as a real one too, but lacks parts of
// Vulkan games' pipelines need: on a GTX 1650 the first stage ended with "creating a pipeline
// failed with -1", where the card's own driver works.
static int translated_to_direct3d(VkPhysicalDevice device, const VkPhysicalDeviceProperties *properties) {
  if (!strncmp(properties->deviceName, "Microsoft Direct3D12", 20)) return 1;
  if (properties->apiVersion < VK_API_VERSION_1_1 || !device_has_extension(device, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME)) return 0;
  VkPhysicalDeviceDriverProperties driver = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
  VkPhysicalDeviceProperties2 all = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &driver};
  vkGetPhysicalDeviceProperties2(device, &all);
  return driver.driverID == VK_DRIVER_ID_MESA_DOZEN;
}

// A real graphics card before one built into the processor, any card's own driver before
// the one through Direct3D, and software last.
static int device_rank(VkPhysicalDevice device, const VkPhysicalDeviceProperties *properties) {
  if (properties->deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) return 1;
  if (translated_to_direct3d(device, properties)) return 2;
  if (properties->deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) return 5;
  return properties->deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 4 : 3;
}

static void choose_physical_device(void) {
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(vk.instance, &count, 0);
  VkPhysicalDevice *devices = calloc(count, sizeof *devices);
  vkEnumeratePhysicalDevices(vk.instance, &count, devices);
  VkPhysicalDeviceProperties chosen_properties;
  int best = 0;
  for (uint32_t i = 0; i < count; i++) {
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    int usable = find_queue_family(devices[i]) >= 0 && (!vk.surface || device_has_extension(devices[i], VK_KHR_SWAPCHAIN_EXTENSION_NAME));
    int rank = usable ? device_rank(devices[i], &properties) : 0;
    if (count > 1) fprintf(stderr, "vulkan: found %s%s\n", properties.deviceName, usable ? "" : ", which can't show pictures here");
    // Of two alike, the first: the system lists the one it prefers first.
    if (rank > best) best = rank, vk.physical = devices[i], chosen_properties = properties;
  }
  free(devices);
  if (!vk.physical) { fprintf(stderr, "stop: no suitable graphics card for Vulkan\n"); exit(10); }
  vk.limits = chosen_properties.limits;
  fprintf(stderr, "vulkan: %s\n", chosen_properties.deviceName);
  if (best == 2) fprintf(stderr, "vulkan: only Microsoft's Vulkan through Direct3D 12 is here, which may stop in the first stage: install the graphics card's own driver\n");
}

void vk_create_device(void) {
  choose_physical_device();
  vk.queue_family = (uint32_t)find_queue_family(vk.physical);
  // The window's queue: a second one in the same family, or else another family that
  // draws and shows. On the Mac, main.c asks for the extra families, each its own Metal queue.
  uint32_t family_count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(vk.physical, &family_count, 0);
  VkQueueFamilyProperties *families = calloc(family_count, sizeof *families);
  vkGetPhysicalDeviceQueueFamilyProperties(vk.physical, &family_count, families);
  int own_show_queue = vk.surface && vk_window_wants_own_queue();
  uint32_t show_family = vk.queue_family;
  if (own_show_queue && families[vk.queue_family].queueCount < 2) {
    own_show_queue = 0;
    for (uint32_t i = 0; i < family_count && !own_show_queue; i++) {
      VkBool32 presents = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(vk.physical, i, vk.surface, &presents);
      if (i != vk.queue_family && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presents) {
        show_family = i;
        own_show_queue = 1;
      }
    }
  }
  free(families);
  float priorities[2] = {1, 1};
  int same_family = own_show_queue && show_family == vk.queue_family;
  VkDeviceQueueCreateInfo queues[2] = {
    {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = vk.queue_family, .queueCount = same_family ? 2 : 1, .pQueuePriorities = priorities},
    {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = show_family, .queueCount = 1, .pQueuePriorities = priorities},
  };
  const char *extensions[8];
  uint32_t extension_count = 0;
  if (vk.surface) extensions[extension_count++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
  int pushes_textures = device_has_extension(vk.physical, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
  if (pushes_textures) extensions[extension_count++] = VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME;
  // Antialiasing. Depth has no resolve but this one, and games copy depth.
  int resolves_depth = device_has_extension(vk.physical, VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME) && device_has_extension(vk.physical, VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME);
  if (resolves_depth) {
    extensions[extension_count++] = VK_KHR_CREATE_RENDERPASS_2_EXTENSION_NAME;
    extensions[extension_count++] = VK_KHR_DEPTH_STENCIL_RESOLVE_EXTENSION_NAME;
  }
  VkPhysicalDeviceFeatures available, wanted = {0};
  vkGetPhysicalDeviceFeatures(vk.physical, &available);
  // Blending reads a second shader output. Without it, a constant output alpha also
  // changes the blend, which only a few effects use.
  wanted.dualSrcBlend = available.dualSrcBlend;
  vk.dual_source = available.dualSrcBlend == VK_TRUE;
  if (!vk.dual_source) fprintf(stderr, "vulkan: no dual-source blending, so constant alpha will blend slightly wrong\n");
  // The bounding box: each pixel drawn widens it, from the shader.
  wanted.fragmentStoresAndAtomics = available.fragmentStoresAndAtomics;
  vk.bounding_box = available.fragmentStoresAndAtomics == VK_TRUE;
  if (!vk.bounding_box) fprintf(stderr, "vulkan: shaders can't write to buffers, so the bounding box stays as the game set it\n");
  wanted.sampleRateShading = available.sampleRateShading;
  wanted.samplerAnisotropy = available.samplerAnisotropy;
  vk.max_anisotropy = available.samplerAnisotropy ? vk.limits.maxSamplerAnisotropy : 0;
  if (!vk.max_anisotropy) fprintf(stderr, "vulkan: no anisotropic filtering, so textures seen at a slope will blur more\n");
  VkDeviceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = own_show_queue && !same_family ? 2 : 1, .pQueueCreateInfos = queues,
                             .enabledExtensionCount = extension_count, .ppEnabledExtensionNames = extensions, .pEnabledFeatures = &wanted};
  // Only for measuring: the card counts its own work, which needs a lock no other program holds.
  VkPhysicalDevicePerformanceQueryFeaturesKHR counting = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PERFORMANCE_QUERY_FEATURES_KHR,
                                                          .performanceCounterQueryPools = VK_TRUE};
  if (getenv("WII_RECOMP_GPU_COUNTERS")) {
    if (device_has_extension(vk.physical, VK_KHR_PERFORMANCE_QUERY_EXTENSION_NAME)) {
      extensions[info.enabledExtensionCount++] = VK_KHR_PERFORMANCE_QUERY_EXTENSION_NAME;
      info.pNext = &counting;
      vk.counting = 1;
    } else {
      fprintf(stderr, "vulkan: this device can't count its own work, so WII_RECOMP_GPU_COUNTERS does nothing\n");
    }
  }
  // Vulkan on Metal leaves some things out, and using what's left must be declared.
  VkPhysicalDevicePortabilitySubsetFeaturesKHR portability = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR, .pNext = (void *)info.pNext};
  if (device_has_extension(vk.physical, PORTABILITY_SUBSET)) {
    VkPhysicalDeviceFeatures2 features = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &portability};
    vkGetPhysicalDeviceFeatures2(vk.physical, &features);
    if (!portability.imageViewFormatSwizzle) fprintf(stderr, "vulkan: this device can't swizzle, so one-channel copies will look wrong\n");
    extensions[info.enabledExtensionCount++] = PORTABILITY_SUBSET;
    info.pNext = &portability;
  }
  vk_check(vkCreateDevice(vk.physical, &info, 0, &vk.device), "creating the device");
  if (vk.counting) {
    PFN_vkAcquireProfilingLockKHR lock = (PFN_vkAcquireProfilingLockKHR)vkGetDeviceProcAddr(vk.device, "vkAcquireProfilingLockKHR");
    VkAcquireProfilingLockInfoKHR wait = {.sType = VK_STRUCTURE_TYPE_ACQUIRE_PROFILING_LOCK_INFO_KHR, .timeout = UINT64_MAX};
    if (!lock || lock(vk.device, &wait) != VK_SUCCESS) {
      fprintf(stderr, "vulkan: the card's counters are in use elsewhere, so WII_RECOMP_GPU_COUNTERS does nothing\n");
      vk.counting = 0;
    }
  }
  vkGetDeviceQueue(vk.device, vk.queue_family, 0, &vk.queue);
  if (resolves_depth) vk.create_render_pass_2 = (PFN_vkCreateRenderPass2KHR)vkGetDeviceProcAddr(vk.device, "vkCreateRenderPass2KHR");
  vk.most_samples = 1;
  if (vk.create_render_pass_2) {
    VkSampleCountFlags both = vk.limits.framebufferColorSampleCounts & vk.limits.framebufferDepthSampleCounts;
    for (int samples = 2; samples <= 8; samples *= 2) if (both & (VkSampleCountFlags)samples) vk.most_samples = samples;
  } else {
    fprintf(stderr, "vulkan: this device can't resolve depth, so there is no multisampling\n");
  }
  if (own_show_queue) vkGetDeviceQueue(vk.device, show_family, same_family ? 1 : 0, &vk.show_queue);
  vk.show_family = show_family;
  if (own_show_queue) fprintf(stderr, "vulkan: pictures shown on a queue of their own\n");
  if (pushes_textures) vk.push_descriptors = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(vk.device, "vkCmdPushDescriptorSetKHR");
  VkFormatProperties depth;
  vkGetPhysicalDeviceFormatProperties(vk.physical, DEPTH_FORMAT, &depth);
  vk.depth_filters_linear = (depth.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
  VkFormatFeatureFlags blits = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
  if ((depth.optimalTilingFeatures & blits) != blits) fprintf(stderr, "vulkan: this device can't blit depth, so depth copies will fail\n");
}

// Memory with the properties `needed`, and `wanted` too where there is some. A type that
// has them can still be out of room: a discrete card's memory the processor can also
// reach is a small heap of its own (256 MiB on NVIDIA's), and the rings don't all fit. So
// each suitable type is tried in turn, the wanted ones first.
//
// AMD's cards have kinds of their own that may only be used by a program that asks for
// them, which this doesn't, so those are left out.
static VkDeviceMemory allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags needed) {
  const VkMemoryPropertyFlags AMD_ONLY = VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD | VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD;
  VkPhysicalDeviceMemoryProperties memory;
  vkGetPhysicalDeviceMemoryProperties(vk.physical, &memory);
  VkMemoryPropertyFlags tries[2] = {wanted | needed, needed};
  VkResult result = VK_ERROR_FEATURE_NOT_PRESENT;
  uint32_t tried = 0, tried_wanted = 0;
  for (int attempt = 0; attempt < 2; attempt++) {
    for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
      if (!(needs.memoryTypeBits & (1u << i)) || (tried & (1u << i))) continue;
      if ((memory.memoryTypes[i].propertyFlags & tries[attempt]) != tries[attempt] || (memory.memoryTypes[i].propertyFlags & AMD_ONLY)) continue;
      tried |= 1u << i;
      VkMemoryAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = needs.size, .memoryTypeIndex = i};
      VkDeviceMemory got;
      result = vkAllocateMemory(vk.device, &info, 0, &got);
      if (result != VK_SUCCESS) continue;
      static int told;  // Once: what's put elsewhere may be slower to reach.
      if (attempt && tried_wanted && !told++) fprintf(stderr, "vulkan: the memory wanted is full, so some goes in another kind\n");
      return got;
    }
    if (!attempt) tried_wanted = tried;
  }
  if (!tried) {
    fprintf(stderr, "stop: vulkan: no suitable memory\n");
    exit(10);
  }
  vk_check(result, "allocating memory");
  return 0;
}

// Textures share blocks of memory. A driver can allow as few as 4096 pieces of memory in
// all, and a long game reads more textures than that. Each block is cut in pieces of one
// size, and a size's first block is small, as most sizes have few textures: each after it
// has as many pieces as all before. What stands for a piece is its place in this list,
// which only this file looks into.
typedef struct { VkDeviceMemory memory; VkDeviceSize piece; uint32_t types, pieces; uint64_t taken; } Block;
enum { MOST_BLOCKS = 1024, BLOCK_PIECES = 64, BLOCK_BYTES = 16 << 20, FIRST_BLOCK_BYTES = 1 << 20, FIRST_BLOCK_PIECES = 2, LARGEST_PIECE = 4 << 20, SMALLEST_PIECE = 4096 };
static Block blocks[MOST_BLOCKS];
static char piece_names[MOST_BLOCKS * BLOCK_PIECES];

// A piece of a block for `needs`, or -1 when it's to have memory of its own.
static int take_piece(VkMemoryRequirements needs) {
  // Four sizes from each power of two to the next, so little is wasted.
  VkDeviceSize step = SMALLEST_PIECE;
  while (step * 8 < needs.size) step *= 2;
  if (step < needs.alignment) step = needs.alignment;
  const VkDeviceSize piece = (needs.size + step - 1) / step * step;
  if (piece > LARGEST_PIECE) return -1;
  int empty = -1;
  uint32_t had = 0;
  for (int b = 0; b < MOST_BLOCKS; b++) {
    Block *block = &blocks[b];
    if (!block->memory) { if (empty < 0) empty = b; continue; }
    if (block->piece != piece || block->types != needs.memoryTypeBits) continue;
    had += block->pieces;
    for (uint32_t i = 0; i < block->pieces; i++) if (!(block->taken >> i & 1)) { block->taken |= 1ull << i; return b * BLOCK_PIECES + (int)i; }
  }
  if (empty < 0) return -1;
  const uint32_t most = BLOCK_BYTES / piece < BLOCK_PIECES ? (uint32_t)(BLOCK_BYTES / piece) : BLOCK_PIECES;
  uint32_t pieces = FIRST_BLOCK_BYTES / piece > FIRST_BLOCK_PIECES ? (uint32_t)(FIRST_BLOCK_BYTES / piece) : FIRST_BLOCK_PIECES;
  if (pieces < had) pieces = had;
  if (pieces > most) pieces = most;
  VkMemoryRequirements all = {.size = piece * pieces, .alignment = needs.alignment, .memoryTypeBits = needs.memoryTypeBits};
  blocks[empty] = (Block){allocate(all, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0), piece, needs.memoryTypeBits, pieces, 1};
  return empty * BLOCK_PIECES;
}

static void free_memory(VkDeviceMemory memory) {
  const uintptr_t place = (uintptr_t)memory - (uintptr_t)piece_names;
  if (place >= sizeof piece_names) { vkFreeMemory(vk.device, memory, 0); return; }
  Block *block = &blocks[place / BLOCK_PIECES];
  block->taken &= ~(1ull << place % BLOCK_PIECES);
  if (block->taken) return;
  vkFreeMemory(vk.device, block->memory, 0);
  *block = (Block){0};
}

void vk_create_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, uint32_t levels,
                     VkImage *image, VkDeviceMemory *memory) {
  vk_create_shared_image(format, usage, width, height, levels, 0, image, memory);
}

static void create_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, uint32_t levels, int shared, int samples,
                         int in_block, VkImage *image, VkDeviceMemory *memory);

void vk_create_texture_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, uint32_t levels, VkImage *image, VkDeviceMemory *memory) {
  create_image(format, usage, width, height, levels, 0, 1, 1, image, memory);
}

void vk_create_shared_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, uint32_t levels, int shared,
                            VkImage *image, VkDeviceMemory *memory) {
  create_image(format, usage, width, height, levels, shared, 1, 0, image, memory);
}

void vk_create_samples_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, int samples, VkImage *image, VkDeviceMemory *memory) {
  create_image(format, usage, width, height, 1, 0, samples, 0, image, memory);
}

static void create_image(VkFormat format, VkImageUsageFlags usage, uint32_t width, uint32_t height, uint32_t levels, int shared, int samples,
                         int in_block, VkImage *image, VkDeviceMemory *memory) {
  uint32_t both[2] = {vk.queue_family, vk.show_family};
  int concurrent = shared && vk.show_family != vk.queue_family;
  VkImageCreateInfo info = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = format,
                            .extent = {width, height, 1}, .mipLevels = levels, .arrayLayers = 1, .samples = (VkSampleCountFlagBits)samples,
                            .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                            .sharingMode = concurrent ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE,
                            .queueFamilyIndexCount = concurrent ? 2 : 0, .pQueueFamilyIndices = both};
  vk_check(vkCreateImage(vk.device, &info, 0, image), "creating an image");
  VkMemoryRequirements needs;
  vkGetImageMemoryRequirements(vk.device, *image, &needs);
  const int piece = in_block ? take_piece(needs) : -1;
  if (piece >= 0) {
    const Block *block = &blocks[piece / BLOCK_PIECES];
    *memory = (VkDeviceMemory)(uintptr_t)(piece_names + piece);
    vk_check(vkBindImageMemory(vk.device, *image, block->memory, (VkDeviceSize)(piece % BLOCK_PIECES) * block->piece), "binding image memory");
    return;
  }
  *memory = allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
  vk_check(vkBindImageMemory(vk.device, *image, *memory, 0), "binding image memory");
}

VkImageView vk_create_view(VkImage image, VkFormat format, VkImageAspectFlags aspect, uint32_t levels, VkComponentMapping channels) {
  VkImageViewCreateInfo info = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                .format = format, .components = channels, .subresourceRange = {aspect, 0, levels, 0, 1}};
  VkImageView view;
  vk_check(vkCreateImageView(vk.device, &info, 0, &view), "creating an image view");
  return view;
}

void vk_retire(VkImage image, VkImageView view, VkDeviceMemory memory) {
  Frame *frame = vk.frame;
  if (frame->retired_count == frame->retired_capacity) {
    frame->retired_capacity = frame->retired_capacity ? frame->retired_capacity * 2 : 64;
    frame->retired = realloc(frame->retired, (size_t)frame->retired_capacity * sizeof *frame->retired);
  }
  frame->retired[frame->retired_count++] = (Retired){image, view, memory};
}

static Ring create_ring(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags wanted);

Ring vk_create_ring(VkDeviceSize size, VkBufferUsageFlags usage) { return create_ring(size, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT); }

// The processor reads these, which is many times slower from memory it doesn't cache.
Ring vk_create_read_ring(VkDeviceSize size) { return create_ring(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT); }

static Ring create_ring(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags wanted) {
  Ring ring = {.size = size};
  VkBufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size, .usage = usage};
  vk_check(vkCreateBuffer(vk.device, &info, 0, &ring.buffer), "creating a buffer");
  VkMemoryRequirements needs;
  vkGetBufferMemoryRequirements(vk.device, ring.buffer, &needs);
  ring.memory = allocate(needs, wanted, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  vk_check(vkBindBufferMemory(vk.device, ring.buffer, ring.memory, 0), "binding buffer memory");
  vk_check(vkMapMemory(vk.device, ring.memory, 0, VK_WHOLE_SIZE, 0, (void **)&ring.mapped), "mapping a buffer");
  return ring;
}

VkDeviceSize vk_ring_take(Ring *ring, VkDeviceSize bytes, VkDeviceSize alignment) {
  VkDeviceSize at = (ring->used + alignment - 1) / alignment * alignment;
  if (at + bytes > ring->size) return (VkDeviceSize)-1;
  ring->used = at + bytes;
  return at;
}

static Ring frame_ring(int kind) {
  Ring ring = vk_create_ring(ring_bytes[kind], ring_kinds[kind].usage);
  ring.kind = kind;
  return ring;
}

static void free_ring(Ring *ring) {
  vkDestroyBuffer(vk.device, ring->buffer, 0);
  vkFreeMemory(vk.device, ring->memory, 0);
}

static void point_constants(Frame *frame) {
  VkDescriptorBufferInfo blocks[GX_CONSTANT_BLOCKS];
  VkWriteDescriptorSet writes[GX_CONSTANT_BLOCKS];
  for (uint32_t block = 0; block < GX_CONSTANT_BLOCKS; block++) {
    blocks[block] = (VkDescriptorBufferInfo){frame->constants.buffer, 0, GX_CONSTANT_BYTES};
    writes[block] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = frame->constant_set, .dstBinding = block,
                                           .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, .pBufferInfo = &blocks[block]};
  }
  vkUpdateDescriptorSets(vk.device, GX_CONSTANT_BLOCKS, writes, 0, 0);
}

static void new_constant_set(Frame *frame) {
  VkDescriptorSetAllocateInfo set = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = vk.descriptor_pool,
                                     .descriptorSetCount = 1, .pSetLayouts = &vk.set_layouts[SET_CONSTANTS]};
  vk_check(vkAllocateDescriptorSets(vk.device, &set, &frame->constant_set), "allocating a descriptor set");
  point_constants(frame);
}

int vk_ring_grow(Ring *ring, VkDeviceSize bytes) {
  const int kind = ring->kind;
  Frame *frame = vk.frame;
  if (ring->size >= ring_kinds[kind].most || bytes > ring_kinds[kind].most || frame->outgrown_count == MOST_OUTGROWN) return 0;
  VkDeviceSize size = ring->size * 2;
  while (size < bytes) size *= 2;
  ring_bytes[kind] = size;
  frame->outgrown[frame->outgrown_count++] = *ring;
  *ring = frame_ring(kind);
  // The card may not have read the set in use, so it's left as it is and another made.
  if (kind == RING_CONSTANTS) new_constant_set(frame);
  static VkDeviceSize told[RING_KINDS];
  if (size > told[kind]) told[kind] = size, fprintf(stderr, "vulkan: a frame's %s now have %u MB\n", ring_kinds[kind].name, (unsigned)(size >> 20));
  return 1;
}

// With the card done with this frame: what it outgrew goes, and it gets what others needed.
static void settle_rings(Frame *frame) {
  for (int i = 0; i < frame->outgrown_count; i++) free_ring(&frame->outgrown[i]);
  frame->outgrown_count = 0;
  Ring *rings[RING_KINDS] = {[RING_VERTICES] = &frame->vertices, [RING_CONSTANTS] = &frame->constants, [RING_INDICES] = &frame->indices, [RING_STAGING] = &frame->staging};
  // Only uploads are given back: a draw's vertices can wait in theirs over a frame's start.
  static int quiet;
  const VkDeviceSize few = ring_kinds[RING_STAGING].first;
  quiet = frame->staging.used > few || ring_bytes[RING_STAGING] == few ? 0 : quiet + 1;
  if (quiet == QUIET_TURNS) ring_bytes[RING_STAGING] = few, quiet = 0;
  for (int kind = 0; kind < RING_KINDS; kind++) {
    if (rings[kind]->size == ring_bytes[kind]) continue;
    free_ring(rings[kind]);
    *rings[kind] = frame_ring(kind);
    if (kind == RING_CONSTANTS) point_constants(frame);
  }
}

void vk_create_frames(void) {
  for (int kind = 0; kind < RING_KINDS; kind++) ring_bytes[kind] = ring_kinds[kind].first;
  for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
    Frame *frame = &vk.frames[i];
    VkCommandPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = vk.queue_family};
    vk_check(vkCreateCommandPool(vk.device, &pool, 0, &frame->pool), "creating a command pool");
    VkCommandBufferAllocateInfo buffers = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = frame->pool,
                                           .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 2};
    VkCommandBuffer both[2];
    vk_check(vkAllocateCommandBuffers(vk.device, &buffers, both), "creating command buffers");
    frame->draw = both[0];
    frame->upload = both[1];
    VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vk_check(vkCreateFence(vk.device, &fence, 0, &frame->fence), "creating a fence");
    VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    vk_check(vkCreateSemaphore(vk.device, &semaphore, 0, &frame->image_ready), "creating a semaphore");
    frame->vertices = frame_ring(RING_VERTICES);
    frame->constants = frame_ring(RING_CONSTANTS);
    frame->staging = frame_ring(RING_STAGING);
    frame->indices = frame_ring(RING_INDICES);
    new_constant_set(frame);
  }
}

// How pictures meet the display. Waiting for the display's refresh (FIFO) shows each one
// whole, with no tearing; MAILBOX shows the newest at each refresh; IMMEDIATE shows each
// at once and tears. WII_RECOMP_PRESENT=fifo|mailbox|immediate chooses; otherwise the
// first of FIFO, MAILBOX, IMMEDIATE that the display offers. FIFO is always offered.
static VkPresentModeKHR choose_present_mode(void) {
  static const struct { const char *name; VkPresentModeKHR mode; } named[] = {
    {"fifo", VK_PRESENT_MODE_FIFO_KHR}, {"mailbox", VK_PRESENT_MODE_MAILBOX_KHR}, {"immediate", VK_PRESENT_MODE_IMMEDIATE_KHR}};
  uint32_t count = 0;
  vkGetPhysicalDeviceSurfacePresentModesKHR(vk.physical, vk.surface, &count, 0);
  VkPresentModeKHR *modes = calloc(count, sizeof *modes);
  vkGetPhysicalDeviceSurfacePresentModesKHR(vk.physical, vk.surface, &count, modes);
  // The video menu's vsync (video_menu.c), which starts from WII_RECOMP_PRESENT: off takes
  // whichever of the two that don't wait the display offers.
  const char *asked = video_settings_vsync() ? "fifo" : "immediate";
  if (!video_settings_vsync()) {
    int immediate = 0;
    for (uint32_t m = 0; m < count; m++) immediate |= modes[m] == VK_PRESENT_MODE_IMMEDIATE_KHR;
    if (!immediate) asked = "mailbox";
  }
  int chosen = -1;
  for (size_t n = 0; n < sizeof named / sizeof named[0] && chosen < 0; n++) {
    if (asked && strcmp(asked, named[n].name)) continue;
    for (uint32_t m = 0; m < count; m++) {
      if (modes[m] == named[n].mode) chosen = (int)n;
    }
  }
  if (chosen < 0) {
    if (asked) fprintf(stderr, "vulkan: the display doesn't offer %s, so pictures wait for its refresh\n", asked);
    chosen = 0;
  }
  fprintf(stderr, "vulkan: pictures shown with %s (the display offers", named[chosen].name);
  for (uint32_t m = 0; m < count; m++) {
    for (size_t n = 0; n < sizeof named / sizeof named[0]; n++) {
      if (modes[m] == named[n].mode) fprintf(stderr, " %s", named[n].name);
    }
  }
  fprintf(stderr, ")\n");
  free(modes);
  return named[chosen].mode;
}

// Plain 8-bit output, as the picture's values are already what the screen should show.
// Where the system would convert colors for the display, as the Mac does for anything
// labelled sRGB, passing them through unchanged matches what OpenGL shows.
static VkSurfaceFormatKHR choose_surface_format(void) {
  uint32_t count = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(vk.physical, vk.surface, &count, 0);
  VkSurfaceFormatKHR *formats = calloc(count, sizeof *formats);
  vkGetPhysicalDeviceSurfaceFormatsKHR(vk.physical, vk.surface, &count, formats);
  VkSurfaceFormatKHR chosen = formats[0];
  int score = 0;
  for (uint32_t i = 0; i < count; i++) {
    int plain = formats[i].format == VK_FORMAT_B8G8R8A8_UNORM || formats[i].format == VK_FORMAT_R8G8B8A8_UNORM;
    int found = plain ? (formats[i].colorSpace == VK_COLOR_SPACE_PASS_THROUGH_EXT ? 2 : 1) : 0;
    if (found > score) {
      chosen = formats[i];
      score = found;
    }
  }
  fprintf(stderr, "vulkan: window pictures as format %d, color space %s (of %u offered:", (int)chosen.format,
          chosen.colorSpace == VK_COLOR_SPACE_PASS_THROUGH_EXT ? "passed through" : chosen.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR ? "sRGB" : "other", count);
  for (uint32_t i = 0; i < count; i++) fprintf(stderr, " %d/%d", (int)formats[i].format, (int)formats[i].colorSpace);
  fprintf(stderr, ")\n");
  free(formats);
  return chosen;
}

int vk_swapchain_matches_window(void) {
  int width, height;
  window_size(&width, &height);
  return !width || !height || (vk.swap_window_width == width && vk.swap_window_height == height);
}

void vk_create_swapchain(void) {
  vkDeviceWaitIdle(vk.device);
  vk_overlay_forget_swapchain();
  vk_post_forget_swapchain();
  VkSurfaceCapabilitiesKHR capabilities;
  vk_check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.physical, vk.surface, &capabilities), "reading the surface");
  int width, height;
  window_size(&width, &height);
  VkExtent2D extent = capabilities.currentExtent;
  if (extent.width == UINT32_MAX) extent = (VkExtent2D){(uint32_t)width, (uint32_t)height};
  vk.swap_window_width = width;
  vk.swap_window_height = height;
  // The pictures in between and the game's own all wait for their moment (gx_between.c).
  uint32_t wanted_images = gx_between_on ? WANTED_WITH_BETWEEN : WANTED_SWAP_IMAGES;
  uint32_t images = capabilities.minImageCount > wanted_images ? capabilities.minImageCount : wanted_images;
  if (capabilities.maxImageCount && images > capabilities.maxImageCount) images = capabilities.maxImageCount;
  VkSurfaceFormatKHR format = choose_surface_format();
  VkSwapchainKHR old = vk.swapchain;
  VkSwapchainCreateInfoKHR info = {
    .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = vk.surface, .minImageCount = images,
    .imageFormat = format.format, .imageColorSpace = format.colorSpace, .imageExtent = extent, .imageArrayLayers = 1,
    .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT), .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = capabilities.currentTransform,
    .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = choose_present_mode(), .clipped = VK_TRUE, .oldSwapchain = old,
  };
  vk_check(vkCreateSwapchainKHR(vk.device, &info, 0, &vk.swapchain), "creating the swapchain");
  for (uint32_t i = 0; i < vk.swap_count; i++) vkDestroySemaphore(vk.device, vk.swap_done[i], 0);
  if (old) vkDestroySwapchainKHR(vk.device, old, 0);
  vk.swap_extent = extent;
  vk.swap_format = format.format;
  vk.swap_drawable = (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0;
  vkGetSwapchainImagesKHR(vk.device, vk.swapchain, &vk.swap_count, 0);
  vk.swap_images = realloc(vk.swap_images, vk.swap_count * sizeof *vk.swap_images);
  vk.swap_done = realloc(vk.swap_done, vk.swap_count * sizeof *vk.swap_done);
  vkGetSwapchainImagesKHR(vk.device, vk.swapchain, &vk.swap_count, vk.swap_images);
  VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (uint32_t i = 0; i < vk.swap_count; i++) vk_check(vkCreateSemaphore(vk.device, &semaphore, 0, &vk.swap_done[i]), "creating a semaphore");
}

VkCommandBuffer vk_upload_commands(void) {
  Frame *frame = vk.frame;
  if (!frame->upload_started) {
    VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk_check(vkBeginCommandBuffer(frame->upload, &begin), "starting commands");
    frame->upload_started = 1;
  }
  return frame->upload;
}

// Where the driver can't push textures, each change takes a set from this frame's pools.
static void add_texture_pool(Frame *frame) {
  if (frame->texture_pool_count == MAX_TEXTURE_POOLS) { fprintf(stderr, "stop: vulkan: too many texture changes in one frame\n"); exit(10); }
  VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, TEXTURE_SETS_PER_POOL * MAX_TEXTURE_MAPS};
  VkDescriptorPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = TEXTURE_SETS_PER_POOL, .poolSizeCount = 1, .pPoolSizes = &size};
  vk_check(vkCreateDescriptorPool(vk.device, &pool, 0, &frame->texture_pools[frame->texture_pool_count++]), "creating a descriptor pool");
}

VkDescriptorSet vk_texture_set(Frame *frame) {
  if (frame->texture_sets_used % TEXTURE_SETS_PER_POOL == 0 && frame->texture_sets_used / TEXTURE_SETS_PER_POOL == frame->texture_pool_count) {
    add_texture_pool(frame);
  }
  VkDescriptorSetAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                      .descriptorPool = frame->texture_pools[frame->texture_sets_used / TEXTURE_SETS_PER_POOL],
                                      .descriptorSetCount = 1, .pSetLayouts = &vk.set_layouts[SET_TEXTURES]};
  VkDescriptorSet set;
  vk_check(vkAllocateDescriptorSets(vk.device, &info, &set), "allocating a descriptor set");
  frame->texture_sets_used++;
  return set;
}

// Waits for this frame's last turn on the card, then readies it for another.
void vk_frame_begin(Frame *frame) {
  if (frame->submitted) {
    TIMELINE_BEGIN("waiting for the chip");
    vk_check(vkWaitForFences(vk.device, 1, &frame->fence, VK_TRUE, UINT64_MAX), "waiting for the card");
    TIMELINE_END("waiting for the chip");
    vk_check(vkResetFences(vk.device, 1, &frame->fence), "resetting a fence");
    frame->submitted = 0;
  }
  frame->turns++;
  for (int i = 0; i < frame->retired_count; i++) {
    Retired *old = &frame->retired[i];
    vkDestroyImageView(vk.device, old->view, 0);
    vkDestroyImage(vk.device, old->image, 0);
    free_memory(old->memory);
  }
  frame->retired_count = 0;
  settle_rings(frame);
  for (int i = 0; i < frame->texture_pool_count; i++) vk_check(vkResetDescriptorPool(vk.device, frame->texture_pools[i], 0), "resetting a descriptor pool");
  frame->texture_sets_used = 0;
  frame->vertices.used = frame->constants.used = frame->staging.used = frame->indices.used = 0;
  frame->upload_started = 0;
  vk_check(vkResetCommandPool(vk.device, frame->pool, 0), "resetting commands");
  VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  vk_check(vkBeginCommandBuffer(frame->draw, &begin), "starting commands");
  vk.frame = frame;
}

void vk_frame_submit(Frame *frame, VkSemaphore wait, VkSemaphore signal) {
  VkCommandBuffer buffers[2];
  uint32_t count = 0;
  if (frame->upload_started) {
    vk_check(vkEndCommandBuffer(frame->upload), "finishing commands");
    buffers[count++] = frame->upload;
  }
  vk_check(vkEndCommandBuffer(frame->draw), "finishing commands");
  buffers[count++] = frame->draw;
  VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
  VkSubmitInfo info = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = wait ? 1 : 0, .pWaitSemaphores = &wait,
                       .pWaitDstStageMask = &wait_stage, .commandBufferCount = count, .pCommandBuffers = buffers,
                       .signalSemaphoreCount = signal ? 1 : 0, .pSignalSemaphores = &signal};
  vk_check(vkQueueSubmit(vk.queue, 1, &info, frame->fence), "submitting commands");
  frame->submitted = 1;
}
