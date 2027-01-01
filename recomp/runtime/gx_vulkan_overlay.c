// The console's own picture over the game's in the window, for the video menu
// (video_menu.c, gx_vulkan.h). The menu draws it on the processor; here it is copied to an
// image when it changes and laid over the window's picture with one triangle that covers
// the window, its pixels blended by their alpha. The window's pictures are otherwise only
// written by copies, so this is the one draw on them, in a render pass of its own.
#include <shaderc/shaderc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gx_vulkan.h"
#include "video_menu.h"

static const char vertex_text[] =
  "#version 450\n"
  "layout(location = 0) out vec2 place;\n"
  "void main() {\n"
  "  vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
  "  place = corner;\n"
  "  gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
  "}\n";

static const char fragment_text[] =
  "#version 450\n"
  "layout(location = 0) in vec2 place;\n"
  "layout(location = 0) out vec4 color;\n"
  "layout(set = 0, binding = 0) uniform sampler2D overlay;\n"
  "void main() { color = texture(overlay, place); }\n";

static struct {
  int failed;
  VkFormat format;  // Of the window's pictures, which the pass and pipeline are made for.
  VkRenderPass pass;
  VkDescriptorSetLayout set_layout;
  VkPipelineLayout layout;
  VkPipeline pipeline;
  VkDescriptorPool pool;
  VkDescriptorSet set;
  VkSampler sampler;
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
  int width, height, image_written;
  struct { Ring ring; Frame *frame; unsigned turn; } staging[FRAMES_IN_FLIGHT + 1];
  VkImageView *views;
  VkFramebuffer *framebuffers;
  uint32_t count;
} ov;

static VkShaderModule compile(shaderc_compiler_t compiler, const char *text, shaderc_shader_kind kind) {
  shaderc_compilation_result_t result = shaderc_compile_into_spv(compiler, text, strlen(text), kind, "overlay", "main", 0);
  VkShaderModule module = VK_NULL_HANDLE;
  if (shaderc_result_get_compilation_status(result) == shaderc_compilation_status_success) {
    VkShaderModuleCreateInfo info = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = shaderc_result_get_length(result),
                                     .pCode = (const uint32_t *)shaderc_result_get_bytes(result)};
    vk_check(vkCreateShaderModule(vk.device, &info, 0, &module), "creating a shader");
  } else {
    fprintf(stderr, "overlay: shader: %s\n", shaderc_result_get_error_message(result));
  }
  shaderc_result_release(result);
  return module;
}

static int create_pipeline(void);

// Made as soon as there's a window to show pictures in, so the menu knows it can be drawn.
static void prepare(void) {
  if (ov.pipeline || ov.failed || !vk.swap_drawable) return;
  if (create_pipeline()) video_menu_can_draw();
  else ov.failed = 1;
}

