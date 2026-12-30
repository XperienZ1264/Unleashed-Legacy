// A blur by the camera's movement, over the scene the game has drawn (gx.h): each pixel is
// mixed with those along the way it moved on the screen. How far that is comes from its depth:
// it gives the pixel's place in the world, and the camera's last movement where that place
// was seen before. So the road by the camera is a streak, and what is far away stays sharp.
// It is how the Xbox 360's Sonic Unleashed blurs its boost (FxZBufferToVelocity and
// FxMotionBlur among its shaders), written anew: more readings along the way, each pixel's a
// little apart from its neighbours', so that they run together instead of showing as copies.
//
// Who the camera follows is left out, and never smeared over what is behind: all that is
// within an upright cylinder around him, and some balls the port asks for. The ground is not: on
// a slope, or where it bends, it comes into the cylinder, so where it is gets measured around him.
#include <stdio.h>
#include <string.h>

#include "gx_backend.h"

enum { XF_VIEWPORT = 0x101a, XF_PROJECTION = 0x1020, BP_SCISSOR_OFFSET = 0x59, CORNERS = 6, PICTURE = 0, DEPTH = 1 };

static const char vertex_text[] =
  "layout(location=0) in vec3 a_position;\n"
  "GX_VARYING(0) out vec2 v_place;\n"
  "void main() {\n"
  "  v_place = a_position.xy;\n"
  "  gl_Position = vec4(a_position.x * 2.0 - 1.0, 1.0 - a_position.y * 2.0, GX_DEPTH(-0.5, 1.0), 1.0);\n"
  "}\n";

