// What the video menu's picture settings do (video_menu.c): the game's finished picture is
// copied to an image, and drawn from it to the window by one triangle whose shader smooths
// its edges, sharpens it, changes its brightness, contrast and saturation and darkens lines
// across it, inside the part of the window its shape leaves. With every setting as it
// starts, none of this runs and the picture is copied to the window as always.
//
// The same pass draws Sonic Unleashed's modern boost shock wave (boost_sound.c) while it runs:
// a glass ball bursts out from Sonic, swelling to past the screen's edges in under half a
// second, bending the picture behind its rim and magnifying it inside, with a pale blue
// light on the rim and a blue glow at the start. It is a recreation after the Xbox 360's, not
// a copy: that one is the game's own effect, and this one is worked out here.
#include <shaderc/shaderc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boost_sound.h"
#include "gx_vulkan.h"
#include "super_sonic.h"
#include "video_menu.h"

static const char vertex_text[] =
  "#version 450\n"
  "layout(location = 0) out vec2 place;\n"
  "void main() {\n"
  "  vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
  "  place = corner;\n"
  "  gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);\n"
  "}\n";

// Edges are smoothed as in Timothy Lottes's FXAA, in its short form: along the edge that the
// brightness of the four corners around a pixel shows.
#define WAVE_SECONDS "0.45"  // BOOST_WAVE_MILLISECONDS, as the shader reads it.
// Where the shock wave starts, as parts of the picture: Sonic, as the camera follows him.
static const float wave_middle[2] = {0.5f, 0.6f};