static int create_pipeline(void) {
  VkAttachmentDescription attachment = {.format = vk.swap_format, .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                                        .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                        .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR};
  VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkSubpassDescription subpass = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &reference};
  VkSubpassDependency after = {.srcSubpass = 0, .dstSubpass = VK_SUBPASS_EXTERNAL, .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                               .dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT};
  VkRenderPassCreateInfo pass = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &attachment,
                                 .subpassCount = 1, .pSubpasses = &subpass, .dependencyCount = 1, .pDependencies = &after};
  vk_check(vkCreateRenderPass(vk.device, &pass, 0, &ov.pass), "creating the overlay's render pass");

  VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, 0};
  VkDescriptorSetLayoutCreateInfo set_layout = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &binding};
  vk_check(vkCreateDescriptorSetLayout(vk.device, &set_layout, 0, &ov.set_layout), "creating the overlay's set layout");
  VkPipelineLayoutCreateInfo layout = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &ov.set_layout};
  vk_check(vkCreatePipelineLayout(vk.device, &layout, 0, &ov.layout), "creating the overlay's pipeline layout");
  VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
  VkDescriptorPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &size};
  vk_check(vkCreateDescriptorPool(vk.device, &pool, 0, &ov.pool), "creating the overlay's descriptor pool");
  VkDescriptorSetAllocateInfo allocate = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = ov.pool, .descriptorSetCount = 1,
                                          .pSetLayouts = &ov.set_layout};
  vk_check(vkAllocateDescriptorSets(vk.device, &allocate, &ov.set), "allocating the overlay's set");
  VkSamplerCreateInfo sampler = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
                                 .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                 .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .maxLod = 0};
  vk_check(vkCreateSampler(vk.device, &sampler, 0, &ov.sampler), "creating the overlay's sampler");

  shaderc_compiler_t compiler = shaderc_compiler_initialize();
  VkShaderModule vertex = compile(compiler, vertex_text, shaderc_vertex_shader);
  VkShaderModule fragment = compile(compiler, fragment_text, shaderc_fragment_shader);
  shaderc_compiler_release(compiler);
  if (!vertex || !fragment) return 0;
  VkPipelineShaderStageCreateInfo stages[2] = {
    {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = vertex, .pName = "main"},
    {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fragment, .pName = "main"},
  };
  VkPipelineVertexInputStateCreateInfo input = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo assembly = {.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
                                                     .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  VkPipelineViewportStateCreateInfo viewport = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
  VkPipelineRasterizationStateCreateInfo raster = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
                                                   .cullMode = VK_CULL_MODE_NONE, .lineWidth = 1};
  VkPipelineMultisampleStateCreateInfo multisample = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
                                                      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
  // The menu's pixels are premultiplied by their alpha.
  VkPipelineColorBlendAttachmentState blend = {.blendEnable = VK_TRUE, .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
                                               .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, .colorBlendOp = VK_BLEND_OP_ADD,
                                               .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                               .alphaBlendOp = VK_BLEND_OP_ADD, .colorWriteMask = 0xf};
  VkPipelineColorBlendStateCreateInfo blending = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1,
                                                  .pAttachments = &blend};
  VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2,
                                              .pDynamicStates = dynamic_states};
  VkGraphicsPipelineCreateInfo info = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = stages,
                                       .pVertexInputState = &input, .pInputAssemblyState = &assembly, .pViewportState = &viewport,
                                       .pRasterizationState = &raster, .pMultisampleState = &multisample, .pColorBlendState = &blending,
                                       .pDynamicState = &dynamic, .layout = ov.layout, .renderPass = ov.pass};
  vk_check(vkCreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &info, 0, &ov.pipeline), "creating the overlay's pipeline");
  vkDestroyShaderModule(vk.device, vertex, 0);
  vkDestroyShaderModule(vk.device, fragment, 0);
  ov.format = vk.swap_format;
  fprintf(stderr, "overlay: ready for window pictures of format %d\n", (int)ov.format);
  return 1;
}

void vk_overlay_forget_swapchain(void) {
  for (uint32_t i = 0; i < ov.count; i++) {
    vkDestroyFramebuffer(vk.device, ov.framebuffers[i], 0);
    vkDestroyImageView(vk.device, ov.views[i], 0);
  }
  free(ov.views);
  free(ov.framebuffers);
  ov.views = 0;
  ov.framebuffers = 0;
  ov.count = 0;
}

static void create_framebuffers(void) {
  ov.count = vk.swap_count;
  ov.views = calloc(ov.count, sizeof *ov.views);
  ov.framebuffers = calloc(ov.count, sizeof *ov.framebuffers);
  VkComponentMapping same = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  for (uint32_t i = 0; i < ov.count; i++) {
    ov.views[i] = vk_create_view(vk.swap_images[i], vk.swap_format, VK_IMAGE_ASPECT_COLOR_BIT, 1, same);
    VkFramebufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = ov.pass, .attachmentCount = 1,
                                    .pAttachments = &ov.views[i], .width = vk.swap_extent.width, .height = vk.swap_extent.height, .layers = 1};
    vk_check(vkCreateFramebuffer(vk.device, &info, 0, &ov.framebuffers[i]), "creating the overlay's framebuffer");
  }
}

