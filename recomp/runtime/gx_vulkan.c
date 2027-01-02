// The Vulkan backend. Its images count rows from the top as the game does, so the
// picture is stored the right way up and copies aren't turned over. Shaders still
// see OpenGL's clip space, as the viewport's height is negative.
#define _GNU_SOURCE  // For the clock a held picture is timed by.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gx_vulkan.h"
#include "strap_skip.h"
#include "video_menu.h"
#include "debug.h"
#include "timeline.h"
#include "gx_between.h"

#define EFB_PIXEL_WIDTH (EFB_WIDTH * EFB_SCALE)
#define EFB_PIXEL_HEIGHT (EFB_HEIGHT * EFB_SCALE)
enum {
  BYTES_PER_PIXEL = 4,
  // Dropping a picture beats holding up the game, which OpenGL never did either.
  ACQUIRE_TIMEOUT_NS = 0,
  VERTICES_PER_QUAD = 4, INDICES_PER_QUAD = 6, INDICES_PER_TRIANGLE = 3, QUADS = MAX_VERTICES / VERTICES_PER_QUAD,
  QUAD_INDICES = QUADS * INDICES_PER_QUAD, SHAPE_INDICES = MAX_VERTICES * INDICES_PER_TRIANGLE,
  FIRST_QUAD_INDEX = 0, FIRST_STRIP_INDEX = QUAD_INDICES, FIRST_FAN_INDEX = QUAD_INDICES + SHAPE_INDICES,
  INDEX_COUNT = QUAD_INDICES + SHAPE_INDICES * 2,
};

static const char *const clear_vertex_source =
  "layout(push_constant) uniform Clear { vec4 color; float depth; };\n"
  "void main() {\n"
  "  vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
  "  gl_Position = vec4(corner * 2.0 - 1.0, depth, 1.0);\n"
  "}\n";
static const char *const clear_fragment_source =
  "layout(push_constant) uniform Clear { vec4 color; float depth; };\n"
  "GX_VARYING(0) out vec4 out_color;\n"
  "void main() { out_color = color; }\n";

typedef struct {
  float color[4], depth;
} ClearValues;

struct GxTexture {
  VkImage image;
  VkImageView view;
  VkDeviceMemory memory;
  int width, height, depth, written;
  int levels;  // More than 1 when it has smaller versions of itself, as a shadow drawn apart does.
  GxChannels channels;
  uint32_t copied_frame, strip_frame;
  VkImageView attach_view;  // With framebuffer, when its image can be drawn into: see the side picture.
  VkFramebuffer framebuffer;
  unsigned attach_generation;  // The picture size its framebuffer was made for (efb_generation).
  int owed;  // Its copy was skipped: 1 the picture, 2 an empty layer, 3 depth. 4 adds: given up late, 8: drawn apart.
  uint32_t owed_frame;
  // Its copy came out one value everywhere, and draws sample a 1 by 1 image of it instead
  // (flat_view). The rest says how to make the whole image, should it be needed after all.
  VkImageView flat_view;
  struct { int depth, width, height; GxChannels channels; float value[4]; } flat;
  // A shadow's: its image was drawn into and is again once it's replaced (closeup_copy).
  VkImageView shadow_view;
  VkFramebuffer shadow_framebuffer;
  unsigned shadow_generation;
  int levels_owed;  // Its smaller versions aren't made yet.
};
static uint32_t frame_serial;
// Whether the picture's depth is one value everywhere, as after a whole clear with
// nothing written since. A copy of it is then that value, with no picture to store
// and copy from.
static struct { int known; float value; } flat_depth;

static int in_strip, strip_rest;
enum { LAYER_IDLE, LAYER_PICTURE_COPIED, LAYER_CLEARED, LAYER_EMPTY_COPIED, LAYER_CLEARED_AGAIN, LAYER_PICTURE_BACK, LAYER_DEPTH_COPIED, LAYER_DEPTH_CLEARED,
       LAYER_SIDE, LAYER_SIDE_COPIED, LAYER_SIDE_CLEARED };
static struct {
  int step, off, real;  // Real: the layer has something in it, drawn into the side picture.
  GxTexture *picture, *layer, *depth;
  GxRectangle from;
  int width, height, depth_width, depth_height;
  GxChannels picture_channels, layer_channels;
  GxClear clears[3];
} empty_layer;
static struct {
  int bands;
  float bottom, top;
  GxShader first_shader, next_shader;
  float next_box[4];
  float first_box[4], candidate_box[4];
  GxShader candidate_shader;
  int recorded_anything_lasting;
} cover;
static struct {
  int number, last_in_frame, read_depth, saw_depth_clear, frame_began;
  uint32_t shape, last_shape;
  char no_load[32], no_store[32];
  // Passes that tested, wrote or cleared depth, or had it copied after them, this frame and the last.
  char touched[32], last_touched[32];
  // How each pass opened, this frame and the last: what was learned of a pass holds only
  // while the frame has opened every pass so far as the last one did.
  uint32_t opened[32], last_opened[32];
  int off_course;
  float clear_depth;
} depth_use;

typedef struct {
  GxTexture *texture;
  GxSampling sampling;
} Binding;

static GxShader shader_in_use, clear_shader;
static GxRenderState state_in_use;
static VkViewport viewport_wanted, viewport_set;
static VkRect2D scissor_wanted, scissor_set;
static VkPipeline pipeline_set, pipeline_before;  // The last is for a draw's first part, if it has two (vk_state_parts).
static GxTexture *blank_texture;
static Binding bindings[MAX_TEXTURE_MAPS];
static VkDescriptorImageInfo maps_set[MAX_TEXTURE_MAPS];
static Ring shape_indices;  // Strips, fans and quads as triangles: Metal has no fans, and one kind of pipeline serves all.
static VkDeviceSize reserved_at, reserved_stride;
static int pass_open;
static VkBuffer index_buffer_bound, vertex_buffer_bound;
// Galaxy 2 draws its models as hundreds of short strips a frame, one after another with
// nothing set between them. Each is a draw to the card, and on the Pi a draw costs about
// as much as its triangles. So strips that follow on in the frame's vertices, with nothing
// recorded between them, are joined: their triangles' corners are written out as one list,
// in the order and with the turn each strip's would have, and drawn once. Anything else
// recorded first sends the strips gathered so far.
static struct { int open; int32_t first, next; VkDeviceSize index_at; uint32_t indices; } run;
// A draw is recorded once for each of its parts, and the pipeline set is its last one's.
static int begin_parts(VkCommandBuffer commands) {
  if (pipeline_before) vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_before);
  return pipeline_before != VK_NULL_HANDLE;
}
static int next_part(VkCommandBuffer commands, int part) {
  if (part) vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_set);
  return part - 1;
}
static void flush_run(void) {
  if (!run.open) return;
  run.open = 0;
  VkCommandBuffer commands = vk.frame->draw;
  if (index_buffer_bound != vk.frame->indices.buffer) {
    vkCmdBindIndexBuffer(commands, vk.frame->indices.buffer, 0, VK_INDEX_TYPE_UINT16);
    index_buffer_bound = vk.frame->indices.buffer;
  }
  for (int part = begin_parts(commands); part >= 0; part = next_part(commands, part)) {
    vkCmdDrawIndexed(commands, run.indices, 1, (uint32_t)(run.index_at / sizeof(uint16_t)), run.first, 0);
  }
}
// Space in one of this frame's rings, which grows when it's full. -1 once it can't.
static VkDeviceSize take_room(Ring *ring, VkDeviceSize bytes, VkDeviceSize alignment) {
  VkDeviceSize at = vk_ring_take(ring, bytes, alignment);
  if (at != (VkDeviceSize)-1) return at;
  flush_run();  // Strips gathered so far are in the one it has.
  return vk_ring_grow(ring, bytes) ? vk_ring_take(ring, bytes, alignment) : at;
}
static VkRect2D pass_area;
static unsigned restarts, reserved_restarts;  // How often the frame's memory has started over.

// The latest value of each constant block. A new frame has its own memory, and a block
// sent long ago must still reach it, so values wait here until a draw needs them.
static uint8_t blocks[GX_CONSTANT_BLOCKS][GX_CONSTANT_BYTES];
static uint32_t block_bytes[GX_CONSTANT_BLOCKS], block_offsets[GX_CONSTANT_BLOCKS];
static unsigned blocks_waiting;

static void window_prepare(void) { glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); }

static void window_ready(struct GLFWwindow *window) { vk_create_instance_and_surface(window); }

static void barrier(VkCommandBuffer commands, VkImage image, VkImageAspectFlags aspect, uint32_t level, uint32_t levels, VkImageLayout from, VkImageLayout to,
                    VkPipelineStageFlags from_stage, VkAccessFlags from_access, VkPipelineStageFlags to_stage, VkAccessFlags to_access) {
  VkImageMemoryBarrier info = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = from_access, .dstAccessMask = to_access, .oldLayout = from, .newLayout = to,
                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = image,
                               .subresourceRange = {aspect, level, levels, 0, 1}};
  vkCmdPipelineBarrier(commands, from_stage, to_stage, 0, 0, 0, 0, 0, 1, &info);
}

#define COLOR_ATTACHMENT_STAGE VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
#define COLOR_ATTACHMENT_ACCESS (VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT)
#define DEPTH_ATTACHMENT_STAGE (VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT)
#define DEPTH_ATTACHMENT_ACCESS (VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)

// With more than one sample a pixel, the picture is drawn into these instead, and its own two
// images hold what they come to, worked out each time something reads them.
static struct {
  VkImage color, depth;
  VkImageView color_view, depth_view;
  VkDeviceMemory color_memory, depth_memory;
  VkRenderPass depth_pass;  // Draws nothing: ending it resolves depth.
  VkFramebuffer depth_framebuffer;
} samples;

static VkRect2D clip_to_efb(const GxRectangle *area);

// The picture's two images between drawing into them and being read as a copy's source,
// for the area to be read, or all of it.
static void efb_color_to_source(VkCommandBuffer commands, const GxRectangle *area) {
  if (vk.samples > 1) {
    VkRect2D read = area ? clip_to_efb(area) : (VkRect2D){{0, 0}, {EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT}};
    barrier(commands, samples.color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageResolve region = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {read.offset.x, read.offset.y, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                             {read.offset.x, read.offset.y, 0}, {read.extent.width, read.extent.height, 1}};
    if (read.extent.width && read.extent.height) {
      vkCmdResolveImage(commands, samples.color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    }
    barrier(commands, samples.color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
    barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    return;
  }
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
}

static void efb_color_to_target(VkCommandBuffer commands) {
  if (vk.samples > 1) return;
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
}

// Depth of several samples doesn't average: a pixel takes its first sample's, which is one
// that was really drawn there.
static void efb_depth_to_source(VkCommandBuffer commands) {
  if (vk.samples > 1) {
    barrier(commands, samples.depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            DEPTH_ATTACHMENT_STAGE, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, DEPTH_ATTACHMENT_STAGE | COLOR_ATTACHMENT_STAGE,
            DEPTH_ATTACHMENT_ACCESS | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT);
    barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, DEPTH_ATTACHMENT_STAGE | COLOR_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderPassBeginInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = samples.depth_pass, .framebuffer = samples.depth_framebuffer,
                                  .renderArea = {{0, 0}, {EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT}}};
    vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdEndRenderPass(commands);
    barrier(commands, samples.depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            DEPTH_ATTACHMENT_STAGE | COLOR_ATTACHMENT_STAGE, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
    barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            DEPTH_ATTACHMENT_STAGE | COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    return;
  }
  barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          DEPTH_ATTACHMENT_STAGE, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
}

static void efb_depth_to_target(VkCommandBuffer commands) {
  if (vk.samples > 1) return;
  barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
}

enum { CLEARS_COLOR = 1, CLEARS_DEPTH = 2, DROPS_DEPTH = 4, VISIBLE_HEIGHT = 456, MAX_PASSES = 32 };
static VkRenderPass render_passes[8], plain_passes[8], shadow_passes[8];  // The picture's, with one sample a pixel, and a shadow's.
static VkFramebuffer visible_framebuffer;  // Same memory, ending where the visible picture does.
// The same two with a scratch depth picture in place of the real one, for passes that
// never touch depth. Render passes only care about formats, so every pipeline works with
// either. The scratch depth is cleared on the chip and thrown away, and the real depth
// stays in memory untouched, so a pass of effects or a HUD after the scene moves no
// depth at all, where it would otherwise load and store all of it.
static VkImage scratch_depth;
static VkImageView scratch_depth_view;
static VkFramebuffer depthless_framebuffer, visible_depthless_framebuffer;
static int pass_depthless;  // The open pass uses the scratch depth.

// A clear waits for the next pass and becomes how that pass starts, which spares
// the chip loading and storing a picture only to overwrite it.
static struct { int kind; VkRect2D area; VkClearValue values[2]; } waiting_clear;

static void create_render_passes(VkRenderPass *passes, VkFormat format, int count) {
  VkAttachmentDescription attachments[2] = {
    {.format = format, .samples = (VkSampleCountFlagBits)count, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
     .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
     .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
    {.format = DEPTH_FORMAT, .samples = (VkSampleCountFlagBits)count, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
     .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
     .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
  };
  VkAttachmentReference color = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, depth = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  VkSubpassDescription subpass = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &color, .pDepthStencilAttachment = &depth};
  VkRenderPassCreateInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 2, .pAttachments = attachments, .subpassCount = 1, .pSubpasses = &subpass};
  for (int kind = 0; kind < 8; kind++) {
    attachments[1].storeOp = kind & DROPS_DEPTH ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].loadOp = kind & CLEARS_COLOR ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    attachments[1].loadOp = kind & CLEARS_DEPTH ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    vk_check(vkCreateRenderPass(vk.device, &info, 0, &passes[kind]), "creating the render pass");
  }
}

static void create_depth_pass(void) {
  VkAttachmentDescription2 attachments[2] = {
    {.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, .format = DEPTH_FORMAT, .samples = (VkSampleCountFlagBits)vk.samples,
     .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
     .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
     .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
    {.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2, .format = DEPTH_FORMAT, .samples = VK_SAMPLE_COUNT_1_BIT,
     .loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
     .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
     .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
  };
  VkAttachmentReference2 many = {.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2, .attachment = 0, .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                                 .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT}, one = many;
  one.attachment = 1;
  VkSubpassDescriptionDepthStencilResolve resolve = {.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE, .depthResolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT,
                                                     .stencilResolveMode = VK_RESOLVE_MODE_NONE, .pDepthStencilResolveAttachment = &one};
  VkSubpassDescription2 subpass = {.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2, .pNext = &resolve, .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
                                   .pDepthStencilAttachment = &many};
  VkRenderPassCreateInfo2 info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2, .attachmentCount = 2, .pAttachments = attachments, .subpassCount = 1, .pSubpasses = &subpass};
  vk_check(vk.create_render_pass_2(vk.device, &info, 0, &samples.depth_pass), "creating the pass that resolves depth");
}

// The passes for vk.samples, and first the ones with a single sample, which stay.
static void create_render_pass(void) {
  if (!plain_passes[0]) create_render_passes(plain_passes, COLOR_FORMAT, 1), create_render_passes(shadow_passes, SHADOW_FORMAT, 1);
  vk.plain_pass = plain_passes[0];
  vk.shadow_pass = shadow_passes[0];
  if (vk.samples > 1) create_render_passes(render_passes, COLOR_FORMAT, vk.samples), create_depth_pass();
  else memcpy(render_passes, plain_passes, sizeof render_passes);
  vk.render_pass = render_passes[0];
}

static void free_render_pass(void) {
  if (vk.samples <= 1) return;
  for (int kind = 0; kind < 8; kind++) vkDestroyRenderPass(vk.device, render_passes[kind], 0);
  vkDestroyRenderPass(vk.device, samples.depth_pass, 0);
}

static int samples_allowed(void) {
  gx_samples_most = vk.most_samples;
  if (gx_samples_wanted <= vk.most_samples) return gx_samples_wanted > 1 ? gx_samples_wanted : 1;
  fprintf(stderr, "picture: the card can't draw %d samples a pixel, so it draws %d\n", gx_samples_wanted, vk.most_samples);
  return vk.most_samples;
}

// Kept so the picture can be made again at another size (rescale, from the video menu).
static VkDeviceMemory color_memory, depth_memory, scratch_memory;
static unsigned efb_generation;  // Counts the sizes the picture has had.

static void create_efb(void) {
  static const VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  vk_create_image(COLOR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, 1, &vk.efb_color, &color_memory);
  vk_create_image(DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, 1, &vk.efb_depth, &depth_memory);
  vk.efb_color_view = vk_create_view(vk.efb_color, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, plain);
  vk.efb_depth_view = vk_create_view(vk.efb_depth, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, 1, plain);
  VkImageView views[2] = {vk.efb_color_view, vk.efb_depth_view};
  if (vk.samples > 1) {
    vk_create_samples_image(COLOR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, vk.samples, &samples.color, &samples.color_memory);
    vk_create_samples_image(DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, vk.samples, &samples.depth, &samples.depth_memory);
    samples.color_view = vk_create_view(samples.color, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, plain);
    samples.depth_view = vk_create_view(samples.depth, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, 1, plain);
    VkImageView both[2] = {samples.depth_view, vk.efb_depth_view};
    VkFramebufferCreateInfo resolving = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = samples.depth_pass, .attachmentCount = 2, .pAttachments = both,
                                         .width = EFB_PIXEL_WIDTH, .height = EFB_PIXEL_HEIGHT, .layers = 1};
    vk_check(vkCreateFramebuffer(vk.device, &resolving, 0, &samples.depth_framebuffer), "creating the framebuffer");
    views[0] = samples.color_view, views[1] = samples.depth_view;
  }
  VkFramebufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = vk.render_pass, .attachmentCount = 2, .pAttachments = views, .layers = 1};
  info.width = EFB_PIXEL_WIDTH;
  info.height = EFB_PIXEL_HEIGHT;
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &vk.efb_framebuffer), "creating the framebuffer");
  info.height = VISIBLE_HEIGHT * EFB_SCALE;
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &visible_framebuffer), "creating the framebuffer");
  vk_create_samples_image(DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, vk.samples,
                          &scratch_depth, &scratch_memory);
  scratch_depth_view = vk_create_view(scratch_depth, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, 1, plain);
  views[1] = scratch_depth_view;
  info.height = EFB_PIXEL_HEIGHT;
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &depthless_framebuffer), "creating the framebuffer");
  info.height = VISIBLE_HEIGHT * EFB_SCALE;
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &visible_depthless_framebuffer), "creating the framebuffer");
}