static const char fragment_text[] =
  "#version 450\n"
  "layout(location = 0) in vec2 place;\n"
  "layout(location = 0) out vec4 color;\n"
  "layout(set = 0, binding = 0) uniform sampler2D picture;\n"
  "layout(push_constant) uniform Settings { vec2 texel; float smoothing, sharpness, brightness, contrast, saturation, lines;\n"
  "  float wave_age, wave_x, wave_y, aspect, gold; } s;\n"
  "const vec3 LUMA = vec3(0.299, 0.587, 0.114);\n"
  "vec2 base;\n"  // Where the picture is read for this pixel: moved by the shock wave.
  "vec3 at(vec2 offset) { return texture(picture, base + offset * s.texel).rgb; }\n"
  // The shock wave, in screen heights from its middle. A ball of glass forms around Sonic in
  // a few hundredths of a second, magnifying what is behind it, with a blue glow; then its rim
  // swells to past the screen's edges, slowing as it goes and fading, bending the picture
  // across its width as the edge of a lens does. The HUD's corners (the timer at the top
  // left, the rings and the gauge at the bottom left) are left alone, as the HUD is drawn
  // over the wave on the Xbox 360. Returns the light it adds; sets base, and how far the rim
  // spreads the colours apart.
  "const float WAVE_SECONDS = " WAVE_SECONDS ";\n"
  "float spread = 0.0; vec2 outward = vec2(0.0);\n"
  "vec3 wave() {\n"
  "  base = place;\n"
  "  if (s.wave_age < 0.0) return vec3(0.0);\n"
  "  float t = clamp(s.wave_age / WAVE_SECONDS, 0.0, 1.0);\n"
  "  float g = max(0.0, (t - 0.12) / 0.88);\n"  // How far the swelling has got.
  "  float radius = 0.2 * min(1.0, t / 0.08) + 1.45 * (1.0 - pow(1.0 - g, 2.2));\n"
  "  float fade = pow(1.0 - g, 1.5), width = 0.04 + 0.12 * g, ball = 1.0 - smoothstep(0.08, 0.3, t);\n"
  "  vec2 d = place - vec2(s.wave_x, s.wave_y); d.x *= s.aspect;\n"
  "  float r = length(d);\n"
  "  outward = r > 1e-5 ? d / r : vec2(0.0);\n"
  "  float x = (r - radius) / width, rim = exp(-x * x);\n"
  "  float inside = r < radius ? 1.0 - (r / radius) * (r / radius) : 0.0;\n"
  "  float hud = max(smoothstep(0.50, 0.44, place.x) * smoothstep(0.76, 0.80, place.y), smoothstep(0.36, 0.30, place.x) * smoothstep(0.31, 0.27, place.y));\n"
  "  rim *= 1.0 - hud; inside *= 1.0 - hud;\n"
  "  vec2 move = outward * (x * rim * 0.07 * fade) - d * (inside * 0.5 * ball);\n"
  "  move.x /= s.aspect;\n"
  "  base = place - move;\n"
  "  spread = rim * fade * 0.006;\n"
  // Blue, and gold for the one with Super Sonic's looks.
  "  return mix(vec3(0.70, 0.88, 1.0), vec3(1.0, 0.86, 0.45), s.gold) * (rim * fade * 0.35) + mix(vec3(0.15, 0.45, 1.0), vec3(1.0, 0.72, 0.12), s.gold) * (inside * ball * 0.5);\n"
  "}\n"
  "vec3 smoothed(vec3 middle) {\n"
  "  float nw = dot(at(vec2(-1, -1)), LUMA), ne = dot(at(vec2(1, -1)), LUMA), sw = dot(at(vec2(-1, 1)), LUMA), se = dot(at(vec2(1, 1)), LUMA);\n"
  "  float m = dot(middle, LUMA), least = min(m, min(min(nw, ne), min(sw, se))), most = max(m, max(max(nw, ne), max(sw, se)));\n"
  "  if (most - least < max(0.031, most * 0.125)) return middle;\n"
  "  vec2 along = vec2(sw + se - nw - ne, nw + sw - ne - se);\n"
  "  float ease = max((nw + ne + sw + se) * 0.03125, 0.0078125);\n"
  "  along = clamp(along / (min(abs(along.x), abs(along.y)) + ease), -8.0, 8.0);\n"
  "  vec3 near = 0.5 * (at(along * (1.0 / 3.0 - 0.5)) + at(along * (2.0 / 3.0 - 0.5)));\n"
  "  vec3 far = near * 0.5 + 0.25 * (at(along * -0.5) + at(along * 0.5));\n"
  "  float l = dot(far, LUMA);\n"
  "  return l < least || l > most ? near : far;\n"
  "}\n"
  "void main() {\n"
  "  vec3 light = wave();\n"
  "  vec3 c = at(vec2(0));\n"
  "  if (spread > 0.0) {\n"  // Red and blue part a little on the rim, as light does in glass.
  "    vec2 apart = outward * spread; apart.x /= s.aspect;\n"
  "    c.r = texture(picture, base + apart).r; c.b = texture(picture, base - apart).b;\n"
  "  }\n"
  "  if (s.smoothing > 0.0) c = smoothed(c);\n"
  "  if (s.sharpness > 0.0) {\n"
  "    vec3 n = at(vec2(0, -1)), w = at(vec2(-1, 0)), e = at(vec2(1, 0)), d = at(vec2(0, 1));\n"
  "    vec3 least = min(c, min(min(n, w), min(e, d))), most = max(c, max(max(n, w), max(e, d)));\n"
  "    vec3 room = 0.25 * (most - least);\n"  // How far past its neighbours a pixel may go.
  "    c = clamp(c + s.sharpness * 1.5 * (c - 0.25 * (n + w + e + d)), least - room, most + room);\n"
  "  }\n"
  "  c = clamp((c - 0.5) * s.contrast + 0.5, 0.0, 1.0) * s.brightness;\n"
  "  c = mix(vec3(dot(c, LUMA)), c, s.saturation);\n"
  "  c *= 1.0 - s.lines * 0.6 * (0.5 - 0.5 * cos(place.y * 240.0 * 6.2831853));\n"
  "  color = vec4(clamp(c + light, 0.0, 1.0), 1.0);\n"
  "}\n";

typedef struct { float texel[2], smoothing, sharpness, brightness, contrast, saturation, lines, wave_age, wave_x, wave_y, aspect, gold; } Push;

static struct {
  int failed;
  VkFormat format;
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
  uint32_t width, height;
  VkImageView *views;
  VkFramebuffer *framebuffers;
  uint32_t count;
} post;