// The image the menu's picture is copied to, at its size.
static void create_image(int width, int height) {
  vkDeviceWaitIdle(vk.device);
  if (ov.image) {
    vkDestroyImageView(vk.device, ov.view, 0);
    vkDestroyImage(vk.device, ov.image, 0);
    vkFreeMemory(vk.device, ov.memory, 0);
    for (int i = 0; i < FRAMES_IN_FLIGHT + 1 && ov.staging[i].ring.buffer; i++) {
      vkDestroyBuffer(vk.device, ov.staging[i].ring.buffer, 0);
      vkFreeMemory(vk.device, ov.staging[i].ring.memory, 0);
    }
    memset(ov.staging, 0, sizeof ov.staging);
  }
  vk_create_image(COLOR_FORMAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, (uint32_t)width, (uint32_t)height, 1, &ov.image, &ov.memory);
  VkComponentMapping same = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
  ov.view = vk_create_view(ov.image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, same);
  ov.width = width;
  ov.height = height;
  ov.image_written = 0;
  VkDescriptorImageInfo image = {.sampler = ov.sampler, .imageView = ov.view, .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = ov.set, .dstBinding = 0, .descriptorCount = 1,
                                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &image};
  vkUpdateDescriptorSets(vk.device, 1, &write, 0, 0);
}

// A buffer for the menu's picture to go through that no picture still on its way reads. What
// changes now and then always finds the first one free; what changes every frame, as the
// loading screen, takes turns among a few, so nothing waits for the card.
static uint8_t *take_staging(VkBuffer *buffer) {
  int i = 0;
  for (; i < FRAMES_IN_FLIGHT + 1 && ov.staging[i].ring.buffer; i++) {
    if (ov.staging[i].frame->turns != ov.staging[i].turn) break;
  }
  if (i == FRAMES_IN_FLIGHT + 1) vkDeviceWaitIdle(vk.device), i = 0;
  if (!ov.staging[i].ring.buffer) ov.staging[i].ring = vk_create_ring((VkDeviceSize)ov.width * ov.height * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  ov.staging[i].frame = vk.frame;
  ov.staging[i].turn = vk.frame->turns;
  *buffer = ov.staging[i].ring.buffer;
  return ov.staging[i].ring.mapped;
}

static void image_barrier(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags before, VkAccessFlags after,
                          VkPipelineStageFlags wait, VkPipelineStageFlags block) {
  VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = before, .dstAccessMask = after, .oldLayout = from,
                                  .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                  .image = image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  vkCmdPipelineBarrier(commands, wait, block, 0, 0, 0, 0, 0, 1, &barrier);
}

int vk_overlay_draw(VkCommandBuffer commands, uint32_t image_index) {
  prepare();
  if (ov.failed || !vk.swap_drawable) return 0;
  int changed = 0;
  int left, top, across, height;
  video_settings_area((int)vk.swap_extent.width, (int)vk.swap_extent.height, &left, &top, &across, &height);
  const UiCanvas *canvas = video_menu_overlay(across, height, &changed);
  if (!canvas || !canvas->pixels) return 0;
  if (ov.format != vk.swap_format) {
    fprintf(stderr, "overlay: the window's pictures changed format; the menu isn't drawn\n");
    ov.failed = 1;
    return 0;
  }
  if (!ov.count) create_framebuffers();
  if (ov.width != canvas->width || ov.height != canvas->height) { create_image(canvas->width, canvas->height); changed = 1; }
  if (changed || !ov.image_written) {
    // Pictures earlier in flight may still read the image: the card itself finishes with them
    // before it writes the new one.
    VkBuffer staging;
    memcpy(take_staging(&staging), canvas->pixels, (size_t)canvas->width * canvas->height * 4);
    image_barrier(commands, ov.image, ov.image_written ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy region = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                .imageExtent = {(uint32_t)canvas->width, (uint32_t)canvas->height, 1}};
    vkCmdCopyBufferToImage(commands, staging, ov.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    image_barrier(commands, ov.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    ov.image_written = 1;
  }
  image_barrier(commands, vk.swap_images[image_index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
  VkRenderPassBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = ov.pass, .framebuffer = ov.framebuffers[image_index],
                                 .renderArea = {{0, 0}, vk.swap_extent}};
  vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport viewport = {(float)left, (float)top, (float)across, (float)height, 0, 1};
  VkRect2D scissor = {{left, top}, {(uint32_t)across, (uint32_t)height}};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  vkCmdSetScissor(commands, 0, 1, &scissor);
  vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, ov.pipeline);
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, ov.layout, 0, 1, &ov.set, 0, 0);
  vkCmdDraw(commands, 3, 1, 0, 0);
  vkCmdEndRenderPass(commands);
  return 1;
}