// Fresh memory holds anything, so the picture starts as blank as OpenGL's did in practice.
static void blank_efb(VkCommandBuffer commands) {
  VkClearColorValue color = {{0, 0, 0, 0}};
  VkClearDepthStencilValue depth = {0, 0};
  VkImageSubresourceRange color_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, depth_range = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdClearColorImage(commands, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &color_range);
  vkCmdClearDepthStencilImage(commands, vk.efb_depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &depth, 1, &depth_range);
  barrier(commands, scratch_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
  barrier(commands, vk.efb_depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
  if (vk.samples <= 1) return;
  barrier(commands, samples.color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  barrier(commands, samples.depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  vkCmdClearColorImage(commands, samples.color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &color_range);
  vkCmdClearDepthStencilImage(commands, samples.depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &depth, 1, &depth_range);
  barrier(commands, samples.color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
  barrier(commands, samples.depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
}

static GxTexture *texture_create(void) { return calloc(1, sizeof(GxTexture)); }
static void retire_attachment(GxTexture *t);

static void upload_pixels(GxTexture *texture, uint32_t width, uint32_t height, uint32_t levels, const uint8_t *rgba);

// A new commands buffer knows nothing of what the last one had set.
// The bounding box's four values, which shaders with it on widen (see bounding_box_set).
static struct { Ring ring; VkDescriptorSet set; int bound; } box;

static void forget_set_state(void) {
  flush_run();
  pipeline_set = VK_NULL_HANDLE;
  box.bound = 0;
  memset(&viewport_set, 0, sizeof viewport_set);
  memset(&scissor_set, 0, sizeof scissor_set);
  memset(maps_set, 0, sizeof maps_set);
  index_buffer_bound = vertex_buffer_bound = VK_NULL_HANDLE;
  for (int i = 0; i < GX_CONSTANT_BLOCKS; i++) {
    if (block_bytes[i]) blocks_waiting |= 1u << i;
  }
}

// A peek as a frame begins reads the frame just shown (gx_efb.c), and a read waits for all
// the work sent before it: in Galaxy 2, a pass of effects and four copies read back, about
// 8 ms of the card's work after depth last changed. So when a frame begins with such a
// read, the next is made where this frame's depth has changed as many times as last frame's
// did, at the first draw after that leaves it alone, and sent at once. It answers the read
// if depth hasn't changed since, and otherwise the read is made as before. Every draw that
// writes depth, clear of it and poke counts, held back or not, so a miss only waits.
static struct {
  uint32_t armed_frame;  // The frame expecting it, plus 1; 0 for none.
  int depth, unused, off;
  GxRectangle area;
  unsigned ticket, version, changes, last_changes;  // Depth changes this frame and last.
} early_read;
static unsigned depth_version;
static void depth_changed(void) { depth_version++, early_read.changes++; }
static int early_read_due(void);
static void make_early_read(int count);

static void mark_frame_start(void);
// Commands go to the card in batches, one a picture and more when something must wait
// for it. Each frame's set remembers the batch it was last sent as, and the newest batch
// the card is known to have finished is kept, so a read back can tell when it's there.
static uint32_t batch = 1, sent_batch[FRAMES_IN_FLIGHT], finished_batch;

// Starts a set of commands after the last was sent, with nothing of the picture's own.
static unsigned draws_since_submit;
static void begin_batch(Frame *frame) {
  draws_since_submit = 0;
  if (run.open) {  // Its commands were sent without the strips; a bug, so said rather than drawn wrong quietly.
    fprintf(stderr, "stop: vulkan: joined strips were left out of a batch\n");
    exit(10);
  }
  if (vk.frame && vk.frame->submitted) sent_batch[vk.frame - vk.frames] = batch++;
  int was_sent = frame->submitted;
  vk_frame_begin(frame);
  if (was_sent && sent_batch[frame - vk.frames] > finished_batch) finished_batch = sent_batch[frame - vk.frames];
  pass_open = 0;
  restarts++;
  forget_set_state();
}

static void begin_frame(Frame *frame) {
  begin_batch(frame);
  frame_serial++;
  if (depth_use.shape != depth_use.last_shape) {
    memset(depth_use.no_load, 0, sizeof depth_use.no_load);
    memset(depth_use.no_store, 0, sizeof depth_use.no_store);
  }
  memcpy(depth_use.last_touched, depth_use.touched, sizeof depth_use.touched);
  memset(depth_use.touched, 0, sizeof depth_use.touched);
  memcpy(depth_use.last_opened, depth_use.opened, sizeof depth_use.opened);
  memset(depth_use.opened, 0, sizeof depth_use.opened);
  depth_use.off_course = 0;
  depth_use.last_shape = depth_use.shape;
  depth_use.shape = 0;
  flat_depth.known = 0;
  cover.recorded_anything_lasting = 0;
  cover.bands = 0;
  cover.first_shader = cover.next_shader;
  memcpy(cover.first_box, cover.next_box, sizeof cover.first_box);
  cover.next_shader = 0;
  depth_use.number = 0;
  depth_use.frame_began = 0;
  early_read.last_changes = early_read.changes;
  early_read.changes = 0;
  if (strip_rest) strip_rest--;
  mark_frame_start();
  forget_set_state();
}

// Timing of one frame in every 300, on when WII_RECOMP_GPU_TIMES is set, or in every n
// when it is set to a number n of 2 or more.
enum { MARKS = 96 };
static VkQueryPool mark_pool; static int marks, mark_on = -1, mark_frame, mark_period = 300; static int capturing; static char mark_names[MARKS][48];
// Draws recorded, counted where they land: a draw that reopens a pass belongs to the new one.
static unsigned mark_draws, recorded_draws;
static void mark(const char *name, int w, int h) {
  if (!capturing || marks >= MARKS || in_strip) return;
  flush_run();
  vkCmdWriteTimestamp(vk.frame->draw, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, mark_pool, (uint32_t)marks);
  snprintf(mark_names[marks], 48, "%s %dx%d draws %u", name, w, h, recorded_draws - mark_draws);
  mark_draws = recorded_draws;
  marks++;
}
static void counters_start(void);
static VkQueryPool count_pool;
static int count_next, count_open;
static void mark_frame_start(void) {
  if (mark_on < 0) { mark_on = getenv("WII_RECOMP_GPU_TIMES") != 0;
    if (mark_on && atoi(getenv("WII_RECOMP_GPU_TIMES")) >= 2) mark_period = atoi(getenv("WII_RECOMP_GPU_TIMES"));
    if (mark_on) { VkQueryPoolCreateInfo q = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = MARKS};
      vk_check(vkCreateQueryPool(vk.device, &q, 0, &mark_pool), "query pool");
      if (vk.counting) counters_start(); } }
  capturing = 0;
  if (!mark_on || ++mark_frame % mark_period) return;
  vkCmdResetQueryPool(vk.frame->draw, mark_pool, 0, MARKS);
  // Counting can't be reset in the commands that count, but the upload commands run first.
  if (count_pool) vkCmdResetQueryPool(vk_upload_commands(), count_pool, 0, MARKS);
  count_next = 0; count_open = -1;
  marks = 0; capturing = 1; mark("start", 0, 0);
}
// With WII_RECOMP_GPU_COUNTERS as well, the card counts its own work in each pass of
// those frames: a list of the driver's counter names, 1 for a set that shows where the
// pixel work goes, or list to print the names the card has. Only for measuring; a pass sent in parts is counted by part.
enum { COUNTERS = 16 };
static const char *const default_counters =
  "FEP-valid-quads,TLB-quads-not-passing-z-and-stencil-test,TLB-quads-passing-z-and-stencil-test,TLB-quads-written-to-color-buffer,"
  "FEP-valid-primitives-no-rendered-pixels,FEP-valid-primitives-rendered-pixels,PTB-primitives-discarded-outside-viewport,"
  "PTB-primitives-discarded-reversed,QPU-total-active-clk-cycles-vertex-coord-shading,QPU-total-active-clk-cycles-fragment-shading,"
  "QPU-total-clk-cycles-waiting-TMU,QPU-total-clk-cycles-waiting-varyings,QPU-total-idle-clk-cycles,TMU-total-text-quads-access,"
  "TMU-total-text-cache-miss,cycle-count";
static VkQueryPool count_pool;
static int counter_count, count_next, count_open = -1;
static VkCommandBuffer count_commands;
static char counter_names[COUNTERS][64], count_names[MARKS][48];

static void counters_start(void) {
  const char *wanted = getenv("WII_RECOMP_GPU_COUNTERS");
  if (!wanted || !strcmp(wanted, "1")) wanted = default_counters;
  PFN_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR list = (PFN_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR)
    vkGetInstanceProcAddr(vk.instance, "vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR");
  uint32_t total = 0;
  if (list) list(vk.physical, vk.queue_family, &total, 0, 0);
  VkPerformanceCounterKHR *counters = calloc(total ? total : 1, sizeof *counters);
  VkPerformanceCounterDescriptionKHR *about = calloc(total ? total : 1, sizeof *about);
  for (uint32_t i = 0; i < total; i++) {
    counters[i].sType = VK_STRUCTURE_TYPE_PERFORMANCE_COUNTER_KHR;
    about[i].sType = VK_STRUCTURE_TYPE_PERFORMANCE_COUNTER_DESCRIPTION_KHR;
  }
  if (list) list(vk.physical, vk.queue_family, &total, counters, about);
  if (!strcmp(wanted, "list")) {
    for (uint32_t i = 0; i < total; i++) fprintf(stderr, "gpu counter %s: %s\n", about[i].name, about[i].description);
  }
  uint32_t chosen[COUNTERS];
  for (const char *name = wanted; *name && counter_count < COUNTERS;) {
    size_t length = strcspn(name, ",");
    int found = 0;
    for (uint32_t i = 0; i < total && !found; i++) {
      if (strlen(about[i].name) != length || strncmp(about[i].name, name, length)) continue;
      chosen[counter_count] = i;
      snprintf(counter_names[counter_count++], 64, "%s", about[i].name);
      found = 1;
    }
    if (!found) fprintf(stderr, "gpu counters: the card has no counter named %.*s\n", (int)length, name);
    name += length + (name[length] == ',');
  }
  free(counters);
  free(about);
  VkQueryPoolPerformanceCreateInfoKHR which = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_PERFORMANCE_CREATE_INFO_KHR, .queueFamilyIndex = vk.queue_family,
                                               .counterIndexCount = (uint32_t)counter_count, .pCounterIndices = chosen};
  PFN_vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR passes_for = (PFN_vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR)
    vkGetInstanceProcAddr(vk.instance, "vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR");
  uint32_t passes = 0;
  if (counter_count && passes_for) passes_for(vk.physical, &which, &passes);
  // Counting more than the card can at once would need each frame sent several times.
  if (!counter_count || passes != 1) {
    fprintf(stderr, "gpu counters: %d counters need %u runs of each frame; ask for fewer\n", counter_count, passes);
    return;
  }
  VkQueryPoolCreateInfo q = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .pNext = &which, .queryType = VK_QUERY_TYPE_PERFORMANCE_QUERY_KHR, .queryCount = MARKS};
  vk_check(vkCreateQueryPool(vk.device, &q, 0, &count_pool), "counter pool");
}

// Before a pass begins, and after it ends: counting can't start or stop inside one.
static void count_begin(void) {
  if (!capturing || !count_pool || in_strip || count_open >= 0 || count_next >= MARKS) return;
  count_commands = vk.frame->draw;
  vkCmdBeginQuery(count_commands, count_pool, (uint32_t)count_next, 0);
  count_open = count_next++;
}
static void count_end(const char *name, int w, int h) {
  if (count_open < 0 || vk.frame->draw != count_commands) return;
  vkCmdEndQuery(count_commands, count_pool, (uint32_t)count_open);
  snprintf(count_names[count_open], 48, "%s %dx%d", name, w, h);
  count_open = -1;
}
static void count_report(void) {
  if (!count_next) return;
  static VkPerformanceCounterResultKHR results[MARKS][COUNTERS];
  size_t stride = sizeof results[0][0] * (size_t)counter_count;
  vkGetQueryPoolResults(vk.device, count_pool, 0, (uint32_t)count_next, stride * (size_t)count_next, results, stride, VK_QUERY_RESULT_WAIT_BIT);
  for (int i = 0; i < count_next; i++) {
    fprintf(stderr, "  counts %s:", count_names[i]);
    const VkPerformanceCounterResultKHR *r = (const VkPerformanceCounterResultKHR *)((const char *)results + stride * (size_t)i);
    for (int c = 0; c < counter_count; c++) fprintf(stderr, " %s=%llu", counter_names[c], (unsigned long long)r[c].uint64);
    fprintf(stderr, "\n");
  }
}

static void mark_report(void) {
  if (!capturing) return;
  vkQueueWaitIdle(vk.queue);
  static uint64_t t[MARKS];
  vkGetQueryPoolResults(vk.device, mark_pool, 0, (uint32_t)marks, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
  double period = vk.limits.timestampPeriod;
  fprintf(stderr, "gpu frame %.2f ms\n", (t[marks - 1] - t[0]) * period / 1e6);
  for (int i = 1; i < marks; i++) fprintf(stderr, "  %6.2f ms %s\n", (t[i] - t[i - 1]) * period / 1e6, mark_names[i]);
  count_report();
  capturing = 0;
}
// The game draws small pictures into a strip below the visible one and copies them out,
// between chunks of its scene. Each would split the scene's pass, and a tile-based chip
// then stores and reloads everything. So that work goes in the commands that run first,
// and the scene's pass stays open. A draw there can't read what this frame's scene made.
static int in_strip, strip_off = -1, strip_rest;
static uint32_t frame_serial;
static VkCommandBuffer scene_commands;
static struct { int open; VkRect2D area; int kind; VkRect2D clear_area; VkClearValue values[2]; } scene_state;
static void forget_set_state(void);
static void give_up_layer(void);
static int layer_draw(int count);
static void start_pass_with_clear(void);
static void end_pass(void);
static void closeup_pause(void);

static void enter_strip(void) {
  flush_run();
  closeup_pause();
  scene_state.open = pass_open;
  scene_state.area = pass_area;
  scene_state.kind = waiting_clear.kind;
  scene_state.clear_area = waiting_clear.area;
  memcpy(scene_state.values, waiting_clear.values, sizeof scene_state.values);
  pass_open = 0;
  waiting_clear.kind = 0;
  scene_commands = vk.frame->draw;
  vk.frame->draw = vk_upload_commands();
  in_strip = 1;
  forget_set_state();
}

static void leave_strip(void) {
  if (!in_strip) return;
  flush_run();
  end_pass();
  in_strip = 0;
  vk.frame->draw = scene_commands;
  pass_open = scene_state.open;
  pass_area = scene_state.area;
  waiting_clear.kind = scene_state.kind;
  waiting_clear.area = scene_state.clear_area;
  memcpy(waiting_clear.values, scene_state.values, sizeof scene_state.values);
  forget_set_state();
}

// Called before any work, with whether that work is in the strip.
static void route_work(int strip) {
  if (strip_off < 0) strip_off = getenv("WII_RECOMP_NO_STRIP") != 0;
  if (strip && !in_strip && !strip_off && !strip_rest) enter_strip();
  else if (!strip) leave_strip();
}

// Most frames repeat. A pass that clears depth before reading it needn't load it, and
// the last pass needn't store it if the next frame clears it first. Each is learned from
// the frame before and forgotten the moment the game does otherwise.

static void forget_depth_use(void) {
  memset(depth_use.no_load, 0, sizeof depth_use.no_load);
  memset(depth_use.no_store, 0, sizeof depth_use.no_store);
}

// A pass about to open, by a clear or by a draw, over an area: whether the frame still goes
// as the last one did. When the game puts in a pass the last frame didn't have (Sonic
// Unleashed, the first frame after a camera cut, adds a small pass in the picture's corner),
// every pass after it has a new place, and what was learned at that place belongs to
// another pass: the corner's clear was dropped as the last frame's final pass's depth was,
// and the scene behind it failed its depth test there for one frame.
static void pass_opening(int by_clear, const VkRect2D *area) {
  int n = depth_use.number;
  if (in_strip) return;
  if (n >= MAX_PASSES) { depth_use.off_course = 1; return; }
  uint32_t how = (uint32_t)by_clear << 31 ^ (uint32_t)area->offset.x * 2654435761u ^ (uint32_t)area->offset.y * 40503u
               ^ area->extent.width * 97u ^ area->extent.height * 7919u ^ 1u;
  depth_use.opened[n] = how;
  if (depth_use.last_opened[n] != how) depth_use.off_course = 1;
}

static void depth_touched(int n) {
  if (!in_strip && n >= 0 && n < MAX_PASSES) depth_use.touched[n] = 1;
}

static int pass_kind_learned(void) {
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_KEEP_DEPTH") != 0;
  int n = depth_use.number;
  if (off || in_strip || n >= MAX_PASSES || depth_use.off_course) return 0;
  return (depth_use.no_load[n] ? CLEARS_DEPTH : 0) | (depth_use.no_store[n] ? DROPS_DEPTH : 0);
}

// A layer's color can go to a second picture while the first stays where it is, so the
// first needn't be copied out and drawn back. Depth is shared. See the layers below.
static struct { VkImage image; VkDeviceMemory memory; VkImageView view; VkFramebuffer framebuffer; int on; } side;

static VkFramebuffer framebuffer_for(int visible, int depthless) {
  if (side.on && !in_strip) return side.framebuffer;
  if (depthless) return visible ? visible_depthless_framebuffer : depthless_framebuffer;
  return visible ? visible_framebuffer : vk.efb_framebuffer;
}

// Whether the pass about to open can do without depth: the work opening it doesn't use
// it, and the pass at this place in the last frame didn't either, so it likely won't. If
// a draw needing depth comes after all, the pass ends and another opens with the real depth.
static int next_work_uses_depth, next_work_covers;
static int depthless_pass_wanted(void) {
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_DEPTH_EVERY_PASS") != 0;
  int n = depth_use.number;
  return !off && !in_strip && !(side.on) && !next_work_uses_depth && n < MAX_PASSES && !depth_use.off_course && !depth_use.last_touched[n];
}

static int pass_began_as;  // For the GPU times: how the open pass began, as render pass kind, plus 16 if by a clear.

static void closeup_pause(void);
static void start_pass_with_clear(void) {
  closeup_pause();
  pass_opening(1, &waiting_clear.area);
  int learned = pass_kind_learned();
  if (learned & CLEARS_DEPTH) waiting_clear.values[1].depthStencil.depth = depth_use.clear_depth;
  waiting_clear.kind |= learned;
  int depthless = !(waiting_clear.kind & CLEARS_DEPTH) && depthless_pass_wanted();
  if (depthless) {
    waiting_clear.kind |= CLEARS_DEPTH | DROPS_DEPTH;
    waiting_clear.values[1].depthStencil.depth = 1.0f;
  }
  depth_use.read_depth = depth_use.saw_depth_clear = 0;
  VkRect2D area = waiting_clear.area;
  int visible = area.offset.y + (int64_t)area.extent.height == VISIBLE_HEIGHT * EFB_SCALE;
  VkRenderPassBeginInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = render_passes[waiting_clear.kind],
                                .framebuffer = framebuffer_for(visible, depthless), .renderArea = area,
                                .clearValueCount = 2, .pClearValues = waiting_clear.values};
  count_begin();
  vkCmdBeginRenderPass(vk.frame->draw, &info, VK_SUBPASS_CONTENTS_INLINE);
  pass_began_as = 16 | waiting_clear.kind | (depthless ? 64 : 0);
  pass_depthless = depthless;
  waiting_clear.kind = 0;
  pass_area = area;
  pass_open = 1;
  gx_stats.passes++;
}

static void end_pass(void) {
  flush_run();
  closeup_pause();
  if (!pass_open && waiting_clear.kind) start_pass_with_clear();
  if (!pass_open) return;
  vkCmdEndRenderPass(vk.frame->draw);
  count_end("pass", (int)pass_area.extent.width, (int)pass_area.extent.height);
  pass_open = 0;
  if (!in_strip) {
    depth_use.last_in_frame = depth_use.number;
    depth_use.number++;
    // What's learned is by a pass's place in the frame, so the frames must have one shape.
    depth_use.shape = depth_use.shape * 31 + pass_area.extent.width * 7 + pass_area.extent.height + pass_area.offset.y * 3;
  }
  char name[24];
  snprintf(name, sizeof name, "pass (began %d)", pass_began_as);
  mark(name, (int)pass_area.extent.width, (int)pass_area.extent.height);
}

static int rectangle_holds(const VkRect2D *outer, const VkRect2D *inner) {
  return inner->offset.x >= outer->offset.x && inner->offset.y >= outer->offset.y
      && inner->offset.x + (int64_t)inner->extent.width <= outer->offset.x + (int64_t)outer->extent.width
      && inner->offset.y + (int64_t)inner->extent.height <= outer->offset.y + (int64_t)outer->extent.height;
}

static VkRect2D rectangle_union(const VkRect2D *a, const VkRect2D *b) {
  int32_t left = a->offset.x < b->offset.x ? a->offset.x : b->offset.x, top = a->offset.y < b->offset.y ? a->offset.y : b->offset.y;
  int32_t right_a = a->offset.x + (int32_t)a->extent.width, right_b = b->offset.x + (int32_t)b->extent.width;
  int32_t bottom_a = a->offset.y + (int32_t)a->extent.height, bottom_b = b->offset.y + (int32_t)b->extent.height;
  int32_t right = right_a > right_b ? right_a : right_b, bottom = bottom_a > bottom_b ? bottom_a : bottom_b;
  return (VkRect2D){{left, top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
}

// A tile-based chip loads and stores everything in a pass's area, so a pass covers only
// what it draws. It starts with the first draw's rectangle, and a later draw outside
// that reopens it wider, which keeps every pixel but costs one more pass.
static void begin_pass(const VkRect2D *area) {
  closeup_pause();
  if (pass_open && rectangle_holds(&pass_area, area)) return;
  // Work below the picture can't touch a clear waiting in it, which can go on waiting.
  int apart = area->offset.y >= (int64_t)waiting_clear.area.offset.y + waiting_clear.area.extent.height;
  if (!pass_open && waiting_clear.kind && !apart) {
    int fits = rectangle_holds(&waiting_clear.area, area);
    start_pass_with_clear();
    if (fits) return;
  }
  depth_use.read_depth = depth_use.saw_depth_clear = 0;
  VkRect2D wanted = *area;
  if (pass_open) {
    // Below the picture is apart from it, and joining them would reload the whole picture.
    int apart = area->offset.y >= (int64_t)pass_area.offset.y + pass_area.extent.height;
    if (!apart) wanted = rectangle_union(&pass_area, area);
    end_pass();
  }
  // A pass begun by a draw takes what was learned about depth as well as one begun by a clear.
  pass_opening(0, &wanted);
  int depthless = depthless_pass_wanted(), learned = depthless ? CLEARS_DEPTH | DROPS_DEPTH : pass_kind_learned();
  // Whatever the picture held here is about to be drawn over, so it needn't be loaded.
  if (next_work_covers && !side.on) learned |= CLEARS_COLOR;
  VkClearValue values[2] = {{.color = {{0, 0, 0, 0}}}, {.depthStencil = {depthless ? 1.0f : depth_use.clear_depth, 0}}};
  VkRenderPassBeginInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = render_passes[learned], .framebuffer = framebuffer_for(0, depthless),
                                .renderArea = wanted, .clearValueCount = 2, .pClearValues = values};
  count_begin();
  vkCmdBeginRenderPass(vk.frame->draw, &info, VK_SUBPASS_CONTENTS_INLINE);
  pass_began_as = learned | (depthless ? 64 : 0);
  pass_depthless = depthless;
  pass_open = 1;
  pass_area = wanted;
  gx_stats.passes++;
}

// Sends the pass so far to the card without waiting, and goes on in the next set of
// commands. Galaxy 2 peeks at the picture as each frame ends, which waits for the card,
// and the card started only when the frame was shown: about 26 ms of its drawing came
// after about 25 ms of the game making the frame, with the card idle half the time.
// Sent in parts as the game makes them, most of the drawing is done by then. The pass
// goes on as the same one: what was learned about it holds, and its next part loads and
// keeps both color and depth. A part costs the tile-based Pi a store and a load of the
// picture, so parts are large. WII_RECOMP_KICK_DRAWS sets their draws; 0 never splits.
enum { KICK_DRAWS = 6000 };
static int kick_draws = -1;
static int kick_due(const VkRect2D *area) {
  if (kick_draws < 0) kick_draws = getenv("WII_RECOMP_KICK_DRAWS") ? atoi(getenv("WII_RECOMP_KICK_DRAWS")) : KICK_DRAWS;
  return kick_draws > 0 && draws_since_submit >= (unsigned)kick_draws && pass_open && rectangle_holds(&pass_area, area) && !in_strip
         && empty_layer.step == LAYER_IDLE && !(pass_began_as & DROPS_DEPTH);
}

// Sends what's recorded so far without waiting and goes on in the next set, during a
// draw of `count` vertices already reserved.
static void send_during_draw(int count) {
  Frame *frame = vk.frame;
  vk_frame_submit(frame, VK_NULL_HANDLE, VK_NULL_HANDLE);
  begin_batch(&vk.frames[(frame - vk.frames + 1) % FRAMES_IN_FLIGHT]);
  // The draw's vertices went to the last set's memory, which it doesn't share.
  VkDeviceSize bytes = (VkDeviceSize)count * reserved_stride, at = take_room(&vk.frame->vertices, bytes, reserved_stride);
  memcpy(vk.frame->vertices.mapped + at, frame->vertices.mapped + reserved_at, bytes);
  reserved_at = at;
  reserved_restarts = restarts;
}

static void kick(int count) {
  flush_run();
  vkCmdEndRenderPass(vk.frame->draw);
  count_end("part of a pass", (int)pass_area.extent.width, (int)pass_area.extent.height);
  send_during_draw(count);
  VkClearValue values[2] = {{.color = {{0, 0, 0, 0}}}, {.depthStencil = {1.0f, 0}}};
  VkRenderPassBeginInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = render_passes[0], .framebuffer = framebuffer_for(0, pass_depthless),
                                .renderArea = pass_area, .clearValueCount = 2, .pClearValues = values};
  count_begin();
  vkCmdBeginRenderPass(vk.frame->draw, &info, VK_SUBPASS_CONTENTS_INLINE);
  pass_open = 1;
}

// Sends what's recorded so far and waits for all of it, for when a frame's memory runs out.
static void record_reads(void);
static void finish_commands(void) {
  flush_run();  // Strips gathered so far go first.
  gx_stats.drains++;
  record_reads();
  give_up_layer();
  leave_strip();
  Frame *frame = vk.frame;
  end_pass();
  vk_frame_submit(frame, VK_NULL_HANDLE, VK_NULL_HANDLE);
  // The same picture goes on, so what's learned about its passes, by their place in it, holds.
  begin_batch(frame);
}

static void write_shape_indices(void) {
  shape_indices = vk_create_ring(INDEX_COUNT * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
  uint16_t *indices = (uint16_t *)shape_indices.mapped;
  static const int corners[INDICES_PER_QUAD] = {0, 1, 2, 0, 2, 3};
  for (int quad = 0; quad < QUADS; quad++) {
    for (int i = 0; i < INDICES_PER_QUAD; i++) indices[FIRST_QUAD_INDEX + quad * INDICES_PER_QUAD + i] = (uint16_t)(quad * VERTICES_PER_QUAD + corners[i]);
  }
  for (int i = 0; i + 2 < MAX_VERTICES; i++) {
    uint16_t *strip = &indices[FIRST_STRIP_INDEX + i * INDICES_PER_TRIANGLE], *fan = &indices[FIRST_FAN_INDEX + i * INDICES_PER_TRIANGLE];
    // Every other triangle of a strip turns the other way, so swap two corners to keep its face.
    strip[0] = (uint16_t)(i + (i & 1)); strip[1] = (uint16_t)(i + 1 - (i & 1)); strip[2] = (uint16_t)(i + 2);
    fan[0] = 0; fan[1] = (uint16_t)(i + 1); fan[2] = (uint16_t)(i + 2);
  }
}

static void start(const GxAttribute *attributes, int attribute_count, size_t bytes) {
  (void)bytes;  // Each program packs its own (vk_shader_packing).
  viewport_wanted = (VkViewport){0, EFB_PIXEL_HEIGHT, EFB_PIXEL_WIDTH, -(float)EFB_PIXEL_HEIGHT, 0, 1};
  vk_create_device();
  vk.samples = samples_allowed();
  vk.samples_alpha = vk.samples > 1 && gx_samples_alpha;
  create_render_pass();
  vk_pipelines_start(attributes, attribute_count, bytes);
  vk_create_frames();
  create_efb();
  if (vk.surface) vk_create_swapchain();
  vk_window_start(EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT);
  write_shape_indices();
  begin_frame(&vk.frames[0]);
  blank_efb(vk.frame->draw);
  clear_shader = vk_shader_link(vk_stage_compile(GX_STAGE_VERTEX, clear_vertex_source), vk_stage_compile(GX_STAGE_FRAGMENT, clear_fragment_source));
  if (vk.bounding_box) {
    box.ring = vk_create_ring(4 * sizeof(int32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    VkDescriptorSetAllocateInfo allocate = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = vk.descriptor_pool,
                                            .descriptorSetCount = 1, .pSetLayouts = &vk.set_layouts[SET_BOUNDING_BOX]};
    vk_check(vkAllocateDescriptorSets(vk.device, &allocate, &box.set), "allocating a descriptor set");
    VkDescriptorBufferInfo buffer = {box.ring.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = box.set, .dstBinding = 0, .descriptorCount = 1,
                                  .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &buffer};
    vkUpdateDescriptorSets(vk.device, 1, &write, 0, 0);
  }
  static const uint8_t black[BYTES_PER_PIXEL] = {0, 0, 0, 255};  // What OpenGL samples from an empty texture.
  blank_texture = texture_create();
  upload_pixels(blank_texture, 1, 1, 1, black);
}

static void shader_use(GxShader shader) { shader_in_use = shader; }

static void constants_send(int block, const void *data, size_t bytes) {
  if (bytes > GX_CONSTANT_BYTES) { fprintf(stderr, "stop: vulkan: constant block too large\n"); exit(10); }
  if (block_bytes[block] == bytes && !memcmp(blocks[block], data, bytes)) return;
  memcpy(blocks[block], data, bytes);
  block_bytes[block] = (uint32_t)bytes;
  blocks_waiting |= 1u << block;
}

static void render_state(const GxRenderState *state) { state_in_use = *state; }

// Keeps shaders in OpenGL's clip space, where up is positive. Depth runs 0 to 1, as
// the shaders' GX_DEPTH sees to.
static GxViewport viewport_given;
static GxRectangle scissor_given;
static int viewport_known, scissor_known;

static void viewport(const GxViewport *v) {
  viewport_given = *v, viewport_known = 1;
  float width = v->width * EFB_SCALE, height = v->height * EFB_SCALE;
  if (width <= 0 || height <= 0) return;
  viewport_wanted = (VkViewport){v->x * EFB_SCALE, (v->y + v->height) * EFB_SCALE, width, -height, v->depth_near, v->depth_far};
}

// The game's rectangles can go past the picture, which Vulkan refuses.
static VkRect2D clip_to_efb(const GxRectangle *area) {
  int left = area->x * EFB_SCALE, top = area->y * EFB_SCALE;
  int right = (area->x + area->width) * EFB_SCALE, bottom = (area->y + area->height) * EFB_SCALE;
  if (left < 0) left = 0;
  if (top < 0) top = 0;
  if (right < 0) right = 0;
  if (bottom < 0) bottom = 0;
  if (right > EFB_PIXEL_WIDTH) right = EFB_PIXEL_WIDTH;
  if (bottom > EFB_PIXEL_HEIGHT) bottom = EFB_PIXEL_HEIGHT;
  if (left > right) left = right;  // A rectangle wholly past the picture ends up empty at its edge, not outside it.
  if (top > bottom) top = bottom;
  return (VkRect2D){{left, top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
}

static void scissor(const GxRectangle *area) { scissor_given = *area, scissor_known = 1; scissor_wanted = clip_to_efb(area); }

// The game often leaves the scissor wide and narrows only the viewport, and nothing
// lands outside either. Scissoring to this keeps every draw inside its pass's area.
static VkRect2D drawn_area(void) {
  int32_t left = (int32_t)viewport_wanted.x, right = (int32_t)ceilf(viewport_wanted.x + viewport_wanted.width);
  int32_t bottom = (int32_t)ceilf(viewport_wanted.y), top = (int32_t)(viewport_wanted.y + viewport_wanted.height);
  int32_t scissor_right = scissor_wanted.offset.x + (int32_t)scissor_wanted.extent.width;
  int32_t scissor_bottom = scissor_wanted.offset.y + (int32_t)scissor_wanted.extent.height;
  if (left < scissor_wanted.offset.x) left = scissor_wanted.offset.x;
  if (top < scissor_wanted.offset.y) top = scissor_wanted.offset.y;
  if (right > scissor_right) right = scissor_right;
  if (bottom > scissor_bottom) bottom = scissor_bottom;
  if (gx_bounds_known) {
    const int MARGIN = 2 * EFB_SCALE;
    float x = viewport_wanted.x, y = viewport_wanted.y, w = viewport_wanted.width / 2, h = viewport_wanted.height / 2;
    float x0 = x + (gx_bounds[0] + 1) * w, x1 = x + (gx_bounds[2] + 1) * w;
    float y0 = y + (gx_bounds[1] + 1) * h, y1 = y + (gx_bounds[3] + 1) * h;
    if (y0 > y1) { float swap = y0; y0 = y1; y1 = swap; }
    if (x0 > left - MARGIN) left = (int32_t)x0 - MARGIN > left ? (int32_t)x0 - MARGIN : left;
    if (y0 > top - MARGIN) top = (int32_t)y0 - MARGIN > top ? (int32_t)y0 - MARGIN : top;
    if (x1 < right + MARGIN) right = (int32_t)ceilf(x1) + MARGIN < right ? (int32_t)ceilf(x1) + MARGIN : right;
    if (y1 < bottom + MARGIN) bottom = (int32_t)ceilf(y1) + MARGIN < bottom ? (int32_t)ceilf(y1) + MARGIN : bottom;
  }
  if (right <= left || bottom <= top) return scissor_wanted;
  return (VkRect2D){{left, top}, {(uint32_t)(right - left), (uint32_t)(bottom - top)}};
}

static uint32_t level_side(uint32_t size, uint32_t level) { return size >> level ? size >> level : 1; }

static void upload_pixels(GxTexture *texture, uint32_t width, uint32_t height, uint32_t levels, const uint8_t *rgba) {
  flush_run();  // Strips gathered so far go first.
  VkDeviceSize bytes = 0;
  for (uint32_t level = 0; level < levels; level++) bytes += (VkDeviceSize)level_side(width, level) * level_side(height, level) * BYTES_PER_PIXEL;
  VkDeviceSize at = take_room(&vk.frame->staging, bytes, BYTES_PER_PIXEL);
  if (at == (VkDeviceSize)-1) {
    finish_commands();
    at = take_room(&vk.frame->staging, bytes, BYTES_PER_PIXEL);
    if (at == (VkDeviceSize)-1) { fprintf(stderr, "stop: vulkan: texture larger than the staging memory\n"); exit(10); }
  }
  memcpy(vk.frame->staging.mapped + at, rgba, bytes);

  // Always a new image: draws already recorded this frame run after the upload
  // commands, and must still see the old picture, as may a frame on the card.
  if (texture->image) vk_retire(texture->image, texture->view, texture->memory);
  retire_attachment(texture);
  texture->flat_view = VK_NULL_HANDLE;
  vk_create_texture_image(COLOR_FORMAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, width, height, levels, &texture->image, &texture->memory);
  VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  texture->view = vk_create_view(texture->image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, levels, plain);
  texture->width = (int)width;
  texture->height = (int)height;
  texture->levels = 1;  // The game's own levels are its own to choose from.
  texture->written = 1;

  if (in_strip) end_pass();
  VkCommandBuffer commands = vk_upload_commands();
  barrier(commands, texture->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  for (uint32_t level = 0; level < levels; level++) {
    uint32_t level_width = level_side(width, level), level_height = level_side(height, level);
    VkBufferImageCopy region = {.bufferOffset = at, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1}, .imageExtent = {level_width, level_height, 1}};
    vkCmdCopyBufferToImage(commands, vk.frame->staging.buffer, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    at += (VkDeviceSize)level_width * level_height * BYTES_PER_PIXEL;
  }
  barrier(commands, texture->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
}

static void texture_bind(int map, GxTexture *texture, const GxSampling *sampling) {
  bindings[map].texture = texture;
  bindings[map].sampling = *sampling;
}

// Bindings are looked at only now, so a texture's newest view is the one used.
static void bind_maps(VkCommandBuffer commands) {
  VkDescriptorImageInfo maps[MAX_TEXTURE_MAPS];
  memset(maps, 0, sizeof maps);
  for (int map = 0; map < MAX_TEXTURE_MAPS; map++) {
    const GxTexture *texture = bindings[map].texture && (bindings[map].texture->written || bindings[map].texture->flat_view) ? bindings[map].texture : blank_texture;
    // Most draws sample as the last did, so each map keeps the sampler it last found.
    static struct { GxSampling sampling; int depth; VkSampler sampler; } found[MAX_TEXTURE_MAPS];
    int depth = texture->flat_view ? texture->flat.depth : texture->depth;
    GxSampling sampling = bindings[map].sampling;
    if (texture->levels > 1 && !texture->flat_view) {  // Drawn small, a fine picture is read from a smaller version, or it would shimmer.
      sampling.mip_mode = GX_MIP_LINEAR, sampling.min_level = 0, sampling.max_level = 255;
      sampling.magnify_linear = sampling.minify_linear = 1;
      if (texture->levels_owed) sampling.mip_mode = GX_MIP_NONE;  // Read at its own size, which needs no other.
    }
    if (!found[map].sampler || found[map].depth != depth || memcmp(&found[map].sampling, &sampling, sizeof found[map].sampling)) {
      found[map].sampler = vk_sampler_find(&sampling, depth);
      found[map].sampling = sampling, found[map].depth = depth;
    }
    maps[map].sampler = found[map].sampler;
    maps[map].imageView = texture->flat_view ? texture->flat_view : texture->view;
    maps[map].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  if (!memcmp(maps, maps_set, sizeof maps)) return;
  flush_run();
  VkWriteDescriptorSet writes[MAX_TEXTURE_MAPS];
  for (uint32_t map = 0; map < MAX_TEXTURE_MAPS; map++) {
    writes[map] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = map, .descriptorCount = 1,
                                         .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &maps[map]};
  }
  if (vk.push_descriptors) {
    vk.push_descriptors(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, SET_TEXTURES, MAX_TEXTURE_MAPS, writes);
  } else {
    VkDescriptorSet set = vk_texture_set(vk.frame);
    for (uint32_t map = 0; map < MAX_TEXTURE_MAPS; map++) writes[map].dstSet = set;
    vkUpdateDescriptorSets(vk.device, MAX_TEXTURE_MAPS, writes, 0, 0);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, SET_TEXTURES, 1, &set, 0, 0);
  }
  memcpy(maps_set, maps, sizeof maps);
}

// Places waiting constant blocks in this frame's memory. Says if there wasn't room.
static int place_constants(VkCommandBuffer commands) {
  Ring *ring = &vk.frame->constants;
  VkDeviceSize alignment = vk.limits.minUniformBufferOffsetAlignment;
  if (!blocks_waiting) return 1;
  flush_run();
  for (int i = 0; i < GX_CONSTANT_BLOCKS; i++) {
    if (!(blocks_waiting & (1u << i))) continue;
    VkDeviceSize at = vk_ring_take(ring, GX_CONSTANT_BYTES, alignment);
    if (at == (VkDeviceSize)-1) {
      if (!vk_ring_grow(ring, GX_CONSTANT_BYTES)) return 0;
      for (int b = 0; b < GX_CONSTANT_BLOCKS; b++) if (block_bytes[b]) blocks_waiting |= 1u << b;
      i = -1;  // All of them again, as the blocks are read from one buffer.
      continue;
    }
    // Only what was sent is copied, and later blocks may overlap the rest of this range.
    ring->used = at + block_bytes[i];
    memcpy(ring->mapped + at, blocks[i], block_bytes[i]);
    block_offsets[i] = (uint32_t)at;
    blocks_waiting &= ~(1u << i);
  }
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, SET_CONSTANTS, 1, &vk.frame->constant_set,
                          GX_CONSTANT_BLOCKS, block_offsets);
  return 1;
}

static void set_pipelines(VkCommandBuffer commands, VkPipeline before, VkPipeline pipeline) {
  if (pipeline == pipeline_set && before == pipeline_before) return;
  flush_run();
  if (pipeline != pipeline_set) vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
  pipeline_set = pipeline;
  pipeline_before = before;
}
static void set_pipeline(VkCommandBuffer commands, VkPipeline pipeline) { set_pipelines(commands, VK_NULL_HANDLE, pipeline); }
static void set_draw_pipeline(VkCommandBuffer commands, int shadow) {
  enum { CONSTANT_ALPHA = 0x42 };
  GxRenderState parts[2];
  const int count = vk_state_parts(&state_in_use, gx.bp[CONSTANT_ALPHA] & 255, parts);
  VkPipeline before = count > 1 ? vk_pipeline_find(shader_in_use, &parts[0], shadow) : VK_NULL_HANDLE;
  set_pipelines(commands, before, vk_pipeline_find(shader_in_use, &parts[count - 1], shadow));
}

static void set_viewport_and_scissor(VkCommandBuffer commands, const VkViewport *viewport_now, const VkRect2D *scissor_now) {
  if (memcmp(viewport_now, &viewport_set, sizeof viewport_set)) {
    flush_run();
    vkCmdSetViewport(commands, 0, 1, viewport_now);
    viewport_set = *viewport_now;
  }
  if (memcmp(scissor_now, &scissor_set, sizeof scissor_set)) {
    flush_run();
    vkCmdSetScissor(commands, 0, 1, scissor_now);
    scissor_set = *scissor_now;
  }
}

// Copies of a known size become a few wide loads and stores, where a call per run cost more.
static inline void copy_words(uint32_t *to, const uint32_t *from, unsigned words) {
  switch (words) {
#define WORDS(n) case n: memcpy(to, from, n * 4); break;
    WORDS(1) WORDS(2) WORDS(3) WORDS(4) WORDS(5) WORDS(6) WORDS(7) WORDS(8) WORDS(9) WORDS(10) WORDS(11) WORDS(12)
    WORDS(13) WORDS(14) WORDS(15) WORDS(16) WORDS(17) WORDS(18) WORDS(19) WORDS(20)
#undef WORDS
    default: memcpy(to, from, words * 4);
  }
}

// Only what the shader reads goes to the card, packed (vk_shader_packing): about a third of
// a whole Vertex, in memory the processor writes to without caching.
static void vertices_send(const void *vertices, int count) {
  static GxShader packed_for;
  static const VkVertexPacking *packing;
  if (packed_for != shader_in_use || !packing) packing = vk_shader_packing(shader_in_use), packed_for = shader_in_use;
  uint32_t stride = packing->stride ? packing->stride : 4;
  VkDeviceSize bytes = (VkDeviceSize)count * stride;
  reserved_at = take_room(&vk.frame->vertices, bytes, stride);
  if (reserved_at == (VkDeviceSize)-1) {
    finish_commands();
    reserved_at = take_room(&vk.frame->vertices, bytes, stride);
  }
  reserved_restarts = restarts;
  reserved_stride = stride;
  uint32_t *to = (uint32_t *)(vk.frame->vertices.mapped + reserved_at);
  const uint32_t *from = vertices;
  _Static_assert(sizeof(Vertex) % 4 == 0, "a Vertex is whole words");
  for (int n = 0; n < count; n++, from += sizeof(Vertex) / 4) {
    for (uint32_t r = 0; r < packing->run_count; r++) {
      const VkVertexRun *run = &packing->runs[r];
      copy_words(to, from + run->from, run->words);
      to += run->words;
    }
  }
}

static void early_depth_changed(void);

// Whether a draw opening a pass replaces every pixel of the pass's area: a rectangle as
// large, writing color and any alpha that is kept, with nothing blended, culled or thrown
// away by a test. Effect passes are made of these, each drawing a picture made before over
// the whole of a smaller one, with the scissor drawing the pass's edges. Facing is as the
// pipeline sees it: counterclockwise with y up is the front.
static int draw_covers_pass(int primitive, int count, const VkRect2D *area) {
  extern TevKey gx_last_tev;
  if ((primitive != PRIM_QUADS && primitive != PRIM_QUADS2) || count != 4 || state_in_use.blend_on || state_in_use.cull == GX_CULL_ALL) return 0;
  if (!state_in_use.color_write || (!state_in_use.alpha_write && gx_target_has_alpha())) return 0;
  if (state_in_use.depth_test_on && state_in_use.depth_test != GX_TEST_ALWAYS) return 0;
  if (gx_last_tev.alpha_test || gx_expanding) return 0;
  float x[4], y[4], px[4], py[4], left = 1e9f, right = -1e9f, top = 1e9f, bottom = -1e9f;
  for (int i = 0; i < 4; i++) {
    if (!gx_transform_screen(&gx_reserved[i], &x[i], &y[i])) return 0;
    px[i] = viewport_wanted.x + (x[i] + 1) / 2 * viewport_wanted.width;
    py[i] = viewport_wanted.y + (y[i] + 1) / 2 * viewport_wanted.height;
    left = fminf(left, px[i]), right = fmaxf(right, px[i]), top = fminf(top, py[i]), bottom = fmaxf(bottom, py[i]);
  }
  // A rectangle: each corner on its bounds, all four of them.
  int corners = 0;
  const float near = 0.01f;
  for (int i = 0; i < 4; i++) {
    int at_left = fabsf(px[i] - left) < near, at_right = fabsf(px[i] - right) < near;
    int at_top = fabsf(py[i] - top) < near, at_bottom = fabsf(py[i] - bottom) < near;
    if (at_left == at_right || at_top == at_bottom) return 0;
    corners |= 1 << (at_right + 2 * at_bottom);
  }
  if (corners != 15) return 0;
  if (left > area->offset.x + near || top > area->offset.y + near) return 0;
  if (right < area->offset.x + (float)area->extent.width - near || bottom < area->offset.y + (float)area->extent.height - near) return 0;
  // A quad's two triangles are 0 1 2 and 0 2 3; on the corners both face the same way, or neither covers.
  float first = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
  float second = (x[2] - x[0]) * (y[3] - y[0]) - (x[3] - x[0]) * (y[2] - y[0]);
  if ((first > 0) != (second > 0) || first == 0 || second == 0) return 0;
  int front = first > 0;
  return !((state_in_use.cull == GX_CULL_FRONT && front) || (state_in_use.cull == GX_CULL_BACK && !front));
}

// A page that covers the whole picture makes all drawing before it wasted, however much
// there was. The commands recorded so far haven't run, so they can simply be thrown away.
// If the page never comes, nothing was lost. It's known from the frame before, because
// a page is often two bands, and the first must survive when the rest arrive.

static int cover_band(int count, float box[4]) {
  if (count > 4 || !state_in_use.color_write || state_in_use.depth_test_on) return 0;
  int plain = state_in_use.blend_source == GX_FACTOR_SOURCE_ALPHA && state_in_use.blend_target == GX_FACTOR_INVERSE_SOURCE_ALPHA;
  int second = state_in_use.blend_source == GX_FACTOR_SOURCE1_ALPHA && state_in_use.blend_target == GX_FACTOR_INVERSE_SOURCE1_ALPHA;
  if (state_in_use.blend_on && !plain && !second) return 0;
  if (viewport_wanted.width < EFB_WIDTH * EFB_SCALE || -viewport_wanted.height < VISIBLE_HEIGHT * EFB_SCALE) return 0;
  if (viewport_wanted.x != 0 || scissor_wanted.extent.width < (uint32_t)(EFB_WIDTH * EFB_SCALE)) return 0;
  if (!gx_transform_bounds(gx_reserved, count, box) || box[0] > -1 || box[2] < 1) return 0;
  return gx_output_is_opaque();
}

static void drop_recorded_commands(void) {
  Frame *frame = vk.frame;
  vk_check(vkResetCommandBuffer(frame->draw, 0), "resetting commands");
  VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  vk_check(vkBeginCommandBuffer(frame->draw, &begin), "starting commands");
  pass_open = 0;
  depth_use.number = 0;
  forget_set_state();
  // The page covers everything, so the old picture needn't be loaded.
  waiting_clear.kind = CLEARS_COLOR | CLEARS_DEPTH;
  waiting_clear.area = (VkRect2D){{0, 0}, {(uint32_t)(EFB_WIDTH * EFB_SCALE), (uint32_t)(VISIBLE_HEIGHT * EFB_SCALE)}};
  memset(waiting_clear.values, 0, sizeof waiting_clear.values);
  waiting_clear.values[1].depthStencil.depth = 0;  // What fell behind the page stays behind it.
  flat_depth.known = 0;
  if (capturing) { vkCmdResetQueryPool(vk.frame->draw, mark_pool, 0, MARKS); marks = 0; mark_draws = recorded_draws; mark("start", 0, 0); }
}

// Games copy the picture out, clear, and draw the copy straight back, ready for effects.
// Drawing it back gives what the picture already held, so the clear and draw can go.
// Every corner must map onto itself, in white, from the newest copy of the whole picture.
static struct { GxTexture *texture; uint32_t frame; } newest_copy;

// Whether the color stages hand on the first texture exactly, color and alpha alike: one
// plain stage times a white vertex, with nothing after it that changes a pixel, and no
// fog unless it's proven to add nothing. The channels are those the copy is made with,
// which a copy still waiting to be made doesn't hold yet.
static int passes_texture_through(const TevKey *key, const GxChannels *c) {
  enum { SWAP_IDENTITY = 0 | 1 << 2 | 2 << 4 | 3 << 6 };
  const TevStage *s = &key->stage[0];
  if (key->stages != 1 || key->alpha_test || key->early_depth || key->constant_alpha || key->logic_help || key->wrap_output || key->bump_alpha) return 0;
  if ((key->fog_type && !key->fog_none) || key->depth_mode || key->no_coordinates || (key->projected & 1)) return 0;
  if (s->color_in[0] != 15 || s->color_in[1] != 8 || s->color_in[2] != 10 || s->color_in[3] != 15) return 0;
  if (s->alpha_in[0] != 7 || s->alpha_in[1] != 4 || s->alpha_in[2] != 5 || s->alpha_in[3] != 7) return 0;
  if (s->color_bias || s->color_subtract || s->color_scale || s->color_target) return 0;
  if (s->alpha_bias || s->alpha_subtract || s->alpha_scale || s->alpha_target || s->map != 0 || s->coordinate != 0) return 0;
  if (s->indirect || !s->texture_on || s->texture_swap != SWAP_IDENTITY || key->diagonal_maps) return 0;
  // The raster must be the vertex color itself, unlit, for the white check to mean white.
  if (!s->reads_raster || s->raster != 0 || s->raster_swap != SWAP_IDENTITY || !gx_light_plain(0)) return 0;
  return c->red == GX_CHANNEL_RED && c->green == GX_CHANNEL_GREEN && c->blue == GX_CHANNEL_BLUE && c->alpha == GX_CHANNEL_ALPHA;
}

// Whether four vertices are the whole picture's corners, each reading the texture where it
// lands, in a viewport that is the whole picture: a copy drawn back where it came from.
static int draws_copy_where_it_was(int count) {
  if (count != 4 || viewport_wanted.x != 0 || viewport_wanted.width != EFB_WIDTH * EFB_SCALE || -viewport_wanted.height != VISIBLE_HEIGHT * EFB_SCALE) return 0;
  if (scissor_wanted.offset.x || scissor_wanted.offset.y || scissor_wanted.extent.width < (uint32_t)(EFB_WIDTH * EFB_SCALE)
      || scissor_wanted.extent.height < (uint32_t)(VISIBLE_HEIGHT * EFB_SCALE)) return 0;
  int corners = 0;
  for (int i = 0; i < 4; i++) {
    const Vertex *v = &gx_reserved[i];
    float x, y;
    if (!gx_transform_screen(v, &x, &y)) return 0;
    for (int channel = 0; channel < 4; channel++) if (v->color[0][channel] != 1) return 0;
    if (fabsf((x + 1) / 2 - v->uv[0][0]) > 0.0005f || fabsf((1 - y) / 2 - v->uv[0][1]) > 0.0005f) return 0;
    if (fabsf(fabsf(x) - 1) > 0.0001f || fabsf(fabsf(y) - 1) > 0.0001f) return 0;
    corners |= 1 << ((x > 0) + 2 * (y > 0));
  }
  return corners == 15;
}

static int redraws_newest_copy(int count) {
  if (gx_between_replaying) return 0;
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_KEEP_COPY_BACK") != 0;
  extern TevKey gx_last_tev;
  const TevKey *key = &gx_last_tev;
  if (off || in_strip || count != 4 || newest_copy.frame != frame_serial || bindings[0].texture != newest_copy.texture) return 0;
  if (!(waiting_clear.kind & CLEARS_COLOR) || pass_open || state_in_use.blend_on || !state_in_use.color_write || !state_in_use.alpha_write) return 0;
  if (state_in_use.depth_write || state_in_use.depth_test_on || !passes_texture_through(key, &newest_copy.texture->channels)) return 0;
  return draws_copy_where_it_was(count);
}

static void watch_for_cover(int count) {
  if (gx_between_replaying) return;
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_COVER") == 0;  // Proven on one screen so far, so asked for.
  if (off || in_strip) return;
  float box[4];
  if (!cover_band(count, box)) { cover.bands = 0; return; }
  if (cover.first_shader == shader_in_use && !cover.recorded_anything_lasting && !memcmp(box, cover.first_box, sizeof box)) drop_recorded_commands();
  if (cover.bands && box[3] >= cover.bottom - 0.001f && box[1] <= cover.bottom + 0.001f) {
    cover.bottom = box[1] < cover.bottom ? box[1] : cover.bottom;
    cover.top = box[3] > cover.top ? box[3] : cover.top;
  } else if (cover.bands && box[1] <= cover.top + 0.001f && box[3] >= cover.top - 0.001f) {
    cover.bottom = box[1] < cover.bottom ? box[1] : cover.bottom;
    cover.top = box[3] > cover.top ? box[3] : cover.top;
  } else {
    cover.bands = 0;
  }
  if (!cover.bands) {
    cover.bands = 1;
    cover.bottom = box[1];
    cover.top = box[3];
    cover.candidate_shader = shader_in_use;
    memcpy(cover.candidate_box, box, sizeof box);
  }
  if (cover.bottom <= -1 && cover.top >= 1) {
    cover.next_shader = cover.candidate_shader;
    memcpy(cover.next_box, cover.candidate_box, sizeof cover.next_box);
  }
}

// Only the maps this draw reads: the others still hold whatever earlier draws bound.
static int reads_this_frames_copy(void) {
  extern unsigned gx_used_maps;
  for (int map = 0; map < MAX_TEXTURE_MAPS; map++) {
    if ((gx_used_maps & (1u << map)) && bindings[map].texture && bindings[map].texture->copied_frame == frame_serial) return 1;
  }
  return 0;
}

// Adds a strip to the run, starting one if it doesn't follow on. 0 where it can't be
// joined, so it's drawn alone as before.
enum { MOST_RUN_VERTICES = 65535 };
static int join_strip(int32_t first, int count) {
  if (count < 3) return 0;
  int joins = run.open && first == run.next && first + count - run.first <= MOST_RUN_VERTICES;
  if (!joins) flush_run();
  uint32_t indices = (uint32_t)(count - 2) * INDICES_PER_TRIANGLE;
  Ring *ring = &vk.frame->indices;
  VkDeviceSize at = take_room(ring, indices * sizeof(uint16_t), sizeof(uint16_t));
  if (at == (VkDeviceSize)-1) {
    flush_run();
    return 0;
  }
  if (joins && at != run.index_at + run.indices * sizeof(uint16_t)) {
    flush_run();
    joins = 0;
  }
  if (!joins) run.open = 1, run.first = first, run.index_at = at, run.indices = 0;
  uint16_t *corners = (uint16_t *)(ring->mapped + at);
  uint16_t base = (uint16_t)(first - run.first);
  for (int i = 0; i + 2 < count; i++) {
    // As the strip's own indices: every other triangle swaps two corners to keep its face.
    *corners++ = (uint16_t)(base + i + (i & 1));
    *corners++ = (uint16_t)(base + i + 1 - (i & 1));
    *corners++ = (uint16_t)(base + i + 2);
  }
  run.indices += indices;
  run.next = first + count;
  return 1;
}

// Mario & Sonic at the Olympic Winter Games draws a slope as 21,000 strips a frame, most of
// four vertices, nearly all with nothing set between them, and on a small processor the
// checks below cost each of them more than its triangles. A strip that follows one that
// went the whole way and joined the run, with nothing handed over since but its vertices
// (gx_draw_unchanged) and nothing recorded since (the run is still open, and everything
// that records sends the run first), would find every check as the last did. So it joins
// the run at once. What a draw does for itself each time is still done: depth's changes
// are counted, and a part of the pass or an early read that has come due is made the usual way.
static int strip_repeats;  // The last draw joined the run, in the picture, with no layer at work and no bounds of its own.

static void record_shape(VkCommandBuffer commands, int primitive, int32_t first, int count);
static int closeup_draw(int primitive, int count);
static int shadow_levels_owed;  // Some shadow's smaller versions aren't made.
static void closeup_settle_levels(int count);

static void draw(int primitive, int count) {
  if (!count) return;
  if (gx_draw_unchanged && strip_repeats && run.open && primitive == PRIM_STRIP && !blocks_waiting && restarts == reserved_restarts
      && !(kick_draws > 0 && draws_since_submit >= (unsigned)kick_draws) && !early_read_due()) {
    if (state_in_use.depth_write) depth_changed(), flat_depth.known = 0, early_depth_changed();
    if (join_strip((int32_t)(reserved_at / reserved_stride), count)) {
      recorded_draws++;
      draws_since_submit++;
      return;
    }
  }
  strip_repeats = 0;
  if (shadow_levels_owed) closeup_settle_levels(count);
  if (closeup_draw(primitive, count)) return;
  if (state_in_use.depth_write) depth_changed();
  {
    // In the strip, a pass should touch only the small pictures being made, and those
    // draws are few and tiny, so it's worth working out exactly where they land.
    gx_bounds_known = !gx_between_replaying && viewport_wanted.y + viewport_wanted.height >= VISIBLE_HEIGHT * EFB_SCALE && count <= 64
                      && gx_transform_bounds(gx_reserved, count, gx_bounds);
    VkRect2D where = drawn_area();
    int strip = !gx_between_replaying && where.offset.y >= VISIBLE_HEIGHT * EFB_SCALE;
    if (strip && reads_this_frames_copy()) {
      static int told;
      if (!told++) fprintf(stderr, "strip: a draw reads this frame's copy, so it stays in order\n");
      strip = 0;
      strip_rest = 120;
    }
    route_work(strip);
  }
  if (state_in_use.depth_write) flat_depth.known = 0;
  if (layer_draw(count)) return;
  { extern unsigned gx_used_maps;
    for (int m = 0; m < MAX_TEXTURE_MAPS; m++) {
      if ((gx_used_maps & (1u << m)) && bindings[m].texture && bindings[m].texture->owed) {
        static int told;
        GxTexture *t = bindings[m].texture;
        static const char *const roles[] = {"", "picture", "layer", "depth"};
        if (!told++) fprintf(stderr, "layer: a skipped %s copy%s%s was read %u frames later by %d vertices with shader %u, so skipping stops\n",
                             roles[t->owed & 3], t->owed & 4 ? " (given up late)" : "", t->owed & 8 ? " (drawn apart)" : "", frame_serial - t->owed_frame, count, shader_in_use);
        empty_layer.off = 1;
      }
    }
  }
  if (redraws_newest_copy(count)) {
    waiting_clear.kind &= ~CLEARS_COLOR;
    newest_copy.frame = 0;
    return;
  }
  if (!in_strip) newest_copy.frame = 0;
  watch_for_cover(count);
  {
    VkRect2D where = drawn_area();
    if (kick_due(&where)) kick(count);  // Before anything of this draw is recorded.
    else if (early_read_due()) make_early_read(count);
  }
  if (!place_constants(vk.frame->draw)) {
    finish_commands();
    place_constants(vk.frame->draw);
  }
  // Starting over since the reservation, for a large texture say, freed its room.
  // The vertices are still there, but must be claimed again before anything lands on them.
  Frame *frame = vk.frame;
  if (restarts != reserved_restarts) {
    VkDeviceSize bytes = (VkDeviceSize)count * reserved_stride, at = take_room(&frame->vertices, bytes, reserved_stride);
    memmove(frame->vertices.mapped + at, frame->vertices.mapped + reserved_at, bytes);
    reserved_at = at;
  }
  VkCommandBuffer commands = frame->draw;
  if (state_in_use.depth_write) early_depth_changed();
  if (!depth_use.frame_began && !in_strip && state_in_use.depth_test_on) {
    depth_use.frame_began = 1;
    memset(depth_use.no_store, 0, sizeof depth_use.no_store);
  }
  if (state_in_use.depth_test_on && !in_strip && !depth_use.saw_depth_clear) {
    depth_use.read_depth = 1;
    if (depth_use.number < MAX_PASSES && depth_use.no_load[depth_use.number]) forget_depth_use();
  }
  VkRect2D area = drawn_area();
  next_work_uses_depth = state_in_use.depth_test_on || state_in_use.depth_write;
  next_work_covers = !gx_between_replaying && !pass_open && draw_covers_pass(primitive, count, &area);
  if (next_work_uses_depth && pass_open && pass_depthless) {
    depth_touched(depth_use.number);  // So next frame's pass here opens with depth, not in two.
    end_pass();
  }
  begin_pass(&area);
  next_work_uses_depth = next_work_covers = 0;
  if (state_in_use.depth_test_on || state_in_use.depth_write) depth_touched(depth_use.number);
  set_draw_pipeline(commands, 0);
  set_viewport_and_scissor(commands, &viewport_wanted, &area);
  bind_maps(commands);
  if (box.set && !box.bound) {
    flush_run();
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, SET_BOUNDING_BOX, 1, &box.set, 0, 0);
    box.bound = 1;
  }
  if (vertex_buffer_bound != frame->vertices.buffer) {
    flush_run();
    VkDeviceSize start_of_buffer = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &frame->vertices.buffer, &start_of_buffer);
    vertex_buffer_bound = frame->vertices.buffer;
  }
  int32_t first = (int32_t)(reserved_at / reserved_stride);
  recorded_draws++;
  draws_since_submit++;
  if (primitive == PRIM_STRIP && join_strip(first, count)) {
    strip_repeats = !in_strip && !gx_bounds_known && empty_layer.step == LAYER_IDLE && viewport_wanted.y + viewport_wanted.height < VISIBLE_HEIGHT * EFB_SCALE;
    return;
  }
  record_shape(commands, primitive, first, count);
}

static void record_shape(VkCommandBuffer commands, int primitive, int32_t first, int count) {
  flush_run();
  if (primitive == PRIM_TRIANGLES) {
    for (int part = begin_parts(commands); part >= 0; part = next_part(commands, part)) vkCmdDraw(commands, (uint32_t)count, 1, (uint32_t)first, 0);
    return;
  }
  if (index_buffer_bound != shape_indices.buffer) {
    vkCmdBindIndexBuffer(commands, shape_indices.buffer, 0, VK_INDEX_TYPE_UINT16);
    index_buffer_bound = shape_indices.buffer;
  }
  for (int part = begin_parts(commands); part >= 0; part = next_part(commands, part)) {
    if (primitive == PRIM_STRIP || primitive == PRIM_FAN) {
      uint32_t triangles = (uint32_t)(count - 2);
      vkCmdDrawIndexed(commands, triangles * INDICES_PER_TRIANGLE, 1, primitive == PRIM_STRIP ? FIRST_STRIP_INDEX : FIRST_FAN_INDEX, first, 0);
    } else {
      vkCmdDrawIndexed(commands, (uint32_t)(count / VERTICES_PER_QUAD) * INDICES_PER_QUAD, 1, FIRST_QUAD_INDEX, first, 0);
    }
  }
}

// Vulkan's own clears ignore the write flags, so this draws over the rectangle instead.
static void clear_now(const GxClear *c) {
  if (!c->color_write && !c->alpha_write && !c->depth_write) return;
  route_work(clip_to_efb(&c->area).offset.y >= VISIBLE_HEIGHT * EFB_SCALE);
  if (c->depth_write) early_depth_changed(), depth_changed();
  if (c->depth_write && !in_strip) {
    depth_touched(depth_use.number);
    VkRect2D wanted = clip_to_efb(&c->area);
    VkRect2D visible = {{0, 0}, {EFB_PIXEL_WIDTH, VISIBLE_HEIGHT * EFB_SCALE}};
    int all = rectangle_holds(&wanted, &visible), n = depth_use.number;
    flat_depth.known = all;
    flat_depth.value = (float)c->depth;
    // The frame opens with a whole clear, so the last pass of the one before kept nothing.
    if (all && !depth_use.frame_began && n == 0) depth_use.no_store[depth_use.last_in_frame] = 1;
    depth_use.frame_began = 1;
    if (pass_open && !depth_use.read_depth && !depth_use.saw_depth_clear && all && n < MAX_PASSES) {
      int learned = depth_use.no_load[n] && depth_use.clear_depth == (float)c->depth;
      depth_use.no_load[n] = 1;
      depth_use.clear_depth = (float)c->depth;
      depth_use.saw_depth_clear = 1;
      if (learned && !c->color_write && !c->alpha_write) return;  // The pass began with it.
    }
  }
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_DRAW_CLEARS") != 0;
  if (!off && !pass_open && c->color_write == c->alpha_write) {
    VkRect2D wanted = clip_to_efb(&c->area);
    int replaces = rectangle_holds(&wanted, &waiting_clear.area) && !(waiting_clear.kind & ~((c->color_write ? CLEARS_COLOR : 0) | (c->depth_write ? CLEARS_DEPTH : 0)));
    if (waiting_clear.kind && replaces) waiting_clear.kind = 0;  // Nothing could have seen it.
    end_pass();  // Any other clear already waiting.
    waiting_clear.kind = (c->color_write ? CLEARS_COLOR : 0) | (c->depth_write ? CLEARS_DEPTH : 0);
    waiting_clear.area = clip_to_efb(&c->area);
    memcpy(waiting_clear.values[0].color.float32, c->color, sizeof c->color);
    waiting_clear.values[1].depthStencil.depth = (float)c->depth;
    return;
  }
  GxRenderState state;
  memset(&state, 0, sizeof state);
  state.color_write = (uint8_t)c->color_write;
  state.alpha_write = (uint8_t)c->alpha_write;
  state.depth_test_on = state.depth_write = (uint8_t)c->depth_write;  // Depth is only written while testing is on.
  state.depth_test = GX_TEST_ALWAYS;
  ClearValues values;
  memcpy(values.color, c->color, sizeof values.color);
  values.depth = (float)c->depth;
  VkCommandBuffer commands = vk.frame->draw;
  VkRect2D area = clip_to_efb(&c->area);
  next_work_uses_depth = c->depth_write;
  if (next_work_uses_depth && pass_open && pass_depthless) {
    depth_touched(depth_use.number);  // So next frame's pass here opens with depth, not in two.
    end_pass();
  }
  begin_pass(&area);
  next_work_uses_depth = 0;
  if (!pass_began_as) pass_began_as = 32 | c->color_write | c->alpha_write << 1 | c->depth_write << 2;  // Drawn as a clear.
  set_pipeline(commands, vk_pipeline_find(clear_shader, &state, 0));
  VkViewport whole = {0, 0, EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT, 0, 1};
  set_viewport_and_scissor(commands, &whole, &area);
  vkCmdPushConstants(commands, vk.pipeline_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof values, &values);
  vkCmdDraw(commands, 3, 1, 0, 0);
  recorded_draws++;
}

// Clips a copy's source to the picture, moving the target's edges to keep the scale.
static void blit_areas(const GxRectangle *from, int width, int height, VkOffset3D source[2], VkOffset3D target[2]) {
  VkRect2D clipped = clip_to_efb(from);
  int full_width = from->width * EFB_SCALE, full_height = from->height * EFB_SCALE;
  int skipped_x = clipped.offset.x - from->x * EFB_SCALE, skipped_y = clipped.offset.y - from->y * EFB_SCALE;
  source[0] = (VkOffset3D){clipped.offset.x, clipped.offset.y, 0};
  source[1] = (VkOffset3D){clipped.offset.x + (int32_t)clipped.extent.width, clipped.offset.y + (int32_t)clipped.extent.height, 1};
  target[0] = (VkOffset3D){skipped_x * width / full_width, skipped_y * height / full_height, 0};
  target[1] = (VkOffset3D){(skipped_x + (int)clipped.extent.width) * width / full_width, (skipped_y + (int)clipped.extent.height) * height / full_height, 1};
}

static VkExtent3D blit_extent(const VkImageBlit *blit) {
  return (VkExtent3D){(uint32_t)(blit->srcOffsets[1].x - blit->srcOffsets[0].x), (uint32_t)(blit->srcOffsets[1].y - blit->srcOffsets[0].y), 1};
}

// A plain copy is much cheaper than a blit on some chips, when nothing needs scaling.
static int same_size(const VkImageBlit *blit) {
  return blit->srcOffsets[1].x - blit->srcOffsets[0].x == blit->dstOffsets[1].x - blit->dstOffsets[0].x
      && blit->srcOffsets[1].y - blit->srcOffsets[0].y == blit->dstOffsets[1].y - blit->dstOffsets[0].y;
}

static VkComponentSwizzle swizzle(uint8_t channel) {
  static const VkComponentSwizzle names[] = {[GX_CHANNEL_RED] = VK_COMPONENT_SWIZZLE_R, [GX_CHANNEL_GREEN] = VK_COMPONENT_SWIZZLE_G, [GX_CHANNEL_BLUE] = VK_COMPONENT_SWIZZLE_B,
                                             [GX_CHANNEL_ALPHA] = VK_COMPONENT_SWIZZLE_A, [GX_CHANNEL_ONE] = VK_COMPONENT_SWIZZLE_ONE};
  return names[channel];
}

// A copy that comes out one value everywhere, as a copy of a clear does, samples the same
// from a 1 by 1 image of that value as from the whole picture, with any coordinates and
// filter. Clearing a whole 1600 by 1140 image costs the Pi about half a millisecond, and
// often means ending the pass around it, so such copies take one of these instead. Each
// value's image is made once, in the commands that run before the frame's own, and kept.
enum { FLAT_IMAGES = 64, FLAT_VIEWS = 8 };
static struct {
  int depth;
  float value[4];
  VkImage image;
  VkDeviceMemory memory;
  int view_count;
  struct { GxChannels channels; VkImageView view; } views[FLAT_VIEWS];
} flat_images[FLAT_IMAGES];
static int flat_count;

static VkImageView flat_image(int depth, const float value[4], GxChannels channels) {
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_NO_FLAT_COPIES") != 0;
  if (off) return VK_NULL_HANDLE;
  int found = -1;
  for (int i = 0; i < flat_count && found < 0; i++) {
    if (flat_images[i].depth == depth && !memcmp(flat_images[i].value, value, sizeof flat_images[i].value)) found = i;
  }
  // A new one needs the commands before the frame's, which the strip below the picture is
  // recorded into, so it waits for a copy outside the strip.
  if (found < 0) {
    if (in_strip || flat_count == FLAT_IMAGES) return VK_NULL_HANDLE;
    found = flat_count++;
    flat_images[found].depth = depth;
    memcpy(flat_images[found].value, value, sizeof flat_images[found].value);
    VkFormat format = depth ? DEPTH_FORMAT : COLOR_FORMAT;
    VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    vk_create_image(format, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 1, 1, &flat_images[found].image, &flat_images[found].memory);
    VkCommandBuffer commands = vk_upload_commands();
    barrier(commands, flat_images[found].image, aspect, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkImageSubresourceRange whole = {aspect, 0, 1, 0, 1};
    if (depth) {
      VkClearDepthStencilValue clear = {value[0], 0};
      vkCmdClearDepthStencilImage(commands, flat_images[found].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &whole);
    } else {
      VkClearColorValue clear;
      memcpy(clear.float32, value, sizeof clear.float32);
      vkCmdClearColorImage(commands, flat_images[found].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &whole);
    }
    barrier(commands, flat_images[found].image, aspect, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  }
  for (int i = 0; i < flat_images[found].view_count; i++) {
    if (!memcmp(&flat_images[found].views[i].channels, &channels, sizeof channels)) return flat_images[found].views[i].view;
  }
  if (flat_images[found].view_count == FLAT_VIEWS) return VK_NULL_HANDLE;
  VkComponentMapping mapping = {swizzle(channels.red), swizzle(channels.green), swizzle(channels.blue), swizzle(channels.alpha)};
  VkImageView view = vk_create_view(flat_images[found].image, depth ? DEPTH_FORMAT : COLOR_FORMAT,
                                    depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 1, mapping);
  flat_images[found].views[flat_images[found].view_count].channels = channels;
  flat_images[found].views[flat_images[found].view_count++].view = view;
  return view;
}

// Says if `to` could take the flat value instead of the whole image.
static int make_flat(GxTexture *to, int depth, int width, int height, GxChannels channels, const float value[4]) {
  VkImageView view = flat_image(depth, value, channels);
  if (!view) return 0;
  to->flat_view = view;
  to->flat.depth = depth;
  to->flat.width = width;
  to->flat.height = height;
  to->flat.channels = channels;
  memcpy(to->flat.value, value, sizeof to->flat.value);
  to->owed = 0;
  return 1;
}

static void prepare_copy(GxTexture *to, int width, int height, VkFormat format, VkImageAspectFlags aspect, GxChannels channels);
static void finish_copy(GxTexture *to, VkImageAspectFlags aspect);

// The whole image after all, for something that reads it as a picture rather than sampling it.
static void materialize(GxTexture *t) {
  if (!t->flat_view) return;
  if (pass_open) end_pass();
  VkImageAspectFlags aspect = t->flat.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  prepare_copy(t, t->flat.width, t->flat.height, t->flat.depth ? DEPTH_FORMAT : COLOR_FORMAT, aspect, t->flat.channels);
  VkImageSubresourceRange whole = {aspect, 0, 1, 0, 1};
  if (t->flat.depth) {
    VkClearDepthStencilValue value = {t->flat.value[0], 0};
    vkCmdClearDepthStencilImage(vk.frame->draw, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &whole);
  } else {
    VkClearColorValue value;
    memcpy(value.float32, t->flat.value, sizeof value.float32);
    vkCmdClearColorImage(vk.frame->draw, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &whole);
  }
  finish_copy(t, aspect);
}

// Gets `to` ready as a copy's target. A new size means a new image; channels are part
// of the view, so new channels mean a new view of the same image.
static void prepare_copy(GxTexture *to, int width, int height, VkFormat format, VkImageAspectFlags aspect, GxChannels channels) {
  to->flat_view = VK_NULL_HANDLE;  // What's copied now replaces it.
  VkComponentMapping mapping = {swizzle(channels.red), swizzle(channels.green), swizzle(channels.blue), swizzle(channels.alpha)};
  if (!to->image || to->width != width || to->height != height || to->levels > 1) {
    to->levels = 1;
    if (to->image) vk_retire(to->image, to->view, to->memory);
    retire_attachment(to);
    // Readable by transfers too, for a copy that lands in memory (read_texture).
    vk_create_image(format, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, (uint32_t)width, (uint32_t)height, 1,
                    &to->image, &to->memory);
    to->view = vk_create_view(to->image, format, aspect, 1, mapping);
    to->width = width;
    to->height = height;
    to->written = 0;
  } else if (memcmp(&to->channels, &channels, sizeof channels)) {
    vk_retire(VK_NULL_HANDLE, to->view, VK_NULL_HANDLE);
    to->view = vk_create_view(to->image, format, aspect, 1, mapping);
  }
  to->channels = channels;
  to->owed = 0;
  to->depth = aspect == VK_IMAGE_ASPECT_DEPTH_BIT;
  VkCommandBuffer commands = vk.frame->draw;
  barrier(commands, to->image, aspect, 0, 1, to->written ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
}

static void finish_copy(GxTexture *to, VkImageAspectFlags aspect) {
  barrier(vk.frame->draw, to->image, aspect, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  to->written = 1;
}

static void shrink(VkCommandBuffer commands, VkImage source, int depth, const VkOffset3D from[2], int width, int height, int smooth);
static VkImage small_image(int depth);
static void copy_depth_early(const GxRectangle *from);
static void copy_color_now(GxTexture *to, const GxRectangle *from, int width, int height, GxChannels channels, int smooth) {
  route_work(from->y >= VISIBLE_HEIGHT);
  if (!in_strip) { to->copied_frame = frame_serial; cover.recorded_anything_lasting = 1; }
  else if (to->strip_frame == frame_serial) { static int told; if (!told++) fprintf(stderr, "strip: a target was copied to twice in a frame\n"); }
  to->strip_frame = frame_serial;
  if (width <= 0 || height <= 0) return;
  // A copy of a clear that's still waiting is one flat color, so nothing need be stored.
  VkRect2D source = clip_to_efb(from);
  if (!pass_open && (waiting_clear.kind & CLEARS_COLOR) && rectangle_holds(&waiting_clear.area, &source)
      && source.extent.width == (uint32_t)(from->width * EFB_SCALE) && source.extent.height == (uint32_t)(from->height * EFB_SCALE)) {
    if (make_flat(to, 0, width, height, channels, waiting_clear.values[0].color.float32)) return;
    prepare_copy(to, width, height, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, channels);
    VkImageSubresourceRange whole = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(vk.frame->draw, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &waiting_clear.values[0].color, 1, &whole);
    finish_copy(to, VK_IMAGE_ASPECT_COLOR_BIT);
    mark("clear instead of copy", width, height);
    return;
  }
  // A clear of depth alone can go on waiting, as the copy only reads color.
  if (pass_open || (from->y < VISIBLE_HEIGHT && waiting_clear.kind != CLEARS_DEPTH)) end_pass();
  VkCommandBuffer commands = vk.frame->draw;
  prepare_copy(to, width, height, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, channels);
  efb_color_to_source(commands, from);
  VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}};
  blit_areas(from, width, height, blit.srcOffsets, blit.dstOffsets);
  VkImage read_from = vk.efb_color;
  VkExtent3D area = blit_extent(&blit);
  // A smooth blit averages 2 by 2 pixels, so shrinking further goes by way of an image
  // twice the target's size, or pixels in between would be left out.
  if (smooth && area.width > (uint32_t)width * 2 && width * 2 <= EFB_WIDTH && height * 2 <= EFB_HEIGHT
      && !blit.dstOffsets[0].x && !blit.dstOffsets[0].y && blit.dstOffsets[1].x == width && blit.dstOffsets[1].y == height) {
    shrink(commands, vk.efb_color, 0, blit.srcOffsets, width * 2, height * 2, 1);
    read_from = small_image(0);
    blit.srcOffsets[0] = (VkOffset3D){0, 0, 0};
    blit.srcOffsets[1] = (VkOffset3D){width * 2, height * 2, 1};
  }
  if (same_size(&blit)) vkCmdCopyImage(commands, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &(VkImageCopy){blit.srcSubresource, blit.srcOffsets[0], blit.dstSubresource, blit.dstOffsets[0], blit_extent(&blit)});
  else vkCmdBlitImage(commands, read_from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, smooth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
  efb_color_to_target(commands);
  finish_copy(to, VK_IMAGE_ASPECT_COLOR_BIT);
  mark("copy color", width, height);
  if (from->x == 0 && from->y == 0 && from->width == EFB_WIDTH && from->height == VISIBLE_HEIGHT && width == EFB_WIDTH * EFB_SCALE && !in_strip) {
    newest_copy.texture = to;
    newest_copy.frame = frame_serial;
  }
  copy_depth_early(from);
}

static void copy_depth_now(GxTexture *to, const GxRectangle *from, int width, int height) {
  if (width <= 0 || height <= 0) return;
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_NO_FLAT_DEPTH") != 0;
  VkCommandBuffer commands = vk.frame->draw;
  GxChannels channels = {GX_CHANNEL_RED, GX_CHANNEL_RED, GX_CHANNEL_RED, GX_CHANNEL_ONE};
  if (!off && flat_depth.known && from->x >= 0 && from->y >= 0 && from->x + from->width <= EFB_WIDTH && from->y + from->height <= VISIBLE_HEIGHT) {
    // Every pixel copied holds the same value, which a clear of the copy gives exactly.
    // A clear still waiting can go on waiting, but an open pass must end first.
    const float flat_value[4] = {flat_depth.value, 0, 0, 0};
    if (make_flat(to, 1, width, height, channels, flat_value)) return;
    if (pass_open) end_pass();
    prepare_copy(to, width, height, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, channels);
    VkClearDepthStencilValue value = {flat_depth.value, 0};
    VkImageSubresourceRange whole = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdClearDepthStencilImage(commands, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &whole);
    finish_copy(to, VK_IMAGE_ASPECT_DEPTH_BIT);
    mark("fill instead of depth copy", width, height);
    return;
  }
  end_pass();
  depth_touched(depth_use.number - 1);  // The copy reads what the pass before it stored.
  prepare_copy(to, width, height, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, channels);
  efb_depth_to_source(commands);
  VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, .dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}};
  blit_areas(from, width, height, blit.srcOffsets, blit.dstOffsets);
  if (same_size(&blit)) vkCmdCopyImage(commands, vk.efb_depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &(VkImageCopy){blit.srcSubresource, blit.srcOffsets[0], blit.dstSubresource, blit.dstOffsets[0], blit_extent(&blit)});
  else vkCmdBlitImage(commands, vk.efb_depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
  efb_depth_to_target(commands);
  finish_copy(to, VK_IMAGE_ASPECT_DEPTH_BIT);
  mark("copy depth", width, height);
}

// The game copies depth after drawing on top of the scene, which would split that work
// in two for a tile-based chip. Depth is usually unchanged by then, so last frame's copy
// is made as soon as the scene ends, and the game's own request finds it done.
static struct { GxTexture *to; GxRectangle from; int width, height; uint32_t done_frame; int changed; } early_depth;

static void copy_depth_early(const GxRectangle *from) {
  if (gx_between_replaying) return;
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_NO_EARLY_DEPTH") != 0;
  if (off || !early_depth.to || in_strip || early_depth.done_frame == frame_serial || memcmp(from, &early_depth.from, sizeof *from)) return;
  copy_depth_now(early_depth.to, from, early_depth.width, early_depth.height);
  early_depth.done_frame = frame_serial;
  early_depth.changed = 0;
}

static void early_depth_changed(void) { early_depth.changed = 1; }

static void copy_depth_requested(GxTexture *to, const GxRectangle *from, int width, int height) {
  route_work(from->y >= VISIBLE_HEIGHT);
  if (!in_strip) { to->copied_frame = frame_serial; cover.recorded_anything_lasting = 1; }
  if (early_depth.done_frame == frame_serial && !early_depth.changed && early_depth.to == to && early_depth.width == width
      && early_depth.height == height && !memcmp(from, &early_depth.from, sizeof *from)) return;
  copy_depth_now(to, from, width, height);
  if (!in_strip) {
    early_depth.to = to;
    early_depth.from = *from;
    early_depth.width = width;
    early_depth.height = height;
  }
}

static void blit_to_window(VkCommandBuffer commands, uint32_t image_index, const GxRectangle *from) {
  VkImage image = vk.swap_images[image_index];
  VkRect2D shown = clip_to_efb(from);
  VkImage picture = vk_post_begin(commands, shown.extent.width, shown.extent.height);  // The video menu's picture settings: gx_vulkan_post.c.
  if (!picture) barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  efb_color_to_source(commands, from);
  VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}};
  blit_areas(from, (int)(picture ? shown.extent.width : vk.swap_extent.width), (int)(picture ? shown.extent.height : vk.swap_extent.height),
             blit.srcOffsets, blit.dstOffsets);
  vkCmdBlitImage(commands, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, picture ? picture : image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                 VK_FILTER_LINEAR);
  efb_color_to_target(commands);
  if (picture) vk_post_finish(commands, image_index);
  if (strap_skip_hiding()) {
    VkClearColorValue black = {{0, 0, 0, 1}};
    vkCmdClearColorImage(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &(VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1});
  }
  if (vk_overlay_draw(commands, image_index)) return;  // The video menu, over the game's picture: gx_vulkan_overlay.c.
  barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
}

VkPictureSink vk_picture_sink;
static Ring picture_ring;
static VkExtent2D picture_size;

static void read_picture_back(VkCommandBuffer commands, const GxRectangle *from) {
  VkRect2D area = clip_to_efb(from);
  picture_size = area.extent;
  if (!area.extent.width || !area.extent.height) return;
  if (!picture_ring.buffer) picture_ring = vk_create_ring((VkDeviceSize)EFB_PIXEL_WIDTH * EFB_PIXEL_HEIGHT * BYTES_PER_PIXEL, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  efb_color_to_source(commands, from);
  VkBufferImageCopy region = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageOffset = {area.offset.x, area.offset.y, 0},
                              .imageExtent = {area.extent.width, area.extent.height, 1}};
  vkCmdCopyImageToBuffer(commands, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, picture_ring.buffer, 1, &region);
  efb_color_to_target(commands);
  VkMemoryBarrier to_host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host, 0, 0, 0, 0);
}

static void hand_picture_over(Frame *frame) {
  if (!picture_size.width || !picture_size.height) return;
  vk_check(vkWaitForFences(vk.device, 1, &frame->fence, VK_TRUE, UINT64_MAX), "waiting for the picture");
  vk_picture_sink(picture_ring.mapped, (int)picture_size.width, (int)picture_size.height);
}

// A Wii shows a finished picture when the screen next starts a field, so a game whose
// frames take turns being long and short (Mario Sports Mix: 10 ms, then 3) still shows
// one every field. Shown as each is finished, they came 9 and 24 ms apart, which a
// screen faster than the game's 60 Hz shows as judder. So a picture finished less than a
// field after the last one was shown is held until that field is over: the commands
// thread shows it (show_held) while it goes on with the next frame's work. A picture that
// comes later is shown at once, as is one whose window changed. A picture finished while
// one is still held isn't shown, as the screen wouldn't have shown both either (Mario &
// Sonic at the Olympic Winter Games draws some menus as fast as it can, hundreds a second),
// unless the held one is about due, which is then shown first.
// Each late picture moves the ones after it later too, and they stayed there: after a few, the
// held one came due just as the next was finished, and was then shown whenever that was, up to
// 3 ms early or late for minutes on end. So the wait is a little under a field, 65 microseconds,
// which nobody sees and brings the pictures back to as soon as they're finished.
// WII_RECOMP_SHOW_AT_ONCE=1 shows each as it's finished, as before.
static struct { int waiting; uint32_t image; uint64_t due; } held_show;
static uint64_t last_shown;
static int shown_outdated;
// With pictures in between (gx_between.c), these and the frames' own wait here instead, in
// order, no more than the window has room for.
enum { MOST_BETWEEN = 12, MOST_WAITING = 4 };
static struct { int count; struct { uint32_t image; uint64_t due; } of[MOST_WAITING]; } held_between;
static int anything_held(void) { return held_show.waiting || held_between.count; }

static void to_display(uint32_t image) {
  VkPresentInfoKHR info = {.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &vk.swap_done[image],
                           .swapchainCount = 1, .pSwapchains = &vk.swapchain, .pImageIndices = &image};
  TIMELINE_BEGIN("to the display");
  VkResult presented = vkQueuePresentKHR(vk.queue, &info);
  TIMELINE_END("to the display");
  shown_outdated |= presented == VK_SUBOPTIMAL_KHR || presented == VK_ERROR_OUT_OF_DATE_KHR;
}

static void show_between(uint64_t when) {
  if (!held_between.count) return;
  to_display(held_between.of[0].image);
  held_between.count--;
  memmove(&held_between.of[0], &held_between.of[1], (size_t)held_between.count * sizeof held_between.of[0]);
  last_shown = when ? when : host_nanoseconds();
}

static void hold_between(uint32_t image, uint64_t due) {
  if (held_between.count == MOST_WAITING) show_between(0);
  held_between.of[held_between.count].image = image, held_between.of[held_between.count++].due = due;
}

static void show_now(uint64_t when) {
  while (held_between.count) show_between(0);
  if (!held_show.waiting) return;
  held_show.waiting = 0;
  to_display(held_show.image);
  last_shown = when ? when : host_nanoseconds();
  stage_shown();
}

static void show_held(void) {
  // Counted from when it was due, not when this got round to it, so lateness doesn't add up.
  if (held_between.count) {
    if (host_nanoseconds() >= held_between.of[0].due) show_between(held_between.of[0].due);
    return;
  }
  if (held_show.waiting && host_nanoseconds() >= held_show.due) show_now(held_show.due);
}

static void show_or_hold(uint32_t image, int at_once) {
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_SHOW_AT_ONCE") != 0;
  uint64_t field = gx_field_nanoseconds(), now = host_nanoseconds();
  held_show.waiting = 1;
  held_show.image = image;
  held_show.due = last_shown + field - field / 256;
  if (off || at_once || !gx_shows_held || !last_shown || held_show.due <= now) show_now(0);
}

// The video menu's internal resolution: between frames, with the card idle, the picture and
// everything made at its size is made again at the new one. Copies made at the old size
// stay until the game copies again, as any copy of another size does. Shaders that work
// out the game's pixels from the picture's (range fog, the bounding box) keep the size
// they were written for.
static void rescale(int numerator, int denominator) {
  if (vk.show_queue) {
    fprintf(stderr, "picture: the size can't change while the window has its own queue; it applies on the next start\n");
    return;
  }
  vk_check(vkDeviceWaitIdle(vk.device), "waiting to change the picture's size");
  VkFramebuffer framebuffers[4] = {vk.efb_framebuffer, visible_framebuffer, depthless_framebuffer, visible_depthless_framebuffer};
  for (int i = 0; i < 4; i++) vkDestroyFramebuffer(vk.device, framebuffers[i], 0);
  vkDestroyImageView(vk.device, vk.efb_color_view, 0);
  vkDestroyImageView(vk.device, vk.efb_depth_view, 0);
  vkDestroyImageView(vk.device, scratch_depth_view, 0);
  vkDestroyImage(vk.device, vk.efb_color, 0);
  vkDestroyImage(vk.device, vk.efb_depth, 0);
  vkDestroyImage(vk.device, scratch_depth, 0);
  vkFreeMemory(vk.device, color_memory, 0);
  vkFreeMemory(vk.device, depth_memory, 0);
  vkFreeMemory(vk.device, scratch_memory, 0);
  if (vk.samples > 1) {
    vkDestroyFramebuffer(vk.device, samples.depth_framebuffer, 0);
    vkDestroyImageView(vk.device, samples.color_view, 0);
    vkDestroyImageView(vk.device, samples.depth_view, 0);
    vkDestroyImage(vk.device, samples.color, 0);
    vkDestroyImage(vk.device, samples.depth, 0);
    vkFreeMemory(vk.device, samples.color_memory, 0);
    vkFreeMemory(vk.device, samples.depth_memory, 0);
  }
  int count = samples_allowed(), alpha = count > 1 && gx_samples_alpha;
  if (count != vk.samples || alpha != vk.samples_alpha) {
    if (count != vk.samples) free_render_pass();
    int again = count != vk.samples;
    vk.samples = count, vk.samples_alpha = alpha;
    if (again) create_render_pass();
    vk_pipelines_resample();
  }
  if (side.image) {
    vkDestroyFramebuffer(vk.device, side.framebuffer, 0);
    vkDestroyImageView(vk.device, side.view, 0);
    vkDestroyImage(vk.device, side.image, 0);
    vkFreeMemory(vk.device, side.memory, 0);
    memset(&side, 0, sizeof side);
  }
  if (picture_ring.buffer) {  // Screenshots read the whole picture: made again at its new size when next needed.
    vkDestroyBuffer(vk.device, picture_ring.buffer, 0);
    vkFreeMemory(vk.device, picture_ring.memory, 0);
    memset(&picture_ring, 0, sizeof picture_ring);
  }
  gx_scale_numerator = numerator, gx_scale_denominator = denominator;
  efb_generation++;
  create_efb();
  if (viewport_known) viewport(&viewport_given);
  else viewport_wanted = (VkViewport){0, EFB_PIXEL_HEIGHT, EFB_PIXEL_WIDTH, -(float)EFB_PIXEL_HEIGHT, 0, 1};
  if (scissor_known) scissor(&scissor_given);
  waiting_clear.kind = 0;
  fprintf(stderr, "picture: now drawn at %d/%d of the Wii's size, %d by %d\n", numerator, denominator, EFB_PIXEL_WIDTH, EFB_PIXEL_HEIGHT);
}

static void closeup_give_up(const char *why);
static void closeup_follow_setting(void);
// The moments of the pictures shown while the game goes from its last frame to this one, a
// period apart. More than 60 a second rarely divide evenly among its frames, so the count goes
// on from one to the next, and a frame's own picture is only shown if a moment falls on it.
static struct { int known; double phase; uint64_t from; } moments;  // The next one's distance from where the frame begins, and when that is.
static double lead;  // How long before its moment the first is begun, in nanoseconds: as long as it takes to be ready.
static int moments_of(uint64_t since_last, float *parts, uint64_t *dues) {
  const double NEAR = 0.02, SLACK = 2e6;
  uint64_t field = gx_field_nanoseconds(), fields = (since_last + field / 2) / field, now = host_nanoseconds();
  double whole = (double)field * (double)(fields < 1 ? 1 : fields > 4 ? 4 : fields), period = (double)field * 60 / video_settings_pictures();
  if (!moments.known || moments.phase > period * (1 + NEAR)) moments.phase = period, moments.from = now - (uint64_t)period, moments.known = 1;
  // Late starts the count again; so does being too far ahead, or the wait would only grow.
  double wait = (double)(int64_t)(moments.from - now) + moments.phase - lead;
  if (wait < 0) moments.from += (uint64_t)-wait;
  else if (wait > period + SLACK) moments.from -= (uint64_t)(wait - period - SLACK);
  int count = 0;
  while (count < MOST_BETWEEN && moments.phase <= whole * (1 + NEAR)) {
    float part = (float)(moments.phase / whole);
    parts[count] = part > 1 - NEAR ? 1 : part;
    dues[count++] = moments.from + (uint64_t)moments.phase;
    moments.phase += period;
  }
  moments.phase -= whole;
  moments.from += (uint64_t)whole;
  return count;
}

// Draws the picture that far from the last frame to this one, to be shown when it's due. What
// was learned of the frame's passes is about the game's own drawing, so it's put aside
// meanwhile. 0 if the window had no room for it.
static int picture_between(const GxRectangle *from, float how_far, uint64_t due) {
  static __typeof__(depth_use) kept_use;
  static __typeof__(cover) kept_cover;
  __typeof__(early_read) kept_read = early_read;
  kept_use = depth_use, kept_cover = cover;
  begin_batch(&vk.frames[(vk.frame - vk.frames + 1) % FRAMES_IN_FLIGHT]);
  forget_depth_use();
  flat_depth.known = 0;
  newest_copy.frame = 0;
  gx_between_replay(how_far);
  flush_run();
  give_up_layer();
  leave_strip();
  end_pass();
  flat_depth.known = 0;
  newest_copy.frame = 0;
  depth_use = kept_use, cover = kept_cover, early_read = kept_read;
  Frame *frame = vk.frame;
  uint32_t image = 0;
  VkResult acquired = vkAcquireNextImageKHR(vk.device, vk.swapchain, ACQUIRE_TIMEOUT_NS, frame->image_ready, VK_NULL_HANDLE, &image);
  if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
    vk_frame_submit(frame, VK_NULL_HANDLE, VK_NULL_HANDLE);
    return 0;
  }
  blit_to_window(frame->draw, image, from);
  vk_frame_submit(frame, frame->image_ready, vk.swap_done[image]);
  hold_between(image, due);
  const double SPARE = 5e5, MOST = 8e6;
  double late = (double)(int64_t)(host_nanoseconds() - due) + SPARE;
  lead += late > 0 ? late / 2 : -lead / 1024;
  if (lead > MOST) lead = MOST;
  show_held();
  return 1;
}

static void present(const GxRectangle *from) {
  closeup_give_up("the picture was shown");
  // Until the window appears (window.c), pictures only count their draws and aren't shown:
  // the window is hidden, and showing them would hold the game to the display's pace.
  static unsigned draws_at_last_picture;
  int starting = window_starting();
  window_frame_shown(gx_film_drawn ? ~0u : recorded_draws - draws_at_last_picture);
  draws_at_last_picture = recorded_draws;
  int unshown = starting;
  if (held_show.waiting && !starting) {
    // The held picture goes first if it's due within half a field: the next one has come
    // about a field after it, as it should. Pictures come a field apart by the game's count
    // of fields and are shown a field apart by this clock, and when the two were a few
    // milliseconds out of step every second or third picture was dropped as "too soon"
    // (Mario & Sonic at the Olympic Winter Games' menus: pictures 30 ms apart).
    uint64_t half_field = gx_field_nanoseconds() / 2;
    if (held_show.due > host_nanoseconds() + half_field) unshown = 1;
    else show_now(held_show.due);
  }
  flush_run();  // Strips gathered so far go first.
  record_reads();
  give_up_layer();
  leave_strip();
  Frame *frame = vk.frame;
  end_pass();
  if (vk_picture_sink) read_picture_back(frame->draw, from);
  uint32_t image_index = 0;
  int outdated = 0;
  if (vk.show_queue && vk.swapchain) {
    // The window gets a copy, shown on its own queue, so the game never waits for it.
    // See gx_vulkan_window.c.
    int slot = starting ? -1 : vk_window_take_slot();
    if (slot >= 0) {
      efb_color_to_source(frame->draw, 0);
      vk_window_copy_picture(frame->draw, slot, vk.efb_color);
      efb_color_to_target(frame->draw);
      vk_frame_submit(frame, VK_NULL_HANDLE, vk_window_copied(slot));
      VkOffset3D source[2], target[2];
      blit_areas(from, (int)vk.swap_extent.width, (int)vk.swap_extent.height, source, target);
      outdated = vk_window_show(slot, source, target);
    } else {
      vk_frame_submit(frame, VK_NULL_HANDLE, VK_NULL_HANDLE);
    }
    mark("to window", 0, 0);
    goto shown;
  }
  // Anything about to change the window's pictures needs none of them waiting.
  static unsigned vsync_seen, scale_seen;
  static int between_seen;
  static uint64_t last_present;
  uint64_t present_time = host_nanoseconds(), since_last = present_time - last_present;
  last_present = present_time;
  int turned = gx_between_on != between_seen;  // Which takes another number of them.
  int settling = turned || !vk.swapchain || !vk_swapchain_matches_window() || video_settings_vsync_serial() != vsync_seen || video_settings_scale_serial() != scale_seen;
  vsync_seen = video_settings_vsync_serial(), scale_seen = video_settings_scale_serial(), between_seen = gx_between_on;
  float parts[MOST_BETWEEN];
  uint64_t dues[MOST_BETWEEN];
  int moment_count = 0;
  if (gx_between_on && !settling && !unshown && gx_shows_held && gx_between_ready()) moment_count = moments_of(since_last, parts, dues);
  else moments.known = 0;
  int shows_between = moment_count > 0;
  while (!moment_count && held_between.count) show_between(0);  // Those of the last frame.
  int own = !moment_count || parts[moment_count - 1] == 1;
  if (shows_between && !own) unshown = 1;
  TIMELINE_BEGIN("window picture");
  VkResult acquired = vk.swapchain && !unshown ? vkAcquireNextImageKHR(vk.device, vk.swapchain, ACQUIRE_TIMEOUT_NS, frame->image_ready, VK_NULL_HANDLE, &image_index) : VK_NOT_READY;
  TIMELINE_END("window picture");
  int showing = acquired == VK_SUCCESS || acquired == VK_SUBOPTIMAL_KHR;
  outdated = turned || acquired == VK_SUBOPTIMAL_KHR || acquired == VK_ERROR_OUT_OF_DATE_KHR;
  if (showing) {
    vk_window_test_stall(frame->draw);
    blit_to_window(frame->draw, image_index, from);
    mark("to window", 0, 0);
    vk_frame_submit(frame, frame->image_ready, vk.swap_done[image_index]);
    if (!shows_between) show_or_hold(image_index, outdated || settling);
  } else {
    vk_frame_submit(frame, VK_NULL_HANDLE, VK_NULL_HANDLE);
  }
  for (int i = 0; i < moment_count - own; i++) if (!picture_between(from, parts[i], dues[i])) break;
  if (shows_between && showing) hold_between(image_index, dues[moment_count - 1]), stage_shown(), show_held();
  outdated |= shown_outdated;
  shown_outdated = 0;
shown:
  mark_report();
  if (vk_picture_sink) hand_picture_over(frame);
  if (vk.swapchain) {
    TIMELINE_BEGIN("window size");
    window_refresh_size();
    TIMELINE_END("window size");
    // Not under a held picture: the next one sees to it.
    // The video menu's vsync changes how pictures are shown, which takes a new swapchain.
    static unsigned vsync_serial;
    if (!anything_held() && video_settings_vsync_serial() != vsync_serial) { vsync_serial = video_settings_vsync_serial(); outdated = 1; }
    if (!anything_held() && (outdated || !vk_swapchain_matches_window())) vk_create_swapchain();
  }
  static unsigned scale_serial;
  int numerator, denominator, rescaled = 0;
  if (video_settings_scale_serial() != scale_serial) {
    scale_serial = video_settings_scale_serial();
    video_settings_scale(&numerator, &denominator);
    if (numerator != gx_scale_numerator || denominator != gx_scale_denominator) rescale(numerator, denominator), rescaled = 1;
  }
  static int samples_seen = -1, alpha_seen;
  if (samples_seen < 0) samples_seen = gx_samples_wanted, alpha_seen = gx_samples_alpha;
  if (gx_samples_wanted != samples_seen || gx_samples_alpha != alpha_seen) {
    samples_seen = gx_samples_wanted, alpha_seen = gx_samples_alpha;
    int count = samples_allowed();
    if (count != vk.samples || (count > 1 && gx_samples_alpha) != vk.samples_alpha) rescale(gx_scale_numerator, gx_scale_denominator), rescaled = 1;
  }
  closeup_follow_setting();
  begin_frame(&vk.frames[(vk.frame - vk.frames + 1) % FRAMES_IN_FLIGHT]);
  if (rescaled) blank_efb(vk.frame->draw);
}

// Each translucent layer goes: copy the picture out, clear to clear, draw the layer, copy
// it out, clear, draw the picture back, copy depth, clear depth, then lay the layer over
// and restore depth. The game does that even when the layer is empty, sometimes four
// times a frame, and on a tile-based chip each one stores and reloads everything. With
// nothing drawn and a clear of no alpha, it changes nothing. So the steps are held back
// until that's certain. If anything else happens they run in order, as asked.

static int is_whole_picture(const GxRectangle *r) {
  return r->x == 0 && r->y == 0 && r->width == EFB_WIDTH && r->height == VISIBLE_HEIGHT;
}

// Fills a copy with the flat color it would have taken from a cleared picture.
static void fill_copy(GxTexture *to, int width, int height, GxChannels channels, const float color[4]) {
  route_work(0);
  if (!in_strip) { to->copied_frame = frame_serial; cover.recorded_anything_lasting = 1; }
  to->strip_frame = frame_serial;
  // Nothing of the picture is read, so a clear still waiting can go on waiting.
  if (make_flat(to, 0, width, height, channels, color)) return;
  if (pass_open) end_pass();
  prepare_copy(to, width, height, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, channels);
  VkClearColorValue value;
  memcpy(value.float32, color, sizeof value.float32);
  VkImageSubresourceRange whole = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  vkCmdClearColorImage(vk.frame->draw, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &whole);
  finish_copy(to, VK_IMAGE_ASPECT_COLOR_BIT);
  mark("fill instead of copy", width, height);
}

// Framebuffers outlive their last use by the frames still on the chip.
typedef struct { VkFramebuffer framebuffer; uint32_t frame; } DeadFramebuffer;
static DeadFramebuffer dead_framebuffers[16];
static int dead_count;

static void retire_framebuffer(VkFramebuffer framebuffer) {
  if (!framebuffer) return;
  for (int i = 0; i < dead_count;) {
    if (frame_serial - dead_framebuffers[i].frame > FRAMES_IN_FLIGHT + 1) {
      vkDestroyFramebuffer(vk.device, dead_framebuffers[i].framebuffer, 0);
      dead_framebuffers[i] = dead_framebuffers[--dead_count];
    } else {
      i++;
    }
  }
  if (dead_count == (int)(sizeof dead_framebuffers / sizeof dead_framebuffers[0])) {
    vkQueueWaitIdle(vk.queue);
    for (int i = 0; i < dead_count; i++) vkDestroyFramebuffer(vk.device, dead_framebuffers[i].framebuffer, 0);
    dead_count = 0;
  }
  dead_framebuffers[dead_count++] = (DeadFramebuffer){framebuffer, frame_serial};
}

// A texture that took the side picture's image keeps a view and framebuffer for drawing into
// it, and they go when its image does.
static void retire_attachment(GxTexture *t) {
  if (t->attach_view) vk_retire(VK_NULL_HANDLE, t->attach_view, VK_NULL_HANDLE);
  retire_framebuffer(t->framebuffer);
  t->attach_view = VK_NULL_HANDLE;
  t->framebuffer = VK_NULL_HANDLE;
  if (t->shadow_view) vk_retire(VK_NULL_HANDLE, t->shadow_view, VK_NULL_HANDLE);
  retire_framebuffer(t->shadow_framebuffer);
  t->shadow_view = VK_NULL_HANDLE;
  t->shadow_framebuffer = VK_NULL_HANDLE;
  t->levels_owed = 0;
}

static VkFramebuffer side_framebuffer_for(VkImageView view) {
  VkImageView views[2] = {view, vk.efb_depth_view};
  VkFramebufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = vk.render_pass, .attachmentCount = 2, .pAttachments = views,
                                  .width = EFB_PIXEL_WIDTH, .height = VISIBLE_HEIGHT * EFB_SCALE, .layers = 1};
  VkFramebuffer framebuffer;
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &framebuffer), "creating the side framebuffer");
  return framebuffer;
}