static VkShaderModule compile(shaderc_compiler_t compiler, const char *text, shaderc_shader_kind kind) {
  shaderc_compilation_result_t result = shaderc_compile_into_spv(compiler, text, strlen(text), kind, "post", "main", 0);
  VkShaderModule module = VK_NULL_HANDLE;
  if (shaderc_result_get_compilation_status(result) == shaderc_compilation_status_success) {
    VkShaderModuleCreateInfo info = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = shaderc_result_get_length(result),
                                     .pCode = (const uint32_t *)shaderc_result_get_bytes(result)};
    vk_check(vkCreateShaderModule(vk.device, &info, 0, &module), "creating a shader");
  } else fprintf(stderr, "picture settings: shader: %s\n", shaderc_result_get_error_message(result));
  shaderc_result_release(result);
  return module;
}

static int create_pipeline(void) {
  // The window's picture is cleared, for the black beside the game's, and left as a copy
  // would have left it.
  VkAttachmentDescription attachment = {.format = vk.swap_format, .samples = VK_SAMPLE_COUNT_1_BIT, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                                        .storeOp = VK_ATTACHMENT_STORE_OP_STORE, .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                        .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL};
  VkAttachmentReference reference = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  VkSubpassDescription subpass = {.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &reference};
  VkSubpassDependency around[2] = {
    {.srcSubpass = VK_SUBPASS_EXTERNAL, .dstSubpass = 0, .srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT,
     .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT},
    {.srcSubpass = 0, .dstSubpass = VK_SUBPASS_EXTERNAL, .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
     .dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT},
  };
  VkRenderPassCreateInfo pass = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &attachment,
                                 .subpassCount = 1, .pSubpasses = &subpass, .dependencyCount = 2, .pDependencies = around};
  vk_check(vkCreateRenderPass(vk.device, &pass, 0, &post.pass), "creating the picture settings' render pass");
  VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, 0};
  VkDescriptorSetLayoutCreateInfo set_layout = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &binding};
  vk_check(vkCreateDescriptorSetLayout(vk.device, &set_layout, 0, &post.set_layout), "creating the picture settings' set layout");
  VkPushConstantRange push = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo layout = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &post.set_layout,
                                       .pushConstantRangeCount = 1, .pPushConstantRanges = &push};
  vk_check(vkCreatePipelineLayout(vk.device, &layout, 0, &post.layout), "creating the picture settings' pipeline layout");
  VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
  VkDescriptorPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &size};
  vk_check(vkCreateDescriptorPool(vk.device, &pool, 0, &post.pool), "creating the picture settings' descriptor pool");
  VkDescriptorSetAllocateInfo allocate = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = post.pool, .descriptorSetCount = 1,
                                          .pSetLayouts = &post.set_layout};
  vk_check(vkAllocateDescriptorSets(vk.device, &allocate, &post.set), "allocating the picture settings' set");
  VkSamplerCreateInfo sampler = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR,
                                 .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                 .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .maxLod = 0};
  vk_check(vkCreateSampler(vk.device, &sampler, 0, &post.sampler), "creating the picture settings' sampler");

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
  VkPipelineColorBlendAttachmentState blend = {.colorWriteMask = 0xf};
  VkPipelineColorBlendStateCreateInfo blending = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1,
                                                  .pAttachments = &blend};
  VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2,
                                              .pDynamicStates = dynamic_states};
  VkGraphicsPipelineCreateInfo info = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = stages,
                                       .pVertexInputState = &input, .pInputAssemblyState = &assembly, .pViewportState = &viewport,
                                       .pRasterizationState = &raster, .pMultisampleState = &multisample, .pColorBlendState = &blending,
                                       .pDynamicState = &dynamic, .layout = post.layout, .renderPass = post.pass};
  vk_check(vkCreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &info, 0, &post.pipeline), "creating the picture settings' pipeline");
  vkDestroyShaderModule(vk.device, vertex, 0);
  vkDestroyShaderModule(vk.device, fragment, 0);
  post.format = vk.swap_format;
  return 1;
}

void vk_post_forget_swapchain(void) {
  for (uint32_t i = 0; i < post.count; i++) {
    vkDestroyFramebuffer(vk.device, post.framebuffers[i], 0);
    vkDestroyImageView(vk.device, post.views[i], 0);
  }
  free(post.views);
  free(post.framebuffers);
  post.views = 0;
  post.framebuffers = 0;
  post.count = 0;
}

static const VkComponentMapping same = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                                        VK_COMPONENT_SWIZZLE_IDENTITY};