static const char fragment_text[] =
  "GX_BLOCK(0) uniform CameraBlur {\n"
  "  vec4 lens;\n"      // The projection's first four numbers.
  "  vec4 depths;\n"    // Its last two, and the chip's depth at the far plane and its range, as parts of the whole.
  "  vec4 moved[3];\n"  // From where the camera sees a place now to where it did before.
  "  vec4 feet, up;\n"  // Whom it leaves out: his feet and how wide around him, his up and how high.
  "  vec4 sharp[48];\n"  // Balls it leaves out: GX_KEPT_SHARP of them.
  "  vec4 amount;\n"    // How much of the blur, how many times the movement, the picture's size in the Wii's pixels.
  "  ivec4 balls;\n"    // How many.
  "};\n"
  "GX_MAP(0) uniform sampler2D picture;\n"
  "GX_MAP(1) uniform sampler2D depth;\n"
  "GX_VARYING(0) in vec2 v_place;\n"
  "layout(location = 0, index = 0) out vec4 out_color;\n"
  "const float APART = 5.0, FEWEST = 4.0, MOST = 32.0;\n"  // Readings, by the Wii's pixels between them.
  "const float LONGEST = 0.3;\n"
  "vec2 flat_place(vec2 at) { return vec2(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0); }\n"
  "vec3 seen(vec2 at) {\n"
  "  float z = (texture(depth, at).r - depths.z) / depths.w;\n"
  "  z = -depths.y / min(z + depths.x, -1e-7);\n"
  "  vec2 screen = flat_place(at);\n"
  "  return vec3((screen.x * -z - lens.y * z) / lens.x, (screen.y * -z - lens.w * z) / lens.z, z);\n"
  "}\n"
  "vec3 side, ahead, ground;\n"  // The ground's height at his feet, and how much it rises to those two ways.
  "void find_ground() {\n"
  "  side = normalize(cross(up.xyz, vec3(0.0, 0.0, 1.0)) + vec3(1e-5, 0.0, 0.0)); ahead = cross(side, up.xyz);\n"
  "  vec3 found[4]; float there[4];\n"
  "  for (int i = 0; i < 4; i++) {\n"
  "    vec3 to = feet.xyz + (i < 2 ? side : ahead) * ((i & 1) == 0 ? -1.3 : 1.3) * feet.w;\n"
  "    vec2 at = vec2(lens.x * to.x + lens.y * to.z, lens.z * to.y + lens.w * to.z) / -min(to.z, -0.01) * vec2(0.5, -0.5) + 0.5;\n"
  "    vec3 from = seen(clamp(at, 0.0, 1.0)) - feet.xyz;\n"
  "    found[i] = vec3(dot(from, up.xyz), dot(from, side), dot(from, ahead));\n"
  "    float away = length(found[i].yz);\n"
  "    there[i] = to.z < -0.1 && abs(found[i].x) < 0.7 && away > 0.8 * feet.w && away < 2.5 * feet.w ? 1.0 : 0.0;\n"
  "  }\n"
  "  ground = vec3(0.0);\n"
  "  if (there[0] * there[1] > 0.0 && found[1].y - found[0].y > feet.w) ground.y = (found[1].x - found[0].x) / (found[1].y - found[0].y);\n"
  "  if (there[2] * there[3] > 0.0 && found[3].z - found[2].z > feet.w) ground.z = (found[3].x - found[2].x) / (found[3].z - found[2].z);\n"
  "  float sum = 0.0, count = 0.0;\n"
  "  for (int i = 0; i < 4; i++) sum += there[i] * (found[i].x - dot(ground.yz, found[i].yz)), count += there[i];\n"
  "  if (count > 0.0) ground.x = sum / count;\n"
  "}\n"
  "bool his(vec3 at) {\n"
  "  vec3 from = at - feet.xyz;\n"
  "  float height = dot(from, up.xyz);\n"
  "  vec2 out_ = vec2(dot(from, side), dot(from, ahead));\n"
  "  float low = 0.05 + max(0.0, ground.x + dot(ground.yz, out_)) + 0.6 * max(0.0, length(out_) - 0.45);\n"  // Only his feet are by the ground, not what is wide of him.
  "  if (height > low && height < up.w && length(from - up.xyz * height) < feet.w) return true;\n"
  "  for (int i = 0; i < balls.x; i++) if (distance(at, sharp[i].xyz) < sharp[i].w) return true;\n"
  "  return false;\n"
  "}\n"
  "void main() {\n"
  "  vec3 here = texture(picture, v_place).rgb, place = seen(v_place);\n"
  "  out_color = vec4(here, 1.0);\n"
  "  find_ground();\n"
  "  if (his(place)) return;\n"
  "  vec4 world = vec4(place, 1.0);\n"
  "  vec3 before = vec3(dot(moved[0], world), dot(moved[1], world), dot(moved[2], world));\n"
  "  if (before.z > -0.01) return;\n"
  "  vec2 was = vec2(lens.x * before.x + lens.y * before.z, lens.z * before.y + lens.w * before.z) / -before.z;\n"
  "  vec2 way = (flat_place(v_place) - was) * vec2(0.5, -0.5) * amount.y;\n"
  "  float far = length(way);\n"
  "  if (far > LONGEST) way *= LONGEST / far;\n"
  "  float part = amount.x * clamp(length(way * amount.zw) / 8.0, 0.0, 1.0);\n"
  "  if (part <= 0.0) return;\n"
  "  float apart = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
  "  vec3 sum = here; float count = 1.0;\n"
  "  float readings = clamp(ceil(length(way * amount.zw) / APART), FEWEST, MOST);\n"
  "  for (float i = 0.0; i < readings; i++) {\n"
  "    vec2 at = v_place + way * (i + apart) / readings;\n"
  "    if (at.x < 0.0 || at.x > 1.0 || at.y < 0.0 || at.y > 1.0) break;\n"
  "    if (his(seen(at))) continue;\n"
  "    sum += texture(picture, at).rgb; count += 1.0;\n"
  "  }\n"
  "  out_color = vec4(mix(here, sum / count, part), 1.0);\n"
  "}\n";

typedef struct { float lens[4], depths[4], moved[3][4], feet[4], up[4], sharp[GX_KEPT_SHARP][4], amount[4]; int32_t balls[4]; } Values;

static float number(int word) {
  float value;
  memcpy(&value, &gx.xf[word], sizeof value);
  return value;
}