static void make_side(void) {
  if (side.image) return;
  static const VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  vk_create_image(COLOR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                  EFB_PIXEL_WIDTH, VISIBLE_HEIGHT * EFB_SCALE, 1, &side.image, &side.memory);
  side.view = vk_create_view(side.image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, plain);
  side.framebuffer = side_framebuffer_for(side.view);
  barrier(vk.frame->draw, side.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
}

static void side_to_source(VkCommandBuffer commands) {
  barrier(commands, side.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
}

static void side_to_target(VkCommandBuffer commands) {
  barrier(commands, side.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
}

// Ends drawing into the side picture. Anything still waiting to clear it happens first.
static void leave_side(void) {
  if (!side.on) return;
  end_pass();
  side.on = 0;
}

// A copy of the picture while the layer is being drawn is a copy of the side picture.
static void copy_from_side(GxTexture *to, const GxRectangle *from, int width, int height, GxChannels channels) {
  route_work(0);
  leave_side();
  to->copied_frame = frame_serial;
  to->strip_frame = frame_serial;
  cover.recorded_anything_lasting = 1;
  VkCommandBuffer commands = vk.frame->draw;
  static int swap_off = -1;
  if (swap_off < 0) swap_off = getenv("WII_RECOMP_NO_SWAP") != 0;
  // The whole picture at its own size: the texture can take the side picture's image as
  // it is, and give its own for the next layer. Only an image made for drawing into will do.
  materialize(to);  // Its image is handed on, so it must hold what it says.
  if (!swap_off && width == EFB_PIXEL_WIDTH && height == VISIBLE_HEIGHT * EFB_SCALE && !to->depth) {
    static const VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
    VkComponentMapping mapping = {swizzle(channels.red), swizzle(channels.green), swizzle(channels.blue), swizzle(channels.alpha)};
    VkImage image = to->image;
    VkDeviceMemory memory = to->memory;
    // One made for the picture at another size can't be drawn into now: its image just goes.
    if (to->shadow_view || (to->attach_view && to->attach_generation != efb_generation)) retire_attachment(to);
    VkImageView attach_view = to->attach_view;
    VkFramebuffer framebuffer = to->framebuffer;
    int was_written = to->written;
    if (to->view) vk_retire(VK_NULL_HANDLE, to->view, VK_NULL_HANDLE);
    to->image = side.image;
    to->memory = side.memory;
    to->attach_view = side.view;
    to->framebuffer = side.framebuffer;
    to->attach_generation = efb_generation;
    to->view = vk_create_view(to->image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, mapping);
    to->width = width;
    to->height = height;
    to->channels = channels;
    to->owed = 0;
    barrier(commands, to->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    to->written = 1;
    if (attach_view) {
      side.image = image;
      side.memory = memory;
      side.view = attach_view;
      side.framebuffer = framebuffer;
    } else {
      // Its image wasn't made for drawing into, so it goes, and the side picture gets a new one.
      if (image) vk_retire(image, VK_NULL_HANDLE, memory);
      vk_create_image(COLOR_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                      EFB_PIXEL_WIDTH, VISIBLE_HEIGHT * EFB_SCALE, 1, &side.image, &side.memory);
      side.view = vk_create_view(side.image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, plain);
      side.framebuffer = side_framebuffer_for(side.view);
      was_written = 0;
    }
    barrier(commands, side.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, was_written ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
    mark("swap with side", width, height);
    return;
  }
  prepare_copy(to, width, height, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, channels);
  side_to_source(commands);
  VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}};
  blit_areas(from, width, height, blit.srcOffsets, blit.dstOffsets);
  if (same_size(&blit)) vkCmdCopyImage(commands, side.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &(VkImageCopy){blit.srcSubresource, blit.srcOffsets[0], blit.dstSubresource, blit.dstOffsets[0], blit_extent(&blit)});
  else vkCmdBlitImage(commands, side.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_NEAREST);
  side_to_target(commands);
  finish_copy(to, VK_IMAGE_ASPECT_COLOR_BIT);
  mark("copy color from side", width, height);
}

// Puts what was drawn apart where the game expects it, when the layer ends some other way:
// from the side picture, or once copied, from the layer, which may have taken its image.
static void side_to_picture(GxTexture *copied) {
  leave_side();
  if (copied) materialize(copied);
  VkCommandBuffer commands = vk.frame->draw;
  VkImage source = copied ? copied->image : side.image;
  if (copied) {
    barrier(commands, source, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  } else {
    side_to_source(commands);
  }
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkImageCopy region = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0},
                        {EFB_PIXEL_WIDTH, VISIBLE_HEIGHT * EFB_SCALE, 1}};
  vkCmdCopyImage(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
  if (copied) {
    barrier(commands, source, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  } else {
    side_to_target(commands);
  }
  mark("side back to picture", EFB_PIXEL_WIDTH, VISIBLE_HEIGHT * EFB_SCALE);
}

static void owe(GxTexture *t, int why) { t->owed = why; t->owed_frame = frame_serial; }

// Runs what was held back. The picture's copy can be left out when it's about to be
// copied again with nothing read in between. Once it has been drawn back, its only use
// so far, it's left out too unless the draw at hand reads it (picture_needed 2), and a
// later read of it is caught, as for a layer drawn apart.
static void settle_layer(int picture_needed) {
  int step = empty_layer.step, real = empty_layer.real;
  empty_layer.step = LAYER_IDLE;
  empty_layer.real = 0;
  if (step == LAYER_IDLE) return;
  // The picture never left. What the game thinks it holds is in the side picture, or a clear.
  if (step >= LAYER_SIDE) {
    leave_side();
    copy_color_now(empty_layer.picture, &empty_layer.from, empty_layer.width, empty_layer.height, empty_layer.picture_channels, 0);
    if (step == LAYER_SIDE_CLEARED) clear_now(&empty_layer.clears[1]);
    else side_to_picture(step == LAYER_SIDE_COPIED ? empty_layer.layer : 0);
    return;
  }
  if (step < LAYER_PICTURE_BACK) {
    copy_color_now(empty_layer.picture, &empty_layer.from, empty_layer.width, empty_layer.height, empty_layer.picture_channels, 0);
    if (step >= LAYER_CLEARED) clear_now(&empty_layer.clears[0]);
    if (step >= LAYER_EMPTY_COPIED) copy_color_now(empty_layer.layer, &empty_layer.from, empty_layer.width, empty_layer.height, empty_layer.layer_channels, 0);
    if (step >= LAYER_CLEARED_AGAIN) clear_now(&empty_layer.clears[1]);
    return;
  }
  // The picture is back and depth is untouched, so the copies can still be made now. The
  // layer had nothing drawn into it, so its copy is the clear before it.
  // A layer drawn apart was copied for real. Its picture copy was only ever drawn back, so
  // like a skipped layer's it's left out, and a read of it is caught.
  if (real) {
    if (picture_needed) owe(empty_layer.picture, 1 | 8);
  } else {
    static int keep = -1;
    if (keep < 0) keep = getenv("WII_RECOMP_KEEP_DRAWN_BACK") != 0;
    if (picture_needed == 2 || (picture_needed && keep)) copy_color_now(empty_layer.picture, &empty_layer.from, empty_layer.width, empty_layer.height, empty_layer.picture_channels, 0);
    else if (picture_needed) owe(empty_layer.picture, 1 | 4);
    fill_copy(empty_layer.layer, empty_layer.width, empty_layer.height, empty_layer.layer_channels, empty_layer.clears[0].color);
  }
  if (step >= LAYER_DEPTH_COPIED) copy_depth_requested(empty_layer.depth, &empty_layer.from, empty_layer.depth_width, empty_layer.depth_height);
  if (step == LAYER_DEPTH_CLEARED) clear_now(&empty_layer.clears[2]);
}

static void give_up_layer(void) { settle_layer(1); }

// Work in the strip below the picture neither changes the picture nor, unless it reads
// one of them, needs the copies held back, so it doesn't end a layer.
static int holds(const GxTexture *t) {
  int step = empty_layer.step;
  if (!t || step == LAYER_IDLE) return 0;
  if (t == empty_layer.picture) return 1;
  if (step >= LAYER_SIDE) return 0;
  return (step >= LAYER_EMPTY_COPIED && !empty_layer.real && t == empty_layer.layer) || (step >= LAYER_DEPTH_COPIED && t == empty_layer.depth);
}

static int reads_held(void) {
  extern unsigned gx_used_maps;
  for (int m = 0; m < MAX_TEXTURE_MAPS; m++) if ((gx_used_maps & (1u << m)) && holds(bindings[m].texture)) return 1;
  return 0;
}

static int draws_straight_back(int count, GxTexture *texture, const GxChannels *channels) {
  extern TevKey gx_last_tev;
  const TevKey *key = &gx_last_tev;
  if (count != 4 || bindings[0].texture != texture || state_in_use.blend_on || !state_in_use.color_write || !state_in_use.alpha_write) return 0;
  if (state_in_use.depth_write || state_in_use.depth_test_on || !passes_texture_through(key, channels)) return 0;
  return draws_copy_where_it_was(count);
}

// The layer's alpha decides the color, and an empty layer has none: the first stage
// gives the raster's alpha only where the layer's alpha is above a constant, and the
// second passes that on. Depth goes back to the copy, which is what it was before the
// clear, as long as nothing is added to it and the clear was to the far end, so every
// test passes or keeps the same far value.
static int refused_at;
static int refuse(int line) { refused_at = line; return 0; }

static int lays_empty_layer_over(int count) {
  extern TevKey gx_last_tev;
  extern unsigned gx_used_maps;
  const TevKey *key = &gx_last_tev;
  const TevStage *s = &key->stage[0], *t = &key->stage[1];
  enum { TEST_LESS = 1, TEST_LEQUAL = 3, TEST_ALWAYS = 7, BIAS_COMPARE = 3, DEPTH_REPLACE = 2, BP_Z_TEXTURE_BIAS = 0xf4 };
  if (count != 4 || gx_used_maps != 3 || bindings[0].texture != empty_layer.layer || bindings[1].texture != empty_layer.depth) return refuse(__LINE__);
  if (key->stages != 2 || key->alpha_test || key->early_depth || key->constant_alpha || key->depth_mode != DEPTH_REPLACE || !key->depth_from_copy) return refuse(__LINE__);
  if (s->alpha_in[0] != 4 || s->alpha_in[1] != 6 || s->alpha_in[2] != 5 || s->alpha_in[3] != 7) return refuse(__LINE__);
  if (s->alpha_bias != BIAS_COMPARE || s->alpha_subtract || s->alpha_target || s->map != 0 || s->indirect) return refuse(__LINE__);
  if (t->alpha_in[0] != 7 || t->alpha_in[1] != 7 || t->alpha_in[2] != 7 || t->alpha_in[3] != 0) return refuse(__LINE__);
  if (t->alpha_bias || t->alpha_subtract || t->alpha_scale || t->alpha_target) return refuse(__LINE__);
  if (gx.bp[BP_Z_TEXTURE_BIAS] & 0xffffff) return refuse(__LINE__);
  if (!state_in_use.blend_on || state_in_use.blend_subtract || state_in_use.alpha_write) return refuse(__LINE__);
  // The stages' alpha, read through the second output or, with none, the first.
  int second = state_in_use.blend_source == GX_FACTOR_SOURCE1_ALPHA && state_in_use.blend_target == GX_FACTOR_INVERSE_SOURCE1_ALPHA;
  int plain = state_in_use.blend_source == GX_FACTOR_SOURCE_ALPHA && state_in_use.blend_target == GX_FACTOR_INVERSE_SOURCE_ALPHA;
  if (!second && !(plain && !gx_blend_needs_second_output(key))) return refuse(__LINE__);
  if (!state_in_use.depth_write || empty_layer.clears[2].depth != 1) return refuse(__LINE__);
  int test = state_in_use.depth_test;
  return !state_in_use.depth_test_on || test == TEST_LESS || test == TEST_LEQUAL || test == TEST_ALWAYS;
}

static int layer_draw(int count) {
  if (empty_layer.step == LAYER_IDLE || (in_strip && !reads_held())) return 0;
  flush_run();
  static int side_off = -1;
  if (side_off < 0) side_off = getenv("WII_RECOMP_NO_SIDE") != 0;
  VkRect2D where = drawn_area();
  int fits = !reads_held() && where.offset.y + (int64_t)where.extent.height <= VISIBLE_HEIGHT * EFB_SCALE;
  // Something is drawn into the cleared picture: a layer with something in it. It goes to
  // the side picture, cleared the same way, and the picture stays.
  if (empty_layer.step == LAYER_CLEARED && fits && !side_off) {
    end_pass();
    make_side();
    newest_copy.frame = 0;
    side.on = 1;
    empty_layer.step = LAYER_SIDE;
    clear_now(&empty_layer.clears[0]);
    return 0;
  }
  if (empty_layer.step == LAYER_SIDE && fits) return 0;
  if (empty_layer.step == LAYER_SIDE_CLEARED && draws_straight_back(count, empty_layer.picture, &empty_layer.picture_channels)) {
    empty_layer.step = LAYER_PICTURE_BACK;
    empty_layer.real = 1;
    return 1;
  }
  if (empty_layer.step == LAYER_CLEARED_AGAIN && draws_straight_back(count, empty_layer.picture, &empty_layer.picture_channels)) {
    empty_layer.step = LAYER_PICTURE_BACK;
    return 1;
  }
  if (empty_layer.step == LAYER_DEPTH_CLEARED && !empty_layer.real && lays_empty_layer_over(count)) {
    owe(empty_layer.picture, 1);
    owe(empty_layer.layer, 2);
    owe(empty_layer.depth, 3);
    empty_layer.step = LAYER_IDLE;
    return 1;
  }
  if (empty_layer.step == LAYER_DEPTH_CLEARED && !empty_layer.real) {
    static int told;
    if (!told++) fprintf(stderr, "layer: laid over in a way not proven to change nothing (gx_vulkan.c:%d), so it is drawn\n", refused_at);
  }
  extern unsigned gx_used_maps;
  int reads_picture = 0;
  for (int m = 0; m < MAX_TEXTURE_MAPS; m++) reads_picture |= (gx_used_maps & (1u << m)) && bindings[m].texture == empty_layer.picture;
  settle_layer(reads_picture ? 2 : 1);
  return 0;
}

// A shadow's own picture. Sonic Unleashed draws a character as its light sees it into a
// square in the picture's corner, copies that out as how dark each place is, softens it with
// one rectangle in the same corner and copies it again, and the ground reads the result. The
// corner has only as many pixels as the picture's size gives it. When a size is asked for
// (gx_shadow_size), the square's drawing goes to a picture of that size instead, and the
// copies are taken from there, with smaller versions so it's smooth from afar too.
// Only one value a pixel is ever read, so that's all it holds, and a copy of it is the
// picture itself: it changes places with the one the copy held before.
// The square is known by what the last frames did: a viewport and scissor of exactly it, on
// freshly cleared pixels, then a copy of exactly it with one value a pixel.
typedef struct {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view, whole;  // Its own size to draw into, and with its smaller versions to read.
  VkFramebuffer framebuffer;
} ShadowPicture;
static struct {
  int size, open, waiting, fresh;
  ShadowPicture color;
  VkImage depth;
  VkImageView depth_view;
  VkDeviceMemory depth_memory;
  unsigned generation;      // Counts the sizes it has had.
  int softening, softened;  // What's being drawn softens the last copy, and the last frames' did.
  GxClear clear;            // What the corner was last cleared to.
  GxTexture *copied;        // The square's newest copy, and the frame it was made in.
  uint32_t copied_frame, plain_frame, learned_frame;
} closeup;

static int is_shadow_square(const GxRectangle *r) { return !r->x && !r->y && r->width == GX_SHADOW_SQUARE && r->height == GX_SHADOW_SQUARE; }

static void closeup_pause(void) {
  if (!closeup.open) return;
  flush_run();
  vkCmdEndRenderPass(vk.frame->draw);
  count_end("shadow", closeup.size, closeup.size);
  closeup.open = 0;
  mark("shadow", closeup.size, closeup.size);
}

static void closeup_free(void) {
  if (!closeup.color.image) return;
  vk_check(vkDeviceWaitIdle(vk.device), "waiting to change the shadows' size");
  vkDestroyFramebuffer(vk.device, closeup.color.framebuffer, 0);
  vkDestroyImageView(vk.device, closeup.color.view, 0);
  vkDestroyImageView(vk.device, closeup.color.whole, 0);
  vkDestroyImageView(vk.device, closeup.depth_view, 0);
  vkDestroyImage(vk.device, closeup.color.image, 0);
  vkDestroyImage(vk.device, closeup.depth, 0);
  vkFreeMemory(vk.device, closeup.color.memory, 0);
  vkFreeMemory(vk.device, closeup.depth_memory, 0);
  closeup.color = (ShadowPicture){0};
  closeup.depth = VK_NULL_HANDLE;
  closeup.generation++;
  closeup.size = 0;
}

// The largest size up to the one asked for that the card can take: its images can be so
// wide, and all of them together (the square's color and depth and its copies) shouldn't
// need more than a quarter of the card's memory.
static int closeup_size_allowed(int wanted) {
  VkPhysicalDeviceMemoryProperties memory;
  vkGetPhysicalDeviceMemoryProperties(vk.physical, &memory);
  VkDeviceSize largest = 0;
  for (uint32_t i = 0; i < memory.memoryHeapCount; i++) {
    if ((memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && memory.memoryHeaps[i].size > largest) largest = memory.memoryHeaps[i].size;
  }
  int size = wanted;
  while (size > GX_SHADOW_SQUARE && ((uint32_t)size > vk.limits.maxImageDimension2D || (uint32_t)size > vk.limits.maxFramebufferWidth
         || (VkDeviceSize)size * (VkDeviceSize)size * 16 > largest / 4)) size /= 2;
  if (size != wanted) fprintf(stderr, "shadows: the card can't take %d by %d, so they are drawn at %d\n", wanted, wanted, size);
  return size;
}

static int closeup_levels(int size) {
  int levels = 1;
  while (size > 1) size /= 2, levels++;
  return levels;
}

static ShadowPicture closeup_picture(void) {
  static const VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  static const VkComponentMapping one_value = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R};
  uint32_t side_pixels = (uint32_t)closeup.size, levels = (uint32_t)closeup_levels(closeup.size);
  ShadowPicture made;
  vk_create_image(SHADOW_FORMAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                  side_pixels, side_pixels, levels, &made.image, &made.memory);
  made.view = vk_create_view(made.image, SHADOW_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, plain);
  made.whole = vk_create_view(made.image, SHADOW_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, levels, one_value);
  VkImageView views[2] = {made.view, closeup.depth_view};
  VkFramebufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = vk.shadow_pass, .attachmentCount = 2, .pAttachments = views,
                                  .width = side_pixels, .height = side_pixels, .layers = 1};
  vk_check(vkCreateFramebuffer(vk.device, &info, 0, &made.framebuffer), "creating the framebuffer");
  return made;
}

// Between frames, so nothing recorded still draws into the old picture.
static void closeup_follow_setting(void) {
  static int followed;
  if (followed == gx_shadow_size) return;
  if (gx_shadow_size && vk.show_queue && closeup.color.image) {
    static int told;
    if (!told++) fprintf(stderr, "shadows: the size can't change while the window has its own queue; it applies on the next start\n");
    return;
  }
  followed = gx_shadow_size;
  if (vk.show_queue && !gx_shadow_size) { gx_shadow_drawn = 0; return; }
  closeup_free();
  closeup.learned_frame = 0;
  gx_shadow_drawn = 0;
  if (!gx_shadow_size) return;
  static const VkComponentMapping plain = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  closeup.size = closeup_size_allowed(gx_shadow_size);
  uint32_t side_pixels = (uint32_t)closeup.size;
  vk_create_image(DEPTH_FORMAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, side_pixels, side_pixels, 1, &closeup.depth, &closeup.depth_memory);
  closeup.depth_view = vk_create_view(closeup.depth, DEPTH_FORMAT, VK_IMAGE_ASPECT_DEPTH_BIT, 1, plain);
  closeup.color = closeup_picture();
  fprintf(stderr, "shadows: drawn at %d by %d\n", closeup.size, closeup.size);
}

// Opens the square's pass, from its clear for the first draw and with what it holds after a pause.
static void closeup_open(void) {
  if (closeup.open) return;
  if (pass_open) end_pass();
  VkCommandBuffer commands = vk.frame->draw;
  int fresh = !closeup.waiting;
  VkImageLayout color_from = fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkImageLayout depth_from = fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  barrier(commands, closeup.color.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, color_from, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          COLOR_ATTACHMENT_STAGE | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
  barrier(commands, closeup.depth, VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, depth_from, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          DEPTH_ATTACHMENT_STAGE, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, DEPTH_ATTACHMENT_STAGE, DEPTH_ATTACHMENT_ACCESS);
  VkClearValue values[2];
  memset(values, 0, sizeof values);
  memcpy(values[0].color.float32, closeup.clear.color, sizeof closeup.clear.color);
  values[1].depthStencil.depth = (float)closeup.clear.depth;
  VkRenderPassBeginInfo info = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = shadow_passes[fresh ? CLEARS_COLOR | CLEARS_DEPTH : 0],
                                .framebuffer = closeup.color.framebuffer, .renderArea = {{0, 0}, {(uint32_t)closeup.size, (uint32_t)closeup.size}},
                                .clearValueCount = 2, .pClearValues = values};
  count_begin();
  vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
  gx_stats.passes++;
  closeup.open = closeup.waiting = 1;
}

// Puts what was drawn apart into the corner after all, when what follows isn't what was
// learned, as red alone. Its depth isn't put back; the next frames draw the square in the corner until
// they're seen to copy it again.
static void closeup_give_up(const char *why) {
  if (!closeup.waiting) return;
  static int told;
  if (told++ < 5) fprintf(stderr, "shadows: a square drawn apart went back to the picture: %s\n", why);
  closeup_pause();
  leave_strip();
  end_pass();
  closeup.waiting = 0;
  closeup.learned_frame = 0;
  if (vk.samples > 1) return;  // It can't be copied into several samples, so this frame goes without.
  VkCommandBuffer commands = vk.frame->draw;
  barrier(commands, closeup.color.image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .srcOffsets = {{0, 0, 0}, {closeup.size, closeup.size, 1}},
                      .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstOffsets = {{0, 0, 0}, {GX_SHADOW_SQUARE * EFB_SCALE, GX_SHADOW_SQUARE * EFB_SCALE, 1}}};
  vkCmdBlitImage(commands, closeup.color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, vk.efb_color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
  barrier(commands, vk.efb_color, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, COLOR_ATTACHMENT_STAGE, COLOR_ATTACHMENT_ACCESS);
}

// Whether this draw is the one that softens the square: a rectangle over all of it and
// nothing outside, reading its copy.
static int softens_square(int count) {
  if (count != VERTICES_PER_QUAD || !closeup.copied || closeup.copied_frame != frame_serial) return 0;
  extern unsigned gx_used_maps;
  int reads = 0;
  for (int map = 0; map < MAX_TEXTURE_MAPS; map++) {
    if (!(gx_used_maps & (1u << map))) continue;
    if (bindings[map].texture != closeup.copied) return 0;
    reads = 1;
  }
  float bounds[4];
  if (!reads || viewport_given.x || viewport_given.y || !gx_transform_bounds(gx_reserved, count, bounds)) return 0;
  float right = (bounds[2] + 1) / 2 * viewport_given.width, near_enough = 1.5f;
  float one = (1 - bounds[1]) / 2 * viewport_given.height, other = (1 - bounds[3]) / 2 * viewport_given.height, bottom = one > other ? one : other;
  return fabsf(right - GX_SHADOW_SQUARE) < near_enough && fabsf(bottom - GX_SHADOW_SQUARE) < near_enough;
}

static int reads_old_alpha(int factor) { return factor == GX_FACTOR_TARGET_ALPHA || factor == GX_FACTOR_INVERSE_TARGET_ALPHA; }

// Takes a draw that belongs to the square. 0 for any other, which goes on as always.
static int closeup_draw(int primitive, int count) {
  if (!gx_shadow_size || !closeup.color.image || gx_between_replaying) return 0;
  int square = viewport_known && scissor_known && is_shadow_square(&scissor_given) && viewport_given.x == 0 && viewport_given.y == 0
               && viewport_given.width == GX_SHADOW_SQUARE && viewport_given.height == GX_SHADOW_SQUARE;
  int learned = closeup.learned_frame && frame_serial - closeup.learned_frame <= 2;
  int belongs = square && (closeup.waiting || (closeup.fresh && learned));
  if (!closeup.waiting) belongs |= closeup.softening = learned && closeup.fresh && softens_square(count);
  if (!belongs) {
    closeup_give_up("something else was drawn before its copy");
    if (square && closeup.fresh) closeup.plain_frame = frame_serial;
    closeup.fresh = 0;
    return 0;
  }
  flush_run();
  give_up_layer();
  leave_strip();
  if (!place_constants(vk.frame->draw)) {
    finish_commands();
    place_constants(vk.frame->draw);
  }
  Frame *frame = vk.frame;
  if (restarts != reserved_restarts) {
    VkDeviceSize bytes = (VkDeviceSize)count * reserved_stride, at = take_room(&frame->vertices, bytes, reserved_stride);
    memmove(frame->vertices.mapped + at, frame->vertices.mapped + reserved_at, bytes);
    reserved_at = at;
  }
  static int told;
  if (!told && state_in_use.blend_on && (reads_old_alpha(state_in_use.blend_source) || reads_old_alpha(state_in_use.blend_target))) {
    told = 1;
    fprintf(stderr, "shadows: a draw in the square blends by the alpha under it, which a shadow drawn apart doesn't keep\n");
  }
  closeup_open();
  VkCommandBuffer commands = frame->draw;
  float times = (float)closeup.size / GX_SHADOW_SQUARE;
  VkViewport seen = {viewport_given.x * times, (viewport_given.y + viewport_given.height) * times, viewport_given.width * times, -viewport_given.height * times,
                     viewport_given.depth_near, viewport_given.depth_far};
  VkRect2D whole = {{0, 0}, {(uint32_t)closeup.size, (uint32_t)closeup.size}};
  set_draw_pipeline(commands, 1);
  set_viewport_and_scissor(commands, &seen, &whole);
  bind_maps(commands);
  if (box.set && !box.bound) {
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, vk.pipeline_layout, SET_BOUNDING_BOX, 1, &box.set, 0, 0);
    box.bound = 1;
  }
  if (vertex_buffer_bound != frame->vertices.buffer) {
    VkDeviceSize start_of_buffer = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &frame->vertices.buffer, &start_of_buffer);
    vertex_buffer_bound = frame->vertices.buffer;
  }
  recorded_draws++;
  draws_since_submit++;
  record_shape(commands, primitive, (int32_t)(reserved_at / reserved_stride), count);
  gx_between_aside = 1;
  return 1;
}

// The corner's clears are the square's too, whichever of the two is drawn into next.
static void closeup_note_clear(const GxClear *c) {
  if (!gx_shadow_size || gx_between_replaying || c->area.x > 0 || c->area.y > 0 || c->area.x + c->area.width < GX_SHADOW_SQUARE || c->area.y + c->area.height < GX_SHADOW_SQUARE) return;
  closeup_give_up("it was cleared before its copy");
  closeup.fresh = c->color_write && c->alpha_write && c->depth_write;
  closeup.clear = *c;
}

// Makes a shadow's smaller versions, from one at its own size that the card is done with
// (`from`, its layout) to all of them ready to be read.
static void closeup_make_levels(VkImage image, int size, VkImageLayout from, VkPipelineStageFlags stage, VkAccessFlags access) {
  VkCommandBuffer commands = vk.frame->draw;
  int levels = closeup_levels(size);
  barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stage, access, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  if (levels > 1) {  // Everything they held is replaced, so their old layout doesn't matter.
    barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 1, (uint32_t)levels - 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  }
  for (int level = 1; level < levels; level++) {
    int larger = size >> (level - 1), smaller = size >> level;
    VkImageBlit blit = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)level - 1, 0, 1}, .srcOffsets = {{0, 0, 0}, {larger, larger, 1}},
                        .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)level, 0, 1}, .dstOffsets = {{0, 0, 0}, {smaller, smaller, 1}}};
    vkCmdBlitImage(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)level, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  }
  barrier(commands, image, VK_IMAGE_ASPECT_COLOR_BIT, 0, (uint32_t)levels, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  mark("shadow's smaller versions", size, size);
}