static void create_framebuffers(void) {
  post.count = vk.swap_count;
  post.views = calloc(post.count, sizeof *post.views);
  post.framebuffers = calloc(post.count, sizeof *post.framebuffers);
  for (uint32_t i = 0; i < post.count; i++) {
    post.views[i] = vk_create_view(vk.swap_images[i], vk.swap_format, VK_IMAGE_ASPECT_COLOR_BIT, 1, same);
    VkFramebufferCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = post.pass, .attachmentCount = 1,
                                    .pAttachments = &post.views[i], .width = vk.swap_extent.width, .height = vk.swap_extent.height, .layers = 1};
    vk_check(vkCreateFramebuffer(vk.device, &info, 0, &post.framebuffers[i]), "creating the picture settings' framebuffer");
  }
}

static void create_image(uint32_t width, uint32_t height) {
  vkDeviceWaitIdle(vk.device);
  if (post.image) {
    vkDestroyImageView(vk.device, post.view, 0);
    vkDestroyImage(vk.device, post.image, 0);
    vkFreeMemory(vk.device, post.memory, 0);
  }
  vk_create_image(COLOR_FORMAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, width, height, 1, &post.image, &post.memory);
  post.view = vk_create_view(post.image, COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT, 1, same);
  post.width = width, post.height = height;
  VkDescriptorImageInfo image = {.sampler = post.sampler, .imageView = post.view, .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = post.set, .dstBinding = 0, .descriptorCount = 1,
                                .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &image};
  vkUpdateDescriptorSets(vk.device, 1, &write, 0, 0);
}

static void image_barrier(VkCommandBuffer commands, VkImageLayout from, VkImageLayout to, VkAccessFlags before, VkAccessFlags after,
                          VkPipelineStageFlags wait, VkPipelineStageFlags block) {
  VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = before, .dstAccessMask = after, .oldLayout = from,
                                  .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                  .image = post.image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  vkCmdPipelineBarrier(commands, wait, block, 0, 0, 0, 0, 0, 1, &barrier);
}

VkImage vk_post_begin(VkCommandBuffer commands, uint32_t width, uint32_t height) {
  VideoPicture settings;
  int wanted = video_settings_picture(&settings) || boost_wave_age() >= 0;
  if (!wanted || post.failed || !vk.swap_drawable || !width || !height) return VK_NULL_HANDLE;
  if (!post.pipeline && !create_pipeline()) post.failed = 1;
  if (post.pipeline && post.format != vk.swap_format) {
    fprintf(stderr, "picture settings: the window's pictures changed format; the settings aren't applied\n");
    post.failed = 1;
  }
  if (post.failed) return VK_NULL_HANDLE;
  if (post.width != width || post.height != height) create_image(width, height);
  image_barrier(commands, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  return post.image;
}

void vk_post_finish(VkCommandBuffer commands, uint32_t image_index) {
  image_barrier(commands, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  if (!post.count) create_framebuffers();
  VideoPicture settings;
  video_settings_picture(&settings);
  int x, y, w, h;
  video_settings_area((int)vk.swap_extent.width, (int)vk.swap_extent.height, &x, &y, &w, &h);
  Push push = {{1.0f / (float)post.width, 1.0f / (float)post.height}, (float)settings.smooth, settings.sharpness, settings.brightness, settings.contrast,
               settings.saturation, settings.lines, boost_wave_age(), wave_middle[0], wave_middle[1], h ? (float)w / (float)h : 1.0f, super_sonic_shown() ? 1.0f : 0.0f};
  VkClearValue black = {.color = {{0, 0, 0, 1}}};
  VkRenderPassBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = post.pass, .framebuffer = post.framebuffers[image_index],
                                 .renderArea = {{0, 0}, vk.swap_extent}, .clearValueCount = 1, .pClearValues = &black};
  vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport viewport = {(float)x, (float)y, (float)w, (float)h, 0, 1};
  VkRect2D scissor = {{x, y}, {(uint32_t)w, (uint32_t)h}};
  vkCmdSetViewport(commands, 0, 1, &viewport);
  vkCmdSetScissor(commands, 0, 1, &scissor);
  vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, post.pipeline);
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, post.layout, 0, 1, &post.set, 0, 0);
  vkCmdPushConstants(commands, post.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
  vkCmdDraw(commands, 3, 1, 0, 0);
  vkCmdEndRenderPass(commands);
}