void gx_camera_blur_draw(const GxCameraBlur *blur, const float (*balls)[4], int count) {
  static GxTexture *picture, *depth;
  static GxShader shader;
  static int failed;
  if (failed) return;
  if (!shader) {
    shader = gx_backend->shader_link(gx_backend->stage_compile(GX_STAGE_VERTEX, vertex_text), gx_backend->stage_compile(GX_STAGE_FRAGMENT, fragment_text));
    if (!shader) {
      failed = 1;
      fprintf(stderr, "camera blur: its shader can't be built, so there is none\n");
      return;
    }
    picture = gx_backend->texture_create(), depth = gx_backend->texture_create();
  }
  float half_width = number(XF_VIEWPORT), half_height = -number(XF_VIEWPORT + 1), range = number(XF_VIEWPORT + 2), far = number(XF_VIEWPORT + 5);
  uint32_t offset = gx.bp[BP_SCISSOR_OFFSET];
  float x = number(XF_VIEWPORT + 3) - (float)((offset & 0x3ff) * 2) - half_width, y = number(XF_VIEWPORT + 4) - (float)((offset >> 10 & 0x3ff) * 2) - half_height;
  GxRectangle area = {(int)(x + 0.5f), (int)(y + 0.5f), (int)(half_width * 2 + 0.5f), (int)(half_height * 2 + 0.5f)};
  if (area.x < 0 || area.y < 0 || area.width < 1 || area.height < 1 || area.x + area.width > EFB_WIDTH || area.y + area.height > EFB_HEIGHT || range == 0) return;
  gx_draw_start();
  // Asked for as a smooth copy, though it is of the same size: the backend takes the others for
  // the layers games copy aside, and may put them off.
  static const GxChannels same = {GX_CHANNEL_RED, GX_CHANNEL_GREEN, GX_CHANNEL_BLUE, GX_CHANNEL_ALPHA};
  gx_backend->copy_color(picture, &area, area.width * EFB_SCALE, area.height * EFB_SCALE, same, 1);
  gx_backend->copy_depth(depth, &area, area.width * EFB_SCALE, area.height * EFB_SCALE);

  const float steps = 16777216.0f;
  Values values = {.lens = {number(XF_PROJECTION), number(XF_PROJECTION + 1), number(XF_PROJECTION + 2), number(XF_PROJECTION + 3)},
                   .depths = {number(XF_PROJECTION + 4), number(XF_PROJECTION + 5), far / steps, range / steps},
                   .amount = {blur->amount, blur->times, (float)area.width, (float)area.height}};
  memcpy(values.moved, blur->moved, sizeof values.moved);
  memcpy(values.feet, blur->feet, sizeof values.feet);
  memcpy(values.up, blur->up, sizeof values.up);
  if (count) memcpy(values.sharp, balls, (size_t)count * sizeof *balls);
  values.balls[0] = count;
  gx_backend->shader_use(shader);
  gx_backend->constants_send(0, &values, sizeof values);
  GxSampling sampling;
  memset(&sampling, 0, sizeof sampling);
  gx_backend->texture_bind(DEPTH, depth, &sampling);
  sampling.magnify_linear = sampling.minify_linear = 1;
  gx_backend->texture_bind(PICTURE, picture, &sampling);
  GxRenderState state;
  memset(&state, 0, sizeof state);
  state.color_write = 1;
  gx_backend->render_state(&state);
  GxViewport viewport = {(float)area.x, (float)area.y, (float)area.width, (float)area.height, 0, 1};
  gx_backend->viewport(&viewport);
  gx_backend->scissor(&area);
  static const float corner[CORNERS][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  Vertex vertices[CORNERS];
  memset(vertices, 0, sizeof vertices);
  for (int i = 0; i < CORNERS; i++) memcpy(vertices[i].position, corner[i], sizeof corner[i]);
  gx_draw_unchanged = 0;
  gx_backend->vertices_send(vertices, CORNERS);
  gx_backend->draw(PRIM_TRIANGLES, CORNERS);
  // The next draw sends all of its own again.
  gx_shader_forget();
  gx_settings_written++;
  for (int i = 0; i < XF_PARTS; i++) gx_xf_written[i]++;
  gx_efb_changed();
}