// Before a draw: a shadow it reads gets the smaller versions it was left without, unless
// the draw is the one that softens it, which reads it at its own size.
static void closeup_settle_levels(int count) {
  extern unsigned gx_used_maps;
  for (int map = 0; map < MAX_TEXTURE_MAPS; map++) {
    GxTexture *t = gx_used_maps & (1u << map) ? bindings[map].texture : 0;
    if (!t || !t->levels_owed) continue;
    if (t == closeup.copied && closeup.fresh && !closeup.waiting && !gx_between_replaying && softens_square(count)) return;
    t->levels_owed = 0;
    if (t->flat_view) continue;
    flush_run();
    closeup_pause();
    give_up_layer();
    leave_strip();
    end_pass();
    closeup_make_levels(t->image, t->width, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  }
}

// Takes a copy that belongs to the square, and learns which frames make one. 0 for any other.
static int closeup_copy(GxTexture *to, const GxRectangle *from, GxChannels channels) {
  if (!gx_shadow_size || gx_between_replaying) return 0;
  int one_value = channels.red == GX_CHANNEL_RED && channels.green == GX_CHANNEL_RED && channels.blue == GX_CHANNEL_RED && channels.alpha == GX_CHANNEL_RED;
  if (!closeup.waiting || !is_shadow_square(from) || !one_value) {
    closeup_give_up("another part of the picture was copied");
    if (is_shadow_square(from) && one_value && closeup.plain_frame == frame_serial && closeup.color.image) closeup.learned_frame = frame_serial;
    return 0;
  }
  give_up_layer();
  leave_strip();
  end_pass();
  VkCommandBuffer commands = vk.frame->draw;
  int size = closeup.size, levels = closeup_levels(size);
  ShadowPicture next;
  if (to->image && to->shadow_view && to->shadow_generation == closeup.generation) {
    next = (ShadowPicture){to->image, to->memory, to->shadow_view, to->view, to->shadow_framebuffer};
  } else {
    if (to->image) vk_retire(to->image, to->view, to->memory);
    retire_attachment(to);
    next = closeup_picture();
  }
  to->image = closeup.color.image;
  to->memory = closeup.color.memory;
  to->view = closeup.color.whole;
  to->shadow_view = closeup.color.view;
  to->shadow_framebuffer = closeup.color.framebuffer;
  to->shadow_generation = closeup.generation;
  closeup.color = next;
  to->width = to->height = size;
  to->levels = levels;
  to->channels = channels;
  to->flat_view = VK_NULL_HANDLE;
  to->owed = 0;
  to->depth = 0;
  // One that's only going to be softened isn't read any smaller.
  to->levels_owed = !closeup.softening && closeup.softened && levels > 1;
  if (to->levels_owed) {
    shadow_levels_owed = 1;
    barrier(commands, to->image, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    barrier(commands, to->image, VK_IMAGE_ASPECT_COLOR_BIT, 1, (uint32_t)levels - 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  } else {
    closeup_make_levels(to->image, size, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, COLOR_ATTACHMENT_STAGE, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  }
  closeup.softened = closeup.softening;
  closeup.softening = 0;
  to->written = 1;
  to->copied_frame = to->strip_frame = frame_serial;
  cover.recorded_anything_lasting = 1;
  closeup.waiting = closeup.fresh = 0;
  closeup.copied = to;
  closeup.copied_frame = closeup.learned_frame = frame_serial;
  gx_shadow_drawn = size;
  gx_between_aside = 1;
  return 1;
}

static void copy_color(GxTexture *to, const GxRectangle *from, int width, int height, GxChannels channels, int smooth) {
  flush_run();  // Strips gathered so far go first.
  if (closeup_copy(to, from, channels)) return;
  static int off = -1;
  if (off < 0) off = getenv("WII_RECOMP_KEEP_EMPTY_LAYERS") != 0;
  int step = empty_layer.step, usable = !off && !gx_between_replaying && !empty_layer.off && vk.samples == 1 && is_whole_picture(from) && width == EFB_WIDTH * EFB_SCALE && !smooth;
  if (step == LAYER_SIDE && usable && to != empty_layer.picture) {
    copy_from_side(to, from, width, height, channels);
    empty_layer.step = LAYER_SIDE_COPIED;
    empty_layer.layer = to;
    empty_layer.layer_channels = channels;
    return;
  }
  // The game sometimes ends a layer without laying it over, then copies the picture again.
  int back = step == LAYER_PICTURE_BACK || step == LAYER_DEPTH_COPIED || step == LAYER_DEPTH_CLEARED;
  if (usable && back && to == empty_layer.picture) {
    settle_layer(0);
    step = LAYER_IDLE;
  }
  if (usable && step == LAYER_IDLE) {
    empty_layer.step = LAYER_PICTURE_COPIED;
    empty_layer.picture = to;
    empty_layer.picture_channels = channels;
    empty_layer.from = *from;
    empty_layer.width = width;
    empty_layer.height = height;
    return;
  }
  if (usable && step == LAYER_CLEARED) {
    empty_layer.step = LAYER_EMPTY_COPIED;
    empty_layer.layer = to;
    empty_layer.layer_channels = channels;
    return;
  }
  if (from->y < VISIBLE_HEIGHT || holds(to)) give_up_layer();
  copy_color_now(to, from, width, height, channels, smooth);
}

static void copy_depth(GxTexture *to, const GxRectangle *from, int width, int height) {
  flush_run();  // Strips gathered so far go first.
  closeup_give_up("depth was copied");
  // Depth is never drawn apart, so its copies go on as asked.
  if (empty_layer.step == LAYER_SIDE && !holds(to)) {
    copy_depth_requested(to, from, width, height);
    return;
  }
  if (empty_layer.step == LAYER_PICTURE_BACK && is_whole_picture(from)) {
    empty_layer.step = LAYER_DEPTH_COPIED;
    empty_layer.depth = to;
    empty_layer.depth_width = width;
    empty_layer.depth_height = height;
    return;
  }
  if (from->y < VISIBLE_HEIGHT || holds(to)) give_up_layer();
  copy_depth_requested(to, from, width, height);
}

static void clear(const GxClear *c) {
  flush_run();  // Strips gathered so far go first.
  closeup_note_clear(c);
  int step = empty_layer.step, whole = is_whole_picture(&c->area);
  int color = whole && c->color_write && c->alpha_write && !c->depth_write && c->color[3] == 0;
  if (color && (step == LAYER_PICTURE_COPIED || step == LAYER_EMPTY_COPIED)) {
    empty_layer.clears[step == LAYER_EMPTY_COPIED] = *c;
    empty_layer.step = step + 1;
    return;
  }
  // While drawing apart, a clear in the picture clears the side picture and shared depth.
  if (step == LAYER_SIDE && c->area.y + c->area.height <= VISIBLE_HEIGHT) {
    clear_now(c);
    return;
  }
  if (step == LAYER_SIDE_COPIED && whole && c->color_write && c->alpha_write && !c->depth_write) {
    empty_layer.clears[1] = *c;
    empty_layer.step = LAYER_SIDE_CLEARED;
    return;
  }
  if (step == LAYER_DEPTH_COPIED && whole && c->depth_write && !c->color_write && !c->alpha_write) {
    empty_layer.clears[2] = *c;
    empty_layer.step = LAYER_DEPTH_CLEARED;
    return;
  }
  if (c->area.y < VISIBLE_HEIGHT) give_up_layer();
  clear_now(c);
}

// Reading back. Each read takes a slot of host memory, in turn, and is copied in by the
// card in order with everything else; a ticket names the slot and its turn.
// A copy's read waits to be recorded until the frame's commands end (record_reads), so
// it never ends a pass or a held-back layer early, which a tile-based chip pays for twice.
enum { READ_SLOTS = 256 };
static struct {
  Ring ring;
  unsigned ticket;
  uint32_t serial;
  int frame_index, width, height, on_processor;  // On the processor: worked out here, with no card.
  GxTexture *waiting;  // A copy's texture, still to be recorded.
  int smooth, failed;
  uint8_t *processor;
  size_t processor_size;
} reads[READ_SLOTS];
static unsigned next_ticket = 1;
static int reads_waiting;  // Some read is still to be recorded.

static int read_slot(size_t bytes) {
  int slot = (int)(next_ticket % READ_SLOTS);
  Ring *ring = &reads[slot].ring;
  // Each is used again only after every other, by then long finished, so a bigger read
  // replaces it at once but for the rare case of the card still being on it.
  if (ring->buffer && ring->size < bytes) {
    if (reads[slot].serial > finished_batch) vkQueueWaitIdle(vk.queue);
    vkDestroyBuffer(vk.device, ring->buffer, 0);
    vkFreeMemory(vk.device, ring->memory, 0);
    ring->buffer = VK_NULL_HANDLE;
  }
  if (!ring->buffer) *ring = vk_create_read_ring(bytes);
  reads[slot].ticket = next_ticket++;
  reads[slot].serial = batch;
  reads[slot].frame_index = (int)(vk.frame - vk.frames);
  reads[slot].on_processor = 0;
  reads[slot].waiting = 0;
  reads[slot].failed = 0;
  return slot;
}

static void to_host(VkCommandBuffer commands) {
  VkMemoryBarrier to_host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host, 0, 0, 0, 0);
}

// The picture as the game thinks of it: any layer held back is settled, and the read
// goes where the scene's commands are, which run after the strip's.
static void ready_to_read(void) {
  give_up_layer();
  leave_strip();
  end_pass();
}

// Images at the Wii's own size, color and depth, that what's read back is shrunk into
// first, as the processor then reads a quarter as much or less.
static VkImage small[2];
static VkDeviceMemory small_memory[2];

static VkImage small_image(int depth) {
  if (!small[depth]) {
    vk_create_image(depth ? DEPTH_FORMAT : COLOR_FORMAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, EFB_WIDTH, EFB_HEIGHT, 1,
                    &small[depth], &small_memory[depth]);
  }
  return small[depth];
}

// Shrinks the source's area into the small image, from a source ready to be read, and
// leaves the small image ready to be read.
enum { SMOOTH_CONVERTS = 2 };  // For smooth, when the source is in another format, which only a blit can change.
static void shrink(VkCommandBuffer commands, VkImage source, int depth, const VkOffset3D from[2], int width, int height, int smooth) {
  VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  VkImage to = small_image(depth);
  barrier(commands, to, aspect, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkImageBlit blit = {.srcSubresource = {aspect, 0, 0, 1}, .srcOffsets = {from[0], from[1]}, .dstSubresource = {aspect, 0, 0, 1},
                      .dstOffsets = {{0, 0, 0}, {width, height, 1}}};
  if (same_size(&blit) && smooth != SMOOTH_CONVERTS) {
    vkCmdCopyImage(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                   &(VkImageCopy){blit.srcSubresource, blit.srcOffsets[0], blit.dstSubresource, blit.dstOffsets[0], blit_extent(&blit)});
  } else {
    vkCmdBlitImage(commands, source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                   smooth && !depth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
  }
  barrier(commands, to, aspect, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
}

static unsigned read_texture(GxTexture *t, int width, int height, int smooth) {
  flush_run();  // Strips gathered so far go first.
  if (width <= 0 || height <= 0 || width > EFB_WIDTH || height > EFB_HEIGHT) return 0;
  if (t->owed && !holds(t)) return 0;  // Its copy was left out, as nothing on screen would show it.
  if (t->flat_view) {
    // One value everywhere, known here without the card.
    int bytes = width * height * BYTES_PER_PIXEL, slot = (int)(next_ticket % READ_SLOTS);
    if ((size_t)bytes > reads[slot].processor_size) reads[slot].processor = realloc(reads[slot].processor, reads[slot].processor_size = (size_t)bytes);
    uint8_t value[BYTES_PER_PIXEL];
    if (t->flat.depth) memcpy(value, &t->flat.value[0], sizeof(float));
    else for (int i = 0; i < BYTES_PER_PIXEL; i++) value[i] = (uint8_t)lroundf(fminf(fmaxf(t->flat.value[i], 0), 1) * 255);
    for (int i = 0; i < bytes; i += BYTES_PER_PIXEL) memcpy(reads[slot].processor + i, value, BYTES_PER_PIXEL);
    reads[slot].ticket = next_ticket++;
    reads[slot].on_processor = 1;
    reads[slot].waiting = 0;
    reads[slot].failed = 0;
    reads[slot].width = width, reads[slot].height = height;
    return reads[slot].ticket;
  }
  if (!t->image || !t->written) return 0;
  int slot = read_slot((size_t)width * (size_t)height * BYTES_PER_PIXEL);
  reads[slot].width = width, reads[slot].height = height;
  reads[slot].waiting = t;
  reads[slot].smooth = smooth;
  reads_waiting = 1;
  return reads[slot].ticket;
}

// Records one waiting read, outside any pass, where the scene's commands are.
static void record_read(int slot) {
  GxTexture *t = reads[slot].waiting;
  int width = reads[slot].width, height = reads[slot].height, smooth = reads[slot].smooth;
  reads[slot].waiting = 0;
  if (t->owed || t->flat_view || !t->image || !t->written) {  // Left out after all, or since replaced.
    reads[slot].failed = 1;
    return;
  }
  VkCommandBuffer commands = vk.frame->draw;
  VkImageAspectFlags aspect = t->depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  barrier(commands, t->image, aspect, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | COLOR_ATTACHMENT_STAGE,
          VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  const VkOffset3D whole[2] = {{0, 0, 0}, {t->width, t->height, 1}};
  shrink(commands, t->image, t->depth, whole, width, height, t->shadow_view ? SMOOTH_CONVERTS : smooth);
  barrier(commands, t->image, aspect, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
  VkBufferImageCopy region = {.imageSubresource = {aspect, 0, 0, 1}, .imageExtent = {(uint32_t)width, (uint32_t)height, 1}};
  vkCmdCopyImageToBuffer(commands, small_image(t->depth), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, reads[slot].ring.buffer, 1, &region);
  to_host(commands);
  mark("read a copy back", width, height);
}


// Every waiting read, just before the commands are sent. A copy a held-back layer still
// owes is made first.
static void record_reads(void) {
  flush_run();
  if (!reads_waiting) return;
  reads_waiting = 0;
  for (int slot = 0; slot < READ_SLOTS; slot++) {
    if (reads[slot].waiting && holds(reads[slot].waiting)) settle_layer(reads[slot].waiting == empty_layer.picture ? 2 : 1);
  }
  leave_strip();
  end_pass();
  for (int slot = 0; slot < READ_SLOTS; slot++) {
    if (reads[slot].waiting) record_read(slot);
  }
}

static const void *read_finish(unsigned ticket, int *width, int *height);
static unsigned read_picture(int depth, const GxRectangle *area);

// WII_RECOMP_EARLY_READ_CHECK=1 makes each read again where it would have been, waiting
// for it, says if the two differ, and answers with the second.
static unsigned check_early_read(unsigned early, int depth, const GxRectangle *area) {
  static uint8_t kept[EFB_WIDTH * EFB_HEIGHT * BYTES_PER_PIXEL];
  static unsigned checked, differed;
  int width = 0, height = 0;
  const uint8_t *bytes = read_finish(early, &width, &height);
  size_t size = (size_t)width * (size_t)height * BYTES_PER_PIXEL;
  if (bytes) memcpy(kept, bytes, size);
  unsigned ticket = read_picture(depth, area);
  const uint8_t *now = ticket ? read_finish(ticket, &width, &height) : 0;
  checked++;
  if (!bytes || !now || memcmp(kept, now, size)) differed++, fprintf(stderr, "peek: a read made early differs from one made now, in frame %u\n", frame_serial);
  if (checked % 600 == 0) fprintf(stderr, "peek: %u reads made early checked, %u differed\n", checked, differed);
  return ticket;
}

static void early_read_unused(void) {
  if (++early_read.unused < 30) return;
  early_read.off = 1;
  fprintf(stderr, "peek: reads made early went unused 30 times in a row, so they stop\n");
}

// The picture at the Wii's own size, through an image of that size the picture is scaled into.
static unsigned read_picture(int depth, const GxRectangle *area) {
  flush_run();  // Strips gathered so far go first.
  if (early_read.ticket) {
    unsigned ticket = early_read.ticket;
    early_read.ticket = 0;
    if (depth == early_read.depth && depth_version == early_read.version && !memcmp(area, &early_read.area, sizeof *area)
        && reads[ticket % READ_SLOTS].ticket == ticket) {
      static int told, check = -1;
      if (!told++) fprintf(stderr, "peek: a read as the frame begins was made early, where depth stopped changing\n");
      early_read.unused = 0;
      if (check < 0) check = getenv("WII_RECOMP_EARLY_READ_CHECK") != 0;
      return check ? check_early_read(ticket, depth, area) : ticket;
    }
    early_read_unused();
  }
  if (area->width <= 0 || area->height <= 0 || area->width > EFB_WIDTH || area->height > EFB_HEIGHT) return 0;
  ready_to_read();
  VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  VkCommandBuffer commands = vk.frame->draw;
  VkImage picture = depth ? vk.efb_depth : vk.efb_color;
  if (depth) efb_depth_to_source(commands);
  else efb_color_to_source(commands, area);
  VkOffset3D source[2], target[2];
  blit_areas(area, area->width, area->height, source, target);
  shrink(commands, picture, depth, source, area->width, area->height, 0);
  if (depth) efb_depth_to_target(commands);
  else efb_color_to_target(commands);
  int slot = read_slot((size_t)area->width * (size_t)area->height * BYTES_PER_PIXEL);
  reads[slot].width = area->width, reads[slot].height = area->height;
  VkBufferImageCopy region = {.imageSubresource = {aspect, 0, 0, 1}, .imageExtent = {(uint32_t)area->width, (uint32_t)area->height, 1}};
  vkCmdCopyImageToBuffer(commands, small_image(depth), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, reads[slot].ring.buffer, 1, &region);
  to_host(commands);
  mark("read the picture back", area->width, area->height);
  return reads[slot].ticket;
}

static void expect_read(int depth, const GxRectangle *area) {
  static int off = -1;  // WII_RECOMP_NO_EARLY_READ, for measuring.
  if (off < 0) off = getenv("WII_RECOMP_NO_EARLY_READ") != 0;
  if (!depth || early_read.off || off) return;  // Color changes with nearly every draw.
  early_read.armed_frame = frame_serial + 1;
  early_read.depth = depth;
  early_read.area = *area;
}

static int early_read_due(void) {
  if (gx_between_replaying) return 0;
  return early_read.armed_frame == frame_serial + 1 && early_read.changes == early_read.last_changes && !state_in_use.depth_write && !in_strip
         && !side.on && empty_layer.step == LAYER_IDLE;
}

static void make_early_read(int count) {
  early_read.armed_frame = 0;
  if (early_read.ticket) early_read.ticket = 0, early_read_unused();
  unsigned ticket = read_picture(early_read.depth, &early_read.area);
  if (!ticket) return;
  early_read.ticket = ticket, early_read.version = depth_version;
  send_during_draw(count);
}

static void note_finished(int frame_index) {
  if (sent_batch[frame_index] > finished_batch) finished_batch = sent_batch[frame_index];
}

static int read_ready(unsigned ticket) {
  int slot = (int)(ticket % READ_SLOTS);
  if (reads[slot].ticket != ticket) return 0;
  if (reads[slot].on_processor || reads[slot].serial <= finished_batch) return 1;
  if (reads[slot].serial == batch) return 0;  // Not sent yet.
  Frame *frame = &vk.frames[reads[slot].frame_index];
  if (frame->submitted && vkGetFenceStatus(vk.device, frame->fence) == VK_SUCCESS) note_finished(reads[slot].frame_index);
  return reads[slot].serial <= finished_batch;
}

static const void *read_finish(unsigned ticket, int *width, int *height) {
  flush_run();  // Strips gathered so far go first.
  int slot = (int)(ticket % READ_SLOTS);
  if (reads[slot].ticket != ticket) return 0;
  if (!read_ready(ticket)) {
    gx_stats.waited_reads++;
    if (reads[slot].serial == batch) {
      TIMELINE_BEGIN("waiting for a read back");
      finish_commands();  // Sends everything so far and waits for it.
      TIMELINE_END("waiting for a read back");
    } else {
      vk_check(vkWaitForFences(vk.device, 1, &vk.frames[reads[slot].frame_index].fence, VK_TRUE, UINT64_MAX), "waiting for a read back");
      note_finished(reads[slot].frame_index);
    }
  }
  if (reads[slot].failed) return 0;
  *width = reads[slot].width, *height = reads[slot].height;
  return reads[slot].on_processor ? reads[slot].processor : reads[slot].ring.mapped;
}

// A poke sets the game's pixels, as many of the picture's as cover them, from staging memory.
static void poke(int depth, int x, int y, int pixels, uint32_t rgba, float depth_value) {
  flush_run();  // Strips gathered so far go first.
  ready_to_read();
  int left = x * EFB_SCALE, top = y * EFB_SCALE, width = (x + pixels) * EFB_SCALE - left, height = (y + 1) * EFB_SCALE - top;
  if (vk.samples > 1) {  // Memory can't be copied into several samples, but a clear fills them all.
    const GxRectangle asked = {x, y, pixels, 1};
    VkRect2D area = clip_to_efb(&asked);
    if (!area.extent.width || !area.extent.height) return;
    next_work_uses_depth = depth;
    if (depth && pass_open && pass_depthless) end_pass();
    begin_pass(&area);
    next_work_uses_depth = 0;
    VkClearAttachment fill = {.aspectMask = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, .colorAttachment = 0};
    if (depth) fill.clearValue.depthStencil.depth = depth_value;
    else for (int i = 0; i < BYTES_PER_PIXEL; i++) fill.clearValue.color.float32[i] = (float)(rgba >> (i * 8) & 255) / 255;
    vkCmdClearAttachments(vk.frame->draw, 1, &fill, 1, &(VkClearRect){area, 0, 1});
    if (depth) depth_touched(depth_use.number), flat_depth.known = 0, early_depth_changed(), depth_changed();
    newest_copy.frame = 0;
    return;
  }
  VkDeviceSize bytes = (VkDeviceSize)width * (VkDeviceSize)height * BYTES_PER_PIXEL;
  VkDeviceSize at = take_room(&vk.frame->staging, bytes, BYTES_PER_PIXEL);
  if (at == (VkDeviceSize)-1) {
    finish_commands();
    at = take_room(&vk.frame->staging, bytes, BYTES_PER_PIXEL);
  }
  uint32_t value = rgba;
  if (depth) memcpy(&value, &depth_value, sizeof value);
  for (VkDeviceSize i = 0; i < bytes; i += BYTES_PER_PIXEL) memcpy(vk.frame->staging.mapped + at + i, &value, sizeof value);
  VkCommandBuffer commands = vk.frame->draw;
  VkImage picture = depth ? vk.efb_depth : vk.efb_color;
  VkImageAspectFlags aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
  VkImageLayout picture_layout = depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkPipelineStageFlags picture_stage = depth ? DEPTH_ATTACHMENT_STAGE : COLOR_ATTACHMENT_STAGE;
  VkAccessFlags picture_access = depth ? DEPTH_ATTACHMENT_ACCESS : COLOR_ATTACHMENT_ACCESS;
  barrier(commands, picture, aspect, 0, 1, picture_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, picture_stage, picture_access, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
  VkBufferImageCopy region = {.bufferOffset = at, .imageSubresource = {aspect, 0, 0, 1}, .imageOffset = {left, top, 0}, .imageExtent = {(uint32_t)width, (uint32_t)height, 1}};
  vkCmdCopyBufferToImage(commands, vk.frame->staging.buffer, picture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
  barrier(commands, picture, aspect, 0, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, picture_layout, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, picture_stage, picture_access);
  if (depth) {
    flat_depth.known = 0;
    early_depth_changed();
    depth_changed();
  }
  newest_copy.frame = 0;
}

// The game sets the bounding box between draws, so the values go in with the commands.
static int bounding_box_set(int first, int a, int b) {
  flush_run();  // Strips gathered so far go first.
  if (!box.set) return 0;
  leave_strip();
  end_pass();
  int32_t values[2] = {a, b};
  VkCommandBuffer commands = vk.frame->draw;
  VkMemoryBarrier before = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &before, 0, 0, 0, 0);
  vkCmdUpdateBuffer(commands, box.ring.buffer, (VkDeviceSize)first * sizeof(int32_t), sizeof values, values);
  VkMemoryBarrier after = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                           .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
  vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &after, 0, 0, 0, 0);
  return 1;
}

static void bounding_box_get(int values[4]) {
  flush_run();  // Strips gathered so far go first.
  leave_strip();
  end_pass();
  VkMemoryBarrier to_host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                             .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
  vkCmdPipelineBarrier(vk.frame->draw, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &to_host, 0, 0, 0, 0);
  TIMELINE_BEGIN("waiting for the bounding box");
  finish_commands();
  TIMELINE_END("waiting for the bounding box");
  memcpy(values, box.ring.mapped, 4 * sizeof(int32_t));
}

const GxBackend gx_backend_vulkan = {
  .name = "vulkan",
  .window_prepare = window_prepare,
  .window_ready = window_ready,
  .start = start,
  .stage_compile = vk_stage_compile,
  .shader_link = vk_shader_link,
  .stages_prepare = vk_stages_prepare,
  .pipeline_prepare = vk_pipeline_prepare,
  .pipelines_prepare = vk_pipelines_prepare,
  .shader_use = shader_use,
  .constants_send = constants_send,
  .render_state = render_state,
  .viewport = viewport,
  .scissor = scissor,
  .texture_create = texture_create,
  .texture_upload = upload_pixels,
  .texture_bind = texture_bind,
  .vertices_send = vertices_send,
  .draw = draw,
  .clear = clear,
  .copy_color = copy_color,
  .copy_depth = copy_depth,
  .present = present,
  .show_held = show_held,
  .read_texture = read_texture,
  .read_picture = read_picture,
  .expect_read = expect_read,
  .read_ready = read_ready,
  .read_finish = read_finish,
  .poke = poke,
  .bounding_box_set = bounding_box_set,
  .bounding_box_get = bounding_box_get,
};
