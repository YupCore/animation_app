#ifdef _WIN32

#include "gl_test_fixture.h"
#include "gl_test_scopes.h"

#include "effect_test_packages.h"
#include "brush_engine/brush.h"
#include "brush_engine/stamp_packing.h"
#include "common/undo_transport.h"
#include "common/constants.h"
#include "common/linear_rgba_image.h"
#include "common/utilities.h"
#include "engine/engine_instance.h"
#include "engine_api.h"
#include "gpu/framebuffer.h"
#include "gpu/gl_helpers.h"
#include "gpu/shader.h"
#include "gpu/texture.h"
#include "io/media/media_importer.h"
#include "io/project/project_io.h"
#include "io/project/raster_payload_runtime_bridge.h"
#include "project/effect_instance_utils.h"
#include "rendering/color_space.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/overlays/brush_tip_preview_pass.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/renderer_presentation.h"
#include "rendering/raster/paint_edit_session.h"
#include "rendering/raster/paint_layer_pixel_io.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/raster_paint_targets.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include "rendering/render_target_desc.h"
#include "rendering/renderer.h"
#include "test_image_write.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtc/matrix_transform.hpp>
#include <gtc/packing.hpp>
#include <gtc/type_ptr.hpp>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kUndoEntryTokenMagicForTest = 0x4f444e55u; // UNDO
constexpr std::uint32_t kUndoEntryTokenVersionForTest = 1u;

using AnimationAPP::ImageRgba8;
using AnimationAPP::linear_rgba16_image_layout_valid;
using AnimationAPP::LinearRgba16Image;
using AnimationAPP::PaintLayerRuntime;
using AnimationAPP::TiledRasterRuntime;

bool supportsShaders() {
  return GLAD_GL_VERSION_2_0 != 0 && glCreateShader != nullptr;
}

bool supportsFramebuffers() {
  return glGenFramebuffers != nullptr && glBindFramebuffer != nullptr &&
         glCheckFramebufferStatus != nullptr;
}

AnimationAPP::FrameCacheConfig
make_cache_config(std::uint32_t max_entries,
                  std::uint32_t max_megapixels_per_entry,
                  std::uint64_t max_bytes = 0u) {
  AnimationAPP::FrameCacheConfig config;
  config.max_entries = max_entries;
  config.max_megapixels_per_entry = max_megapixels_per_entry;
  config.max_bytes = max_bytes;
  config.allow_layer_source_entries = true;
  config.allow_post_effect_layer_entries = true;
  config.allow_composition_preview_entries = true;
  config.allow_composition_export_entries = true;
  return config;
}

std::string readTextFile(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream.is_open()) {
    return {};
  }
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  return buffer.str();
}

void writeTextFile(const std::filesystem::path &path, const std::string &text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  stream << text;
}

void write_temporal_invert_effect_package(
    const std::filesystem::path& package_root) {
  writeTextFile(
      package_root / "effect.json",
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.temporal_invert\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Temporal Invert\",\n"
      "  \"timeDependent\": true,\n"
      "  \"parameterGroups\": [\n"
      "    {\n"
      "      \"label\": \"Main\",\n"
      "      \"parameters\": [\n"
      "        {\n"
      "          \"id\": \"amount\",\n"
      "          \"type\": \"percent\",\n"
      "          \"label\": \"Amount\",\n"
      "          \"default\": 1.0,\n"
      "          \"min\": 0.0,\n"
      "          \"max\": 1.0,\n"
      "          \"step\": 0.01\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ],\n"
      "  \"programs\": {\n"
      "    \"main\": {\n"
      "      \"fragment\": \"shaders/main.frag\"\n"
      "    }\n"
      "  },\n"
      "  \"implementation\": {\n"
      "    \"operations\": [\n"
      "      {\n"
      "        \"id\": \"main\",\n"
      "        \"op\": \"draw\",\n"
      "        \"program\": \"main\",\n"
      "        \"samples\": {\n"
      "          \"source\": \"input\"\n"
      "        },\n"
      "        \"output\": \"output\"\n"
      "      }\n"
      "    ]\n"
      "  }\n"
      "}\n");
  writeTextFile(
      package_root / "shaders" / "main.frag",
      "#include <app/common.glsl>\n"
      "\n"
      "void app_main() {}\n");
}

std::filesystem::path engineCoreRoot() {
  return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::filesystem::path uniquePath(const char *stem, const char *ext) {
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return std::filesystem::temp_directory_path() /
         (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

AnimationAPP::Effect make_color_multiply_effect(float r,
                                                float g,
                                                float b,
                                                float a) {
  AnimationAPP::Effect effect;
  static std::uint64_t next_effect_instance_id = 1u;
  effect.instance_id = next_effect_instance_id++;
  effect.effect_id = "app.effects.color_multiply";
  effect.enabled = true;
  effect.parameters = {
      {"multiplyR", r},
      {"multiplyG", g},
      {"multiplyB", b},
      {"multiplyA", a},
  };
  return effect;
}

AnimationAPP::Effect make_fast_blur_effect(float radius_x,
                                           float radius_y,
                                           bool repeat_edge,
                                           float blend_opacity) {
  AnimationAPP::Effect effect;
  static std::uint64_t next_effect_instance_id = 100000u;
  effect.instance_id = next_effect_instance_id++;
  effect.effect_id = "app.effects.fast_blur";
  effect.enabled = true;
  effect.parameters = {
      {"radiusX", radius_x},
      {"radiusY", radius_y},
      {"repeatEdgePixels", repeat_edge},
      {"blendOpacity", AnimationAPP::EffectPercentValue{blend_opacity}},
  };
  return effect;
}

AnimationAPP::Effect make_mesh_warp_effect() {
  AnimationAPP::Effect effect;
  static std::uint64_t next_effect_instance_id = 200000u;
  effect.instance_id = next_effect_instance_id++;
  effect.effect_id = "app.effects.mesh_warp";
  effect.enabled = true;
  return effect;
}

void append_be32(std::vector<std::uint8_t> *out, std::uint32_t value) {
  out->push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
  out->push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
  out->push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
  out->push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

std::vector<std::uint8_t>
make_test_gbr(std::uint32_t width, std::uint32_t height,
              const std::vector<std::uint8_t> &pixels) {
  std::vector<std::uint8_t> bytes;
  append_be32(&bytes, 28u);
  append_be32(&bytes, 2u);
  append_be32(&bytes, width);
  append_be32(&bytes, height);
  append_be32(&bytes, 1u);
  append_be32(&bytes, 1u);
  append_be32(&bytes, 0u);
  bytes.insert(bytes.end(), pixels.begin(), pixels.end());
  return bytes;
}

std::vector<std::uint8_t>
make_test_gih(const std::string &params,
              const std::vector<std::vector<std::uint8_t>> &layers) {
  std::vector<std::uint8_t> bytes{'T', 'e', 's', 't', ' ', 'B',
                                  'r', 'u', 's', 'h', '\n'};
  bytes.insert(bytes.end(), params.begin(), params.end());
  bytes.push_back('\n');
  for (const std::vector<std::uint8_t> &layer : layers) {
    bytes.insert(bytes.end(), layer.begin(), layer.end());
  }
  return bytes;
}

std::string staticBrushFragmentSource(const std::string &source,
                                      int outputColor, int samplesCanvas,
                                      int tool, int smudgeMode,
                                      bool softSegment = false,
                                      bool outputFilter = false) {
  const std::size_t versionEnd = source.find('\n');
  if (versionEnd == std::string::npos) {
    return {};
  }
  std::string defines;
  defines += "#define BRUSH_OUTPUT_COLOR " + std::to_string(outputColor) + "\n";
  defines += "#define BRUSH_OUTPUT_FILTER ";
  defines += outputFilter ? "1\n" : "0\n";
  defines +=
      "#define BRUSH_SAMPLES_CANVAS " + std::to_string(samplesCanvas) + "\n";
  defines += "#define BRUSH_TOOL " + std::to_string(tool) + "\n";
  defines += "#define BRUSH_SMUDGE_MODE " + std::to_string(smudgeMode) + "\n";
  defines += std::string("#define BRUSH_SOFT_SEGMENT ") +
             (softSegment ? "1\n" : "0\n");

  std::string result;
  result.reserve(source.size() + defines.size());
  result.append(source, 0, versionEnd + 1);
  result += defines;
  result.append(source, versionEnd + 1, std::string::npos);
  return result;
}

std::string staticBrushVertexSource(const std::string &source, bool softSegment,
                                    bool hasPaintColor = false,
                                    bool hasMixDarken = false,
                                    bool hasBlurParams = false,
                                    bool hasSmudgeParams = false) {
  const std::size_t versionEnd = source.find('\n');
  if (versionEnd == std::string::npos) {
    return {};
  }
  std::string define = std::string("#define BRUSH_SOFT_SEGMENT ") +
                       (softSegment ? "1\n" : "0\n");
  define += std::string("#define BRUSH_STAMP_HAS_PAINT_COLOR ") +
            (hasPaintColor ? "1\n" : "0\n");
  define += std::string("#define BRUSH_STAMP_HAS_MIX_DARKEN ") +
            (hasMixDarken ? "1\n" : "0\n");
  define += std::string("#define BRUSH_STAMP_HAS_BLUR_PARAMS ") +
            (hasBlurParams ? "1\n" : "0\n");
  define += std::string("#define BRUSH_STAMP_HAS_SMUDGE_PARAMS ") +
            (hasSmudgeParams ? "1\n" : "0\n");

  std::string result;
  result.reserve(source.size() + define.size());
  result.append(source, 0, versionEnd + 1);
  result += define;
  result.append(source, versionEnd + 1, std::string::npos);
  return result;
}

uint32_t floatBits(float value) {
  uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(float));
  return bits;
}

uint16_t packUnorm16(float value) {
  const float clamped = std::clamp(value, 0.0f, 1.0f);
  return static_cast<uint16_t>(std::round(clamped * 65535.0f));
}

uint16_t packSnorm16(float value) {
  const float clamped = std::clamp(value, -1.0f, 1.0f);
  const int32_t packed = static_cast<int32_t>(std::round(clamped * 32767.0f));
  return static_cast<uint16_t>(packed & 0xFFFF);
}

uint16_t packRotation16(float radians) {
  constexpr float kPi = 3.14159265f;
  constexpr float kTwoPi = 6.28318530f;
  float wrapped = std::remainder(radians, kTwoPi);
  wrapped = std::clamp(wrapped, -kPi, kPi);
  const int32_t packed =
      static_cast<int32_t>(std::round(wrapped / kPi * 32767.0f));
  return static_cast<uint16_t>(packed & 0xFFFF);
}

uint32_t packPair16(uint16_t high, uint16_t low) {
  return (static_cast<uint32_t>(high) << 16) | static_cast<uint32_t>(low);
}

uint32_t packFlags8_8_14_1_1(float layerIdx, float maskLayerIdx, float flipH,
                             float flipV, uint16_t seed14) {
  const uint32_t layer =
      static_cast<uint32_t>(std::clamp(layerIdx, 0.0f, 255.0f)) & 0xFFu;
  const uint32_t maskLayer =
      static_cast<uint32_t>(std::clamp(maskLayerIdx, 0.0f, 255.0f)) & 0xFFu;
  const uint32_t seed = static_cast<uint32_t>(seed14 & 0x3FFFu);
  const uint32_t fh = flipH > 0.5f ? 1u : 0u;
  const uint32_t fv = flipV > 0.5f ? 1u : 0u;
  return (layer << 24) | (maskLayer << 16) | (seed << 2) | (fh << 1) | fv;
}

uint32_t packRgba8(float r, float g, float b, float a) {
  const uint32_t rr =
      static_cast<uint32_t>(std::round(std::clamp(r, 0.0f, 1.0f) * 255.0f)) &
      0xFFu;
  const uint32_t gg =
      static_cast<uint32_t>(std::round(std::clamp(g, 0.0f, 1.0f) * 255.0f)) &
      0xFFu;
  const uint32_t bb =
      static_cast<uint32_t>(std::round(std::clamp(b, 0.0f, 1.0f) * 255.0f)) &
      0xFFu;
  const uint32_t aa =
      static_cast<uint32_t>(std::round(std::clamp(a, 0.0f, 1.0f) * 255.0f)) &
      0xFFu;
  return (rr << 24) | (gg << 16) | (bb << 8) | aa;
}

std::vector<unsigned char> readTexturePixel(GLuint textureId, int x, int y) {
  const std::array<unsigned char, 4u> pixel =
      animationapp_test::readTexturePixelBottomLeft(textureId, x, y);
  return std::vector<unsigned char>(pixel.begin(), pixel.end());
}

std::vector<unsigned char>
readTexturePixelTopLeft(GLuint textureId, int textureHeight, int x, int y) {
  const std::array<unsigned char, 4u> pixel =
      animationapp_test::readTexturePixelTopLeft(textureId, textureHeight, x,
                                                 y);
  return std::vector<unsigned char>(pixel.begin(), pixel.end());
}

void uploadFramebufferTopToBottomRgba8(
    AnimationAPP::Framebuffer* framebuffer,
    const std::vector<std::uint8_t>& top_to_bottom_pixels) {
  ASSERT_NE(framebuffer, nullptr);
  ASSERT_TRUE(framebuffer->isValid());
  AnimationAPP::Texture* texture = framebuffer->getColorTexture();
  ASSERT_NE(texture, nullptr);

  const int width = framebuffer->getWidth();
  const int height = framebuffer->getHeight();
  ASSERT_EQ(
      top_to_bottom_pixels.size(),
      static_cast<std::size_t>(width * height * 4));

  std::vector<std::uint8_t> bottom_to_top(top_to_bottom_pixels.size(), 0u);
  const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
  for (int y = 0; y < height; ++y) {
    const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
    const std::size_t dst_offset =
        static_cast<std::size_t>(height - 1 - y) * row_bytes;
    std::copy_n(
        top_to_bottom_pixels.data() + src_offset,
        static_cast<std::ptrdiff_t>(row_bytes),
        bottom_to_top.data() + dst_offset);
  }
  texture->update(bottom_to_top.data(), 0, 0, width, height);
}

bool image_layout_is_valid(const AnimationAPP::ImageRgba8 &image) {
  if (image.width <= 0 || image.height <= 0) {
    return false;
  }
  const std::size_t width = static_cast<std::size_t>(image.width);
  const std::size_t height = static_cast<std::size_t>(image.height);
  if (width > (std::numeric_limits<std::size_t>::max() / 4u)) {
    return false;
  }
  const std::size_t row_bytes = width * 4u;
  if (height > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
    return false;
  }
  return image.pixels.size() == row_bytes * height;
}

std::vector<std::uint16_t>
srgb_rgba8_to_linear_rgba16_gl_words(const std::uint8_t *pixels, int width,
                                     int height, bool pixels_top_to_bottom) {
  if (!pixels || width <= 0 || height <= 0) {
    return {};
  }
  std::vector<std::uint16_t> output(static_cast<std::size_t>(width) *
                                        static_cast<std::size_t>(height) * 4u,
                                    0u);
  for (int y = 0; y < height; ++y) {
    const int src_y = pixels_top_to_bottom ? y : height - 1 - y;
    const int dst_y = height - 1 - y;
    for (int x = 0; x < width; ++x) {
      const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
      const std::size_t dst = static_cast<std::size_t>((dst_y * width + x) * 4);
      const float r = AnimationAPP::color_space::srgb_to_linear_channel(
          static_cast<float>(pixels[src + 0u]) / 255.0f);
      const float g = AnimationAPP::color_space::srgb_to_linear_channel(
          static_cast<float>(pixels[src + 1u]) / 255.0f);
      const float b = AnimationAPP::color_space::srgb_to_linear_channel(
          static_cast<float>(pixels[src + 2u]) / 255.0f);
      const float a = static_cast<float>(pixels[src + 3u]) / 255.0f;
      output[dst + 0u] = glm::packHalf1x16(r);
      output[dst + 1u] = glm::packHalf1x16(g);
      output[dst + 2u] = glm::packHalf1x16(b);
      output[dst + 3u] = glm::packHalf1x16(a);
    }
  }
  return output;
}

bool linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
    const std::vector<std::uint16_t> &pixels, int width, int height,
    std::vector<std::uint8_t> *out_pixels) {
  if (!out_pixels || width <= 0 || height <= 0 ||
      pixels.size() != static_cast<std::size_t>(width) *
                           static_cast<std::size_t>(height) * 4u) {
    return false;
  }
  out_pixels->assign(pixels.size(), 0u);
  for (int y = 0; y < height; ++y) {
    const int src_y = height - 1 - y;
    for (int x = 0; x < width; ++x) {
      const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
      const std::size_t dst = static_cast<std::size_t>((y * width + x) * 4);
      (*out_pixels)[dst + 0u] = static_cast<std::uint8_t>(std::lround(
          std::clamp(AnimationAPP::color_space::linear_to_srgb_channel(
                         glm::unpackHalf1x16(pixels[src + 0u])),
                     0.0f, 1.0f) *
          255.0f));
      (*out_pixels)[dst + 1u] = static_cast<std::uint8_t>(std::lround(
          std::clamp(AnimationAPP::color_space::linear_to_srgb_channel(
                         glm::unpackHalf1x16(pixels[src + 1u])),
                     0.0f, 1.0f) *
          255.0f));
      (*out_pixels)[dst + 2u] = static_cast<std::uint8_t>(std::lround(
          std::clamp(AnimationAPP::color_space::linear_to_srgb_channel(
                         glm::unpackHalf1x16(pixels[src + 2u])),
                     0.0f, 1.0f) *
          255.0f));
      (*out_pixels)[dst + 3u] = static_cast<std::uint8_t>(std::lround(
          std::clamp(glm::unpackHalf1x16(pixels[src + 3u]), 0.0f, 1.0f) *
          255.0f));
    }
  }
  return true;
}

} // namespace

namespace AnimationAPP {

bool image_rgba8_to_linear_rgba16_for_test(const ImageRgba8 &image,
                                           LinearRgba16Image *out_image,
                                           bool pixels_top_to_bottom) {
  if (!out_image || !image_layout_is_valid(image)) {
    return false;
  }
  out_image->width = image.width;
  out_image->height = image.height;
  out_image->pixels = srgb_rgba8_to_linear_rgba16_gl_words(
      image.pixels.data(), image.width, image.height, pixels_top_to_bottom);
  return linear_rgba16_image_layout_valid(*out_image);
}

bool linear_rgba16_to_image_rgba8_for_test(const LinearRgba16Image &image,
                                           ImageRgba8 *out_image) {
  if (!out_image || !linear_rgba16_image_layout_valid(image)) {
    return false;
  }
  out_image->width = image.width;
  out_image->height = image.height;
  return linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
      image.pixels, image.width, image.height, &out_image->pixels);
}

bool import_paint_layer_rgba8_for_test(PaintLayerRuntime &runtime,
                                       const std::uint8_t *pixels, int width,
                                       int height, bool pixels_top_to_bottom) {
  ImageRgba8 image;
  image.width = width;
  image.height = height;
  image.pixels.assign(pixels, pixels + static_cast<std::size_t>(width) *
                                           static_cast<std::size_t>(height) *
                                           4u);
  LinearRgba16Image linear;
  return image_rgba8_to_linear_rgba16_for_test(image, &linear,
                                               pixels_top_to_bottom) &&
         runtime.importLinearRgba16(linear.pixels.data(), width, height, false);
}

bool export_paint_layer_rgba8_for_test(const PaintLayerRuntime &runtime,
                                       std::vector<std::uint8_t> *out_pixels) {
  LinearRgba16Image linear;
  if (!runtime.exportLinearRgba16(&linear.pixels)) {
    return false;
  }
  linear.width = runtime.getLayerWidth();
  linear.height = runtime.getLayerHeight();
  const std::size_t layer_words = static_cast<std::size_t>(linear.width) *
                                  static_cast<std::size_t>(linear.height) * 4u;
  if (linear.pixels.size() != layer_words) {
    linear.width = runtime.getWidth();
    linear.height = runtime.getHeight();
  }
  ImageRgba8 image;
  if (!linear_rgba16_to_image_rgba8_for_test(linear, &image)) {
    return false;
  }
  *out_pixels = std::move(image.pixels);
  return true;
}

bool import_tiled_raster_runtime_rgba8_for_test(TiledRasterRuntime &runtime,
                                                const std::uint8_t *pixels,
                                                int width, int height,
                                                bool pixels_top_to_bottom) {
  ImageRgba8 image;
  image.width = width;
  image.height = height;
  image.pixels.assign(pixels, pixels + static_cast<std::size_t>(width) *
                                           static_cast<std::size_t>(height) *
                                           4u);
  LinearRgba16Image linear;
  return image_rgba8_to_linear_rgba16_for_test(image, &linear,
                                               pixels_top_to_bottom) &&
         runtime.importLinearRgba16(linear.pixels.data(), width, height, false);
}

bool export_tiled_raster_runtime_rgba8_for_test(
    const TiledRasterRuntime &runtime, std::vector<std::uint8_t> *out_pixels) {
  LinearRgba16Image linear;
  linear.width = runtime.width();
  linear.height = runtime.height();
  if (!runtime.exportLinearRgba16(&linear.pixels)) {
    return false;
  }
  ImageRgba8 image;
  if (!linear_rgba16_to_image_rgba8_for_test(linear, &image)) {
    return false;
  }
  *out_pixels = std::move(image.pixels);
  return true;
}

} // namespace AnimationAPP

namespace {

std::unique_ptr<AnimationAPP::PaintLayerRuntime>
makeSolidCanvas(int width, int height, std::uint8_t r, std::uint8_t g,
                std::uint8_t b, std::uint8_t a = 255u) {
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  EXPECT_TRUE(canvas->initialize(width, height));
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4),
                                   0u);
  for (int i = 0; i < width * height; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    pixels[index + 0] = r;
    pixels[index + 1] = g;
    pixels[index + 2] = b;
    pixels[index + 3] = a;
  }
  EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), width, height, true));
  return canvas;
}

std::unique_ptr<AnimationAPP::PaintLayerRuntime>
makeCanvasFromPixels(int width, int height,
                     const std::vector<std::uint8_t> &pixels) {
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  EXPECT_TRUE(canvas->initialize(width, height));
  EXPECT_EQ(pixels.size(), static_cast<std::size_t>(width * height * 4));
  EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), width, height, true));
  return canvas;
}

std::unique_ptr<AnimationAPP::PaintLayerRuntime>
makeHalfMaskCanvas(int width, int height) {
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4),
                                   0u);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * width + x) * 4);
      const bool white = x < (width / 2);
      pixels[index + 0] = white ? 255u : 0u;
      pixels[index + 1] = white ? 255u : 0u;
      pixels[index + 2] = white ? 255u : 0u;
      pixels[index + 3] = white ? 255u : 0u;
    }
  }
  return makeCanvasFromPixels(width, height, pixels);
}

std::unique_ptr<AnimationAPP::PaintLayerRuntime>
makeTopHalfMaskCanvas(int width, int height) {
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4),
                                   0u);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * width + x) * 4);
      const bool white = y < (height / 2);
      pixels[index + 0] = white ? 255u : 0u;
      pixels[index + 1] = white ? 255u : 0u;
      pixels[index + 2] = white ? 255u : 0u;
      pixels[index + 3] = white ? 255u : 0u;
    }
  }
  return makeCanvasFromPixels(width, height, pixels);
}

struct SingleMaskScene {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  std::uint32_t composition_id = 0u;
  std::uint32_t target_layer_id = 0u;
  std::uint32_t source_layer_id = 0u;
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  AnimationAPP::RasterLayerRuntimeLookup lookup;

  SingleMaskScene(
      int composition_width, int composition_height, int layer_width,
      int layer_height,
      std::unique_ptr<AnimationAPP::PaintLayerRuntime> target_canvas,
      std::unique_ptr<AnimationAPP::PaintLayerRuntime> source_canvas)
      : runtime_states(2) {
    AnimationAPP::Composition *composition =
        AnimationAPP::find_default_composition(document);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
      return;
    }

    composition_id = composition->id;
    composition->width = composition_width;
    composition->height = composition_height;
    composition->duration_frames = 1u;
    composition->onion_skin.enabled = false;
    composition->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};

    AnimationAPP::Layer *target = AnimationAPP::create_raster_layer(
        document, composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    const std::uint32_t created_target_id = target ? target->id : 0u;
    AnimationAPP::Layer *source = AnimationAPP::create_raster_layer(
        document, composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    EXPECT_NE(target, nullptr);
    EXPECT_NE(source, nullptr);
    if (!target || !source) {
      return;
    }

    target_layer_id = created_target_id;
    source_layer_id = source->id;
    composition =
        AnimationAPP::find_composition_by_id(document, composition_id);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
      return;
    }
    target = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
    source = AnimationAPP::find_layer_by_id(*composition, source_layer_id);
    EXPECT_NE(target, nullptr);
    EXPECT_NE(source, nullptr);
    if (!target || !source) {
      return;
    }

    target->content.raster.width = layer_width;
    target->content.raster.height = layer_height;
    target->content.raster.exposures.clear();
    target->content.raster.exposures.push_back({0, 1, 0u});

    source->content.raster.width = layer_width;
    source->content.raster.height = layer_height;
    source->content.raster.exposures.clear();
    source->content.raster.exposures.push_back({0, 1, 0u});

    runtime_states[0].width = layer_width;
    runtime_states[0].height = layer_height;
    runtime_states[0].paint_workspace = std::move(target_canvas);
    runtime_states[1].width = layer_width;
    runtime_states[1].height = layer_height;
    runtime_states[1].paint_workspace = std::move(source_canvas);

    bindings.push_back({composition_id, target_layer_id, 0u, 0u});
    bindings.push_back({composition_id, source_layer_id, 0u, 1u});
    lookup.bindings = &bindings;
    lookup.runtime_states = &runtime_states;

    EXPECT_TRUE(AnimationAPP::add_layer_mask(document, composition_id,
                                             target_layer_id, source_layer_id,
                                             0u, nullptr));
  }

  AnimationAPP::Composition *composition() {
    return AnimationAPP::find_composition_by_id(document, composition_id);
  }

  AnimationAPP::Layer *target() {
    AnimationAPP::Composition *comp = composition();
    return comp ? AnimationAPP::find_layer_by_id(*comp, target_layer_id)
                : nullptr;
  }

  AnimationAPP::Layer *source() {
    AnimationAPP::Composition *comp = composition();
    return comp ? AnimationAPP::find_layer_by_id(*comp, source_layer_id)
                : nullptr;
  }
};

struct MultiMaskScene {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  std::uint32_t composition_id = 0u;
  std::uint32_t target_layer_id = 0u;
  std::uint32_t source_a_layer_id = 0u;
  std::uint32_t source_b_layer_id = 0u;
  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  AnimationAPP::RasterLayerRuntimeLookup lookup;

  MultiMaskScene(
      int composition_width, int composition_height, int layer_width,
      int layer_height,
      std::unique_ptr<AnimationAPP::PaintLayerRuntime> target_canvas,
      std::unique_ptr<AnimationAPP::PaintLayerRuntime> source_a_canvas,
      std::unique_ptr<AnimationAPP::PaintLayerRuntime> source_b_canvas)
      : runtime_states(3) {
    AnimationAPP::Composition *composition =
        AnimationAPP::find_default_composition(document);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
      return;
    }

    composition_id = composition->id;
    composition->width = composition_width;
    composition->height = composition_height;
    composition->duration_frames = 1u;
    composition->onion_skin.enabled = false;
    composition->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};

    AnimationAPP::Layer *target = AnimationAPP::create_raster_layer(
        document, composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    const std::uint32_t created_target_id = target ? target->id : 0u;
    AnimationAPP::Layer *source_a = AnimationAPP::create_raster_layer(
        document, composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    const std::uint32_t created_source_a_id = source_a ? source_a->id : 0u;
    AnimationAPP::Layer *source_b = AnimationAPP::create_raster_layer(
        document, composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext);
    const std::uint32_t created_source_b_id = source_b ? source_b->id : 0u;
    EXPECT_NE(target, nullptr);
    EXPECT_NE(source_a, nullptr);
    EXPECT_NE(source_b, nullptr);
    if (!target || !source_a || !source_b) {
      return;
    }

    target_layer_id = created_target_id;
    source_a_layer_id = created_source_a_id;
    source_b_layer_id = created_source_b_id;
    composition =
        AnimationAPP::find_composition_by_id(document, composition_id);
    EXPECT_NE(composition, nullptr);
    if (!composition) {
      return;
    }
    target = AnimationAPP::find_layer_by_id(*composition, target_layer_id);
    source_a = AnimationAPP::find_layer_by_id(*composition, source_a_layer_id);
    source_b = AnimationAPP::find_layer_by_id(*composition, source_b_layer_id);
    EXPECT_NE(target, nullptr);
    EXPECT_NE(source_a, nullptr);
    EXPECT_NE(source_b, nullptr);
    if (!target || !source_a || !source_b) {
      return;
    }

    for (AnimationAPP::Layer *layer : {target, source_a, source_b}) {
      layer->content.raster.width = layer_width;
      layer->content.raster.height = layer_height;
      layer->content.raster.exposures.clear();
      layer->content.raster.exposures.push_back({0, 1, 0u});
    }

    runtime_states[0].width = layer_width;
    runtime_states[0].height = layer_height;
    runtime_states[0].paint_workspace = std::move(target_canvas);
    runtime_states[1].width = layer_width;
    runtime_states[1].height = layer_height;
    runtime_states[1].paint_workspace = std::move(source_a_canvas);
    runtime_states[2].width = layer_width;
    runtime_states[2].height = layer_height;
    runtime_states[2].paint_workspace = std::move(source_b_canvas);

    bindings.push_back({composition_id, target_layer_id, 0u, 0u});
    bindings.push_back({composition_id, source_a_layer_id, 0u, 1u});
    bindings.push_back({composition_id, source_b_layer_id, 0u, 2u});
    lookup.bindings = &bindings;
    lookup.runtime_states = &runtime_states;

    EXPECT_TRUE(AnimationAPP::add_layer_mask(document, composition_id,
                                             target_layer_id, source_a_layer_id,
                                             0u, nullptr));
    EXPECT_TRUE(AnimationAPP::add_layer_mask(document, composition_id,
                                             target_layer_id, source_b_layer_id,
                                             0u, nullptr));
  }

  AnimationAPP::Composition *composition() {
    return AnimationAPP::find_composition_by_id(document, composition_id);
  }

  AnimationAPP::Layer *target() {
    AnimationAPP::Composition *comp = composition();
    return comp ? AnimationAPP::find_layer_by_id(*comp, target_layer_id)
                : nullptr;
  }

  AnimationAPP::Layer *sourceA() {
    AnimationAPP::Composition *comp = composition();
    return comp ? AnimationAPP::find_layer_by_id(*comp, source_a_layer_id)
                : nullptr;
  }

  AnimationAPP::Layer *sourceB() {
    AnimationAPP::Composition *comp = composition();
    return comp ? AnimationAPP::find_layer_by_id(*comp, source_b_layer_id)
                : nullptr;
  }
};

void expectFramebufferPixelNear(const AnimationAPP::Framebuffer &framebuffer,
                                int x, int y, std::uint8_t r, std::uint8_t g,
                                std::uint8_t b, std::uint8_t tolerance = 20u) {
  const AnimationAPP::Texture *texture = framebuffer.getColorTexture();
  ASSERT_NE(texture, nullptr);
  const std::vector<unsigned char> pixel =
      readTexturePixel(texture->getID(), x, y);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(pixel[0], r, tolerance);
  EXPECT_NEAR(pixel[1], g, tolerance);
  EXPECT_NEAR(pixel[2], b, tolerance);
  EXPECT_GT(pixel[3], 240u);
}

bool isDarkPixel(const std::vector<unsigned char> &pixel) {
  return pixel.size() == 4u && pixel[0] < 64u && pixel[1] < 64u &&
         pixel[2] < 64u;
}

bool isLightPixel(const std::vector<unsigned char> &pixel) {
  return pixel.size() == 4u && pixel[0] > 190u && pixel[1] > 190u &&
         pixel[2] > 190u;
}

bool isMidGrayPixel(const std::vector<unsigned char> &pixel) {
  return pixel.size() == 4u && pixel[0] > 96u && pixel[0] < 160u &&
         pixel[1] > 96u && pixel[1] < 160u && pixel[2] > 96u && pixel[2] < 160u;
}

bool isCursorContrastPixel(const std::vector<unsigned char> &pixel) {
  return isDarkPixel(pixel) || isLightPixel(pixel);
}

std::vector<uint32_t> makePackedStamp(
    const glm::vec2 &position, float size, const glm::vec4 &paintColor,
    float mixAmount, float darkenAmount, float smudgePickup, float smudgeLength,
    float smudgeRadius, float smudgeBlend, const glm::vec2 &direction,
    const glm::vec2 &previousDabOffset = glm::vec2(0.0f)) {
  std::vector<uint32_t> stamp;
  stamp.reserve(AnimationAPP::PACKED_SMUDGE_STAMP_SIZE);
  (void)mixAmount;
  (void)darkenAmount;
  AnimationAPP::append_packed_smudge_stamp(
      stamp, position, size, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
      0.0f, 0.0f, paintColor, smudgePickup, smudgeLength, smudgeRadius,
      smudgeBlend, direction, previousDabOffset, 1.0f, 0.0f, 8.0f, 1.0f, 1.0f,
      1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u);
  return stamp;
}

std::vector<uint32_t> makePackedColorStamp(
    const glm::vec2 &position, float size, const glm::vec4 &paintColor,
    float hardness = 1.0f, float softness = 0.0f, float sharpness = 8.0f,
    float maskOpacity = 1.0f, float maskFlow = 1.0f, float maskRatio = 1.0f,
    const glm::vec2 &maskScatter = glm::vec2(0.0f), float maskFlipH = 0.0f,
    float maskFlipV = 0.0f) {
  std::vector<uint32_t> stamp;
  stamp.reserve(AnimationAPP::PACKED_COLOR_STAMP_SIZE);
  AnimationAPP::append_packed_color_stamp(
      stamp, position, size, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
      0.0f, 0.0f, paintColor, hardness, softness, sharpness, maskOpacity,
      maskFlow, maskRatio, maskScatter, maskFlipH, maskFlipV, 0u);
  return stamp;
}

std::vector<uint32_t> makePackedBlurStamp(const glm::vec2 &position, float size,
                                          float strength, float radius) {
  std::vector<uint32_t> stamp;
  stamp.reserve(AnimationAPP::PACKED_BLUR_STAMP_SIZE);
  AnimationAPP::append_packed_blur_stamp(
      stamp, position, size, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f,
      0.0f, 0.0f, strength, radius, 1.0f, 0.0f, 8.0f, 1.0f, 1.0f, 1.0f,
      glm::vec2(0.0f), 0.0f, 0.0f, 0u);
  return stamp;
}

std::vector<uint32_t> makePackedSoftSegment(const glm::vec2 &start,
                                            const glm::vec2 &end,
                                            float startSize, float endSize,
                                            float startOpacity, float startFlow,
                                            float endOpacity, float endFlow) {
  std::vector<uint32_t> segment;
  segment.reserve(AnimationAPP::PACKED_SOFT_SEGMENT_SIZE);
  segment.push_back(AnimationAPP::Utilities::packFixed13_3s(start.x, start.y));
  segment.push_back(AnimationAPP::Utilities::packFixed13_3s(end.x, end.y));
  segment.push_back(floatBits(startSize));
  segment.push_back(floatBits(endSize));
  segment.push_back(
      packPair16(packUnorm16(startOpacity), packUnorm16(startFlow)));
  segment.push_back(packPair16(packUnorm16(endOpacity), packUnorm16(endFlow)));
  return segment;
}

void setupPackedSoftSegmentLayout(GLuint vao, GLuint vbo) {
  constexpr GLsizei stride = static_cast<GLsizei>(
      AnimationAPP::PACKED_SOFT_SEGMENT_SIZE * sizeof(uint32_t));
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);

  glEnableVertexAttribArray(0);
  glVertexAttribIPointer(0, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(0));
  glVertexAttribDivisor(0, 1);

  glEnableVertexAttribArray(1);
  glVertexAttribIPointer(1, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(sizeof(uint32_t)));
  glVertexAttribDivisor(1, 1);

  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void *>(2 * sizeof(uint32_t)));
  glVertexAttribDivisor(2, 1);

  glEnableVertexAttribArray(3);
  glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void *>(3 * sizeof(uint32_t)));
  glVertexAttribDivisor(3, 1);

  glEnableVertexAttribArray(4);
  glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(4 * sizeof(uint32_t)));
  glVertexAttribDivisor(4, 1);

  glEnableVertexAttribArray(5);
  glVertexAttribIPointer(5, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(5 * sizeof(uint32_t)));
  glVertexAttribDivisor(5, 1);

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void setupPackedInstanceLayout(GLuint vao, GLuint vbo) {
  constexpr GLsizei stride = static_cast<GLsizei>(
      AnimationAPP::PACKED_SMUDGE_STAMP_SIZE * sizeof(uint32_t));
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);

  glEnableVertexAttribArray(0);
  glVertexAttribIPointer(0, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(0));
  glVertexAttribDivisor(0, 1);

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void *>(sizeof(uint32_t)));
  glVertexAttribDivisor(1, 1);

  const std::array<std::size_t, 14> offsets = {
      2u * sizeof(uint32_t),  3u * sizeof(uint32_t),  4u * sizeof(uint32_t),
      5u * sizeof(uint32_t),  6u * sizeof(uint32_t),  7u * sizeof(uint32_t),
      8u * sizeof(uint32_t),  9u * sizeof(uint32_t),  10u * sizeof(uint32_t),
      11u * sizeof(uint32_t), 12u * sizeof(uint32_t), 13u * sizeof(uint32_t),
      14u * sizeof(uint32_t), 15u * sizeof(uint32_t),
  };
  for (GLuint attr = 0; attr < offsets.size(); ++attr) {
    const GLuint index = attr + 2u;
    glEnableVertexAttribArray(index);
    glVertexAttribIPointer(index, 1, GL_UNSIGNED_INT, stride,
                           reinterpret_cast<const void *>(offsets[attr]));
    glVertexAttribDivisor(index, 1);
  }

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void setupPackedColorLayout(GLuint vao, GLuint vbo) {
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  constexpr GLsizei stride = static_cast<GLsizei>(
      AnimationAPP::PACKED_COLOR_STAMP_SIZE * sizeof(uint32_t));

  glEnableVertexAttribArray(0);
  glVertexAttribIPointer(0, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(0));
  glVertexAttribDivisor(0, 1);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void *>(sizeof(uint32_t)));
  glVertexAttribDivisor(1, 1);

  const std::array<std::size_t, 10> offsets = {
      2u * sizeof(uint32_t),  3u * sizeof(uint32_t), 4u * sizeof(uint32_t),
      5u * sizeof(uint32_t),  6u * sizeof(uint32_t), 7u * sizeof(uint32_t),
      8u * sizeof(uint32_t),  9u * sizeof(uint32_t), 10u * sizeof(uint32_t),
      11u * sizeof(uint32_t),
  };
  for (GLuint attr = 0; attr < offsets.size(); ++attr) {
    const GLuint index = attr + 2u;
    glEnableVertexAttribArray(index);
    glVertexAttribIPointer(index, 1, GL_UNSIGNED_INT, stride,
                           reinterpret_cast<const void *>(offsets[attr]));
    glVertexAttribDivisor(index, 1);
  }
}

void setupPackedBlurLayout(GLuint vao, GLuint vbo) {
  constexpr GLsizei stride = static_cast<GLsizei>(
      AnimationAPP::PACKED_BLUR_STAMP_SIZE * sizeof(uint32_t));
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);

  glEnableVertexAttribArray(0);
  glVertexAttribIPointer(0, 1, GL_UNSIGNED_INT, stride,
                         reinterpret_cast<const void *>(0));
  glVertexAttribDivisor(0, 1);

  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void *>(sizeof(uint32_t)));
  glVertexAttribDivisor(1, 1);

  const std::array<std::size_t, 10> offsets = {
      2u * sizeof(uint32_t),  3u * sizeof(uint32_t), 4u * sizeof(uint32_t),
      5u * sizeof(uint32_t),  6u * sizeof(uint32_t), 7u * sizeof(uint32_t),
      8u * sizeof(uint32_t),  9u * sizeof(uint32_t), 10u * sizeof(uint32_t),
      11u * sizeof(uint32_t),
  };
  for (GLuint attr = 0; attr < offsets.size(); ++attr) {
    const GLuint index = attr + 2u;
    glEnableVertexAttribArray(index);
    glVertexAttribIPointer(index, 1, GL_UNSIGNED_INT, stride,
                           reinterpret_cast<const void *>(offsets[attr]));
    glVertexAttribDivisor(index, 1);
  }

  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

class WglOpenGLFixture : public animationapp_test::GlTestFixture {};

} // namespace

TEST_F(WglOpenGLFixture, ShaderCompilesValidSource) {
  if (!supportsShaders()) {
    GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
  }

  const char *vertexSource = "#version 120\n"
                             "attribute vec2 aPos;\n"
                             "void main() {\n"
                             "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
                             "}\n";

  const char *fragmentSource = "#version 120\n"
                               "void main() {\n"
                               "  gl_FragColor = vec4(0.25, 0.5, 0.75, 1.0);\n"
                               "}\n";

  AnimationAPP::Shader shader;
  shader.setName("valid_shader_test");
  EXPECT_TRUE(shader.loadFromSource(vertexSource, fragmentSource));
  EXPECT_NE(shader.getID(), 0u);
}

TEST_F(WglOpenGLFixture, ShaderRecreateKeepsProgramUsable) {
  if (!supportsShaders()) {
    GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
  }

  const char *vertexSource = "#version 120\n"
                             "attribute vec2 aPos;\n"
                             "void main() {\n"
                             "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
                             "}\n";

  const char *fragmentSource = "#version 120\n"
                               "uniform float uMix;\n"
                               "void main() {\n"
                               "  gl_FragColor = vec4(uMix, uMix, uMix, 1.0);\n"
                               "}\n";

  AnimationAPP::Shader shader;
  shader.setName("recreate_shader_test");
  ASSERT_TRUE(shader.loadFromSource(vertexSource, fragmentSource));
  ASSERT_NE(shader.getID(), 0u);

  shader.use();
  shader.setFloat("uMix", 0.35f);
  EXPECT_EQ(glGetError(), GL_NO_ERROR);

  ASSERT_TRUE(shader.recreate());
  ASSERT_NE(shader.getID(), 0u);

  shader.use();
  GLint currentProgram = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
  EXPECT_EQ(static_cast<GLuint>(currentProgram), shader.getID());

  shader.setFloat("uMix", 0.65f);
  EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(WglOpenGLFixture, TextureClearAndReadbackMatchesExpectedColor) {
  if (!supportsFramebuffers()) {
    GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Texture texture;
  ASSERT_TRUE(texture.create("clear_readback_test", 4, 4, nullptr, GL_RGBA8,
                             GL_RGBA, GL_UNSIGNED_BYTE));

  texture.clear(1.0f, 0.0f, 0.0f, 1.0f);
  const std::vector<unsigned char> pixels = texture.read();

  ASSERT_EQ(pixels.size(), 4u * 4u * 4u);
  EXPECT_EQ(pixels[0], 255u);
  EXPECT_EQ(pixels[1], 0u);
  EXPECT_EQ(pixels[2], 0u);
  EXPECT_EQ(pixels[3], 255u);
}

TEST_F(WglOpenGLFixture, TextureSubRegionUpdateRoundTrips) {
  if (!supportsFramebuffers()) {
    GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Texture texture;
  ASSERT_TRUE(texture.create("sub_update_test", 2, 2, nullptr, GL_RGBA8,
                             GL_RGBA, GL_UNSIGNED_BYTE));
  texture.clear(0.0f, 0.0f, 0.0f, 1.0f);

  const std::array<unsigned char, 4> pixel = {10, 20, 30, 40};
  texture.update(pixel.data(), 1, 1, 1, 1);

  const std::vector<unsigned char> readback = texture.read(1, 1, 1, 1);
  ASSERT_EQ(readback.size(), 4u);
  EXPECT_EQ(readback[0], pixel[0]);
  EXPECT_EQ(readback[1], pixel[1]);
  EXPECT_EQ(readback[2], pixel[2]);
  EXPECT_EQ(readback[3], pixel[3]);
}

TEST_F(WglOpenGLFixture, FramebufferRecreatePreservesAttachmentConfiguration) {
  if (!supportsFramebuffers()) {
    GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer framebuffer;
  ASSERT_TRUE(framebuffer.create("framebuffer_recreate_test", 8, 6, true,
                                 GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                                 GL_NEAREST, GL_REPEAT));
  ASSERT_TRUE(framebuffer.isValid());
  EXPECT_EQ(framebuffer.getWidth(), 8);
  EXPECT_EQ(framebuffer.getHeight(), 6);

  glBindTexture(GL_TEXTURE_2D, framebuffer.getColorTexture()->getID());
  GLint minFilter = 0;
  GLint magFilter = 0;
  GLint wrapS = 0;
  GLint wrapT = 0;
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
  EXPECT_EQ(minFilter, GL_NEAREST);
  EXPECT_EQ(magFilter, GL_NEAREST);
  EXPECT_EQ(wrapS, GL_REPEAT);
  EXPECT_EQ(wrapT, GL_REPEAT);

  AnimationAPP::GlHelpers::bindFramebuffer(framebuffer, false);
  GLint depthAttachmentType = GL_NONE;
  glGetFramebufferAttachmentParameteriv(
      GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
      GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &depthAttachmentType);
  EXPECT_EQ(depthAttachmentType, GL_RENDERBUFFER);
  AnimationAPP::GlHelpers::bindDefaultFramebuffer();

  ASSERT_TRUE(framebuffer.recreate());
  EXPECT_TRUE(framebuffer.isValid());
  EXPECT_EQ(framebuffer.getWidth(), 8);
  EXPECT_EQ(framebuffer.getHeight(), 6);

  glBindTexture(GL_TEXTURE_2D, framebuffer.getColorTexture()->getID());
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
  glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
  EXPECT_EQ(minFilter, GL_NEAREST);
  EXPECT_EQ(magFilter, GL_NEAREST);
  EXPECT_EQ(wrapS, GL_REPEAT);
  EXPECT_EQ(wrapT, GL_REPEAT);

  AnimationAPP::GlHelpers::bindFramebuffer(framebuffer, false);
  EXPECT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
  AnimationAPP::GlHelpers::bindDefaultFramebuffer();

  AnimationAPP::GlHelpers::clearFramebuffer(framebuffer, 0.0f, 1.0f, 0.0f,
                                            1.0f);
  std::vector<unsigned char> readback =
      framebuffer.getColorTexture()->read(0, 0, 1, 1);

  ASSERT_EQ(readback.size(), 4u);
  EXPECT_EQ(readback[0], 0u);
  EXPECT_EQ(readback[1], 255u);
  EXPECT_EQ(readback[2], 0u);
  EXPECT_EQ(readback[3], 255u);
}

TEST_F(WglOpenGLFixture,
       RasterPaintTargetsRecreateMaintainsPingPongInvariants) {
  if (!supportsFramebuffers()) {
    GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
  }

  AnimationAPP::RasterPaintTargets targets;
  ASSERT_TRUE(targets.initialize(16, 12));
  ASSERT_TRUE(targets.scratch && targets.scratch->isValid());
  ASSERT_TRUE(targets.buffer_a && targets.buffer_a->isValid());
  ASSERT_TRUE(targets.buffer_b && targets.buffer_b->isValid());
  ASSERT_NE(targets.clean_source, nullptr);
  ASSERT_NE(targets.work_dest, nullptr);
  EXPECT_NE(targets.clean_source, targets.work_dest);

  ASSERT_TRUE(targets.selectScratchFormat(true));
  EXPECT_TRUE(targets.scratch_stores_color);
  ASSERT_TRUE(targets.selectScratchFormat(false));
  EXPECT_FALSE(targets.scratch_stores_color);

  AnimationAPP::Framebuffer *before_canvas_read = targets.clean_source;
  AnimationAPP::Framebuffer *before_canvas_write = targets.work_dest;
  targets.swapCanvasPingPong();
  EXPECT_EQ(targets.clean_source, before_canvas_write);
  EXPECT_EQ(targets.work_dest, before_canvas_read);

  ASSERT_TRUE(targets.recreate(10, 8));
  EXPECT_EQ(targets.width, 10);
  EXPECT_EQ(targets.height, 8);
  ASSERT_NE(targets.clean_source, nullptr);
  ASSERT_NE(targets.work_dest, nullptr);
  EXPECT_NE(targets.clean_source, targets.work_dest);
}

TEST_F(WglOpenGLFixture, SoftMaskSegmentShaderKeepsSweptFalloffAndMaxOpacity) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_soft_mask_segment");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, true),
      staticBrushFragmentSource(brushFrag, 0, 0, 0, 0, true)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 0.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 2;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("soft_mask_segment", 64, 64, false, GL_R16F,
                                GL_RED, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  setupPackedSoftSegmentLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection =
      glm::ortho(0.0f, 64.0f, 64.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 64.0f, 1.0f / 64.0f);

  auto renderSegments = [&](const std::vector<uint32_t> &segments) {
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 64, 64);
    AnimationAPP::ScopedBlendState blend_max(
        AnimationAPP::GlHelpers::BlendMode::Max);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, segments.size() * sizeof(uint32_t),
                 segments.data(), GL_STREAM_DRAW);
    glBindVertexArray(vao);
    glDrawArraysInstanced(
        GL_TRIANGLE_STRIP, 0, 4,
        static_cast<GLsizei>(segments.size() /
                             AnimationAPP::PACKED_SOFT_SEGMENT_SIZE));
    glBindVertexArray(0);
    return scratchFbo.getColorTexture()->read();
  };

  auto sample = [](const std::vector<unsigned char> &pixels, int x, int y) {
    return static_cast<int>(pixels[static_cast<std::size_t>(y * 64 + x)]);
  };

  const std::vector<uint32_t> line =
      makePackedSoftSegment(glm::vec2(12.0f, 32.0f), glm::vec2(52.0f, 32.0f),
                            20.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f);
  const std::vector<unsigned char> linePixels = renderSegments(line);
  ASSERT_EQ(linePixels.size(), 64u * 64u);
  const int lineCenter = sample(linePixels, 32, 32);
  const int lineSoftEdge = sample(linePixels, 32, 39);
  const int lineOutside = sample(linePixels, 32, 44);
  EXPECT_GT(lineCenter, 220);
  EXPECT_GT(lineSoftEdge, 0);
  EXPECT_LT(lineSoftEdge, lineCenter / 2);
  EXPECT_EQ(lineOutside, 0);

  const std::vector<uint32_t> tap =
      makePackedSoftSegment(glm::vec2(32.0f, 32.0f), glm::vec2(32.0f, 32.0f),
                            20.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f);
  const std::vector<unsigned char> tapPixels = renderSegments(tap);
  EXPECT_GT(sample(tapPixels, 32, 32), 220);
  EXPECT_GT(sample(tapPixels, 32, 39), 0);
  EXPECT_LT(sample(tapPixels, 32, 39), sample(tapPixels, 32, 32) / 2);

  const std::vector<uint32_t> upperLine =
      makePackedSoftSegment(glm::vec2(12.0f, 18.0f), glm::vec2(52.0f, 18.0f),
                            20.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f);
  const std::vector<unsigned char> upperLinePixels = renderSegments(upperLine);
  EXPECT_GT(sample(upperLinePixels, 32, 64 - 18), 220);
  EXPECT_EQ(sample(upperLinePixels, 32, 18), 0);

  std::vector<uint32_t> crossing =
      makePackedSoftSegment(glm::vec2(12.0f, 12.0f), glm::vec2(52.0f, 52.0f),
                            20.0f, 20.0f, 0.45f, 1.0f, 0.45f, 1.0f);
  const std::vector<uint32_t> crossingB =
      makePackedSoftSegment(glm::vec2(52.0f, 12.0f), glm::vec2(12.0f, 52.0f),
                            20.0f, 20.0f, 0.45f, 1.0f, 0.45f, 1.0f);
  crossing.insert(crossing.end(), crossingB.begin(), crossingB.end());
  const std::vector<unsigned char> crossingPixels = renderSegments(crossing);
  const int crossingCenter = sample(crossingPixels, 32, 32);
  EXPECT_GT(crossingCenter, 95);
  EXPECT_LT(crossingCenter, 130);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, SoftMaskIncrementalSegmentsStayStrokeScoped) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string compositeFrag =
      readTextFile(root / "assets" / "shaders" / "stroke_composite.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(compositeFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_soft_mask_incremental");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, true),
      staticBrushFragmentSource(brushFrag, 0, 0, 0, 0, true)));

  AnimationAPP::Shader compositeShader;
  compositeShader.setName("composite_soft_mask_incremental");
  ASSERT_TRUE(compositeShader.loadFromSource(compositeVert, compositeFrag));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 0.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 2;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);

  const GLuint brushBlockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(brushBlockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), brushBlockIndex, 0);
  const GLuint compositeBlockIndex =
      glGetUniformBlockIndex(compositeShader.getID(), "bufferBrushSettings");
  ASSERT_NE(compositeBlockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(compositeShader.getID(), compositeBlockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("soft_mask_incremental_scratch", 64, 64, false,
                                GL_R16F, GL_RED, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));
  AnimationAPP::Framebuffer cleanFbo;
  ASSERT_TRUE(cleanFbo.create("soft_mask_incremental_clean", 64, 64, false,
                              GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                              GL_CLAMP_TO_EDGE));
  AnimationAPP::Framebuffer workFbo;
  ASSERT_TRUE(workFbo.create("soft_mask_incremental_work", 64, 64, false,
                             GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                             GL_CLAMP_TO_EDGE));

  const std::vector<uint32_t> firstSegment =
      makePackedSoftSegment(glm::vec2(8.0f, 32.0f), glm::vec2(32.0f, 32.0f),
                            20.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f);
  const std::vector<uint32_t> secondSegment =
      makePackedSoftSegment(glm::vec2(32.0f, 32.0f), glm::vec2(56.0f, 32.0f),
                            20.0f, 20.0f, 1.0f, 1.0f, 1.0f, 1.0f);

  GLuint segmentVao = 0;
  GLuint segmentVbo = 0;
  GLuint screenVao = 0;
  glGenVertexArrays(1, &segmentVao);
  glGenBuffers(1, &segmentVbo);
  glGenVertexArrays(1, &screenVao);
  setupPackedSoftSegmentLayout(segmentVao, segmentVbo);

  brushShader.use();
  const glm::mat4 projection =
      glm::ortho(0.0f, 64.0f, 64.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 64.0f, 1.0f / 64.0f);

  compositeShader.use();
  compositeShader.setInt("uCanvas", 0);
  compositeShader.setInt("uScratch", 1);
  compositeShader.setInt("uNoiseMap", 2);
  compositeShader.setInt("uScratchStoresColor", 0);

  auto drawSoftSegment = [&](const std::vector<uint32_t> &segment) {
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 64, 64);
    AnimationAPP::ScopedBlendState blend_max(
        AnimationAPP::GlHelpers::BlendMode::Max);
    brushShader.use();
    glBindBuffer(GL_ARRAY_BUFFER, segmentVbo);
    glBufferData(GL_ARRAY_BUFFER, segment.size() * sizeof(uint32_t),
                 segment.data(), GL_STREAM_DRAW);
    glBindVertexArray(segmentVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    glBindVertexArray(0);
  };

  auto composite = [&]() {
    AnimationAPP::GlHelpers::bindFramebuffer(workFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 64, 64);
    animationapp_test::ScopedBlendDisable blend_disabled;
    animationapp_test::ScopedFramebuffersRgbDisable srgb_disabled;
    compositeShader.use();
    glActiveTexture(GL_TEXTURE0);
    cleanFbo.getColorTexture()->bind(0);
    glActiveTexture(GL_TEXTURE1);
    scratchFbo.getColorTexture()->bind(1);
    glBindVertexArray(screenVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
  };

  auto bakeWorkIntoClean = [&]() {
    AnimationAPP::GlHelpers::bindFramebuffer(workFbo, false,
                                             GL_READ_FRAMEBUFFER);
    AnimationAPP::GlHelpers::bindFramebuffer(cleanFbo, false,
                                             GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(0, 0, 64, 64, 0, 0, 64, 64, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
  };

  auto sampleWork = [&](int x, int y) {
    const std::vector<unsigned char> pixel =
        workFbo.getColorTexture()->read(x, y, 1, 1);
    EXPECT_EQ(pixel.size(), 4u);
    return pixel.empty() ? 0 : static_cast<int>(pixel[0]);
  };

  AnimationAPP::GlHelpers::clearFramebuffer(cleanFbo, 1.0f, 1.0f, 1.0f, 1.0f);
  AnimationAPP::GlHelpers::clearFramebuffer(workFbo, 1.0f, 1.0f, 1.0f, 1.0f);
  AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f, 0.0f);
  drawSoftSegment(firstSegment);
  drawSoftSegment(secondSegment);
  composite();
  const int strokeScopedJointEdge = sampleWork(32, 39);
  const int strokeScopedMidEdge = sampleWork(20, 39);

  AnimationAPP::GlHelpers::clearFramebuffer(cleanFbo, 1.0f, 1.0f, 1.0f, 1.0f);
  AnimationAPP::GlHelpers::clearFramebuffer(workFbo, 1.0f, 1.0f, 1.0f, 1.0f);
  AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f, 0.0f);
  drawSoftSegment(firstSegment);
  composite();
  bakeWorkIntoClean();
  AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f, 0.0f);
  drawSoftSegment(secondSegment);
  composite();
  const int bakedJointEdge = sampleWork(32, 39);

  EXPECT_NEAR(strokeScopedJointEdge, strokeScopedMidEdge, 5);
  EXPECT_LT(bakedJointEdge, strokeScopedJointEdge - 20)
      << "Baking soft-mask batches into clean canvas creates dark joint blobs";

  glDeleteVertexArrays(1, &segmentVao);
  glDeleteVertexArrays(1, &screenVao);
  glDeleteBuffers(1, &segmentVbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, ProjectBrushAndCompositeShadersCompile) {
  if (!supportsShaders()) {
    GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string compositeFrag =
      readTextFile(root / "assets" / "shaders" / "stroke_composite.frag");
  const std::string filterApplyFrag =
      readTextFile(root / "assets" / "shaders" / "filter_apply.frag");
  const std::string sourceOverFrag =
      readTextFile(root / "assets" / "shaders" / "source_over.frag");
  const std::string presentFrag =
      readTextFile(root / "assets" / "shaders" / "present.frag");

  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(compositeFrag.empty());
  ASSERT_FALSE(filterApplyFrag.empty());
  ASSERT_FALSE(sourceOverFrag.empty());
  ASSERT_FALSE(presentFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("project_brush_shader");
  EXPECT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      brushFrag));

  struct BrushVariantCase {
    const char *name;
    int outputColor;
    int samplesCanvas;
    int tool;
    int smudgeMode;
    int outputFilter;
  };
  const BrushVariantCase variants[] = {
      {"brush_variant_coverage", 0, 0, 0, 0, 0},
      {"brush_variant_color", 1, 0, 0, 0, 0},
      {"brush_variant_color_mix", 1, 1, 0, 0, 0},
      {"brush_variant_smudge_smear", 1, 1, 1, 0, 1},
      {"brush_variant_smudge_blender", 1, 1, 1, 2, 1},
      {"brush_variant_smudge_krita_smear", 1, 1, 1, 3, 1},
      {"brush_variant_smudge_krita_dull", 1, 1, 1, 4, 1},
      {"brush_variant_blur", 1, 1, 2, 0, 1},
      {"brush_variant_liquify", 1, 1, 3, 0, 1},
  };
  for (const BrushVariantCase &variant : variants) {
    AnimationAPP::Shader variantShader;
    variantShader.setName(variant.name);
    const std::string variantFrag = staticBrushFragmentSource(
        brushFrag, variant.outputColor, variant.samplesCanvas, variant.tool,
        variant.smudgeMode, false, variant.outputFilter != 0);
    ASSERT_FALSE(variantFrag.empty());
    EXPECT_TRUE(variantShader.loadFromSource(
        staticBrushVertexSource(brushVert, false, true, false, false, true),
        variantFrag))
        << variant.name;
  }

  AnimationAPP::Shader compositeShader;
  compositeShader.setName("project_composite_shader");
  EXPECT_TRUE(compositeShader.loadFromSource(compositeVert, compositeFrag));

  AnimationAPP::Shader filterApplyShader;
  filterApplyShader.setName("project_filter_apply_shader");
  EXPECT_TRUE(filterApplyShader.loadFromSource(compositeVert, filterApplyFrag));

  AnimationAPP::Shader sourceOverShader;
  sourceOverShader.setName("project_source_over_shader");
  EXPECT_TRUE(sourceOverShader.loadFromSource(compositeVert, sourceOverFrag));

  AnimationAPP::Shader presentShader;
  presentShader.setName("project_present_shader");
  EXPECT_TRUE(presentShader.loadFromSource(compositeVert, presentFrag));
}

TEST_F(WglOpenGLFixture, CompositeShaderPaintsBlackOverWhiteWithScratchColor) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string compositeFrag =
      readTextFile(root / "assets" / "shaders" / "stroke_composite.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(compositeFrag.empty());

  AnimationAPP::Shader compositeShader;
  compositeShader.setName("composite_black_over_white");
  ASSERT_TRUE(compositeShader.loadFromSource(compositeVert, compositeFrag));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(compositeShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(compositeShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  const std::array<unsigned char, 4> white = {255, 255, 255, 255};
  const std::array<float, 4> scratchBlack = {0.0f, 0.0f, 0.0f, 1.0f};
  const std::array<unsigned char, 4> noiseWhite = {255, 255, 255, 255};

  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("canvas_white", 1, 1, white.data(), GL_RGBA8,
                               GL_RGBA, GL_UNSIGNED_BYTE));
  AnimationAPP::Texture scratchTex;
  ASSERT_TRUE(scratchTex.create("scratch_black", 1, 1, scratchBlack.data(),
                                GL_RGBA16F, GL_RGBA, GL_FLOAT));
  AnimationAPP::Texture noiseTex;
  ASSERT_TRUE(noiseTex.create("noise_white", 1, 1, noiseWhite.data(), GL_RGBA8,
                              GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("composite_out", 1, 1, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(outFbo, 1.0f, 1.0f, 1.0f, 1.0f);
  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  compositeShader.use();
  compositeShader.setInt("uCanvas", 0);
  compositeShader.setInt("uScratch", 1);
  compositeShader.setInt("uNoiseMap", 2);
  compositeShader.setInt("uScratchStoresColor", 1);
  canvasTex.bind(0);
  scratchTex.bind(1);
  noiseTex.bind(2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  const std::vector<unsigned char> pixel =
      outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 16u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
  EXPECT_GT(pixel[3], 240u);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, CompositeShaderEraserReducesAlphaOnly) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string compositeFrag =
      readTextFile(root / "assets" / "shaders" / "stroke_composite.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(compositeFrag.empty());

  AnimationAPP::Shader compositeShader;
  compositeShader.setName("composite_eraser_alpha");
  ASSERT_TRUE(compositeShader.loadFromSource(compositeVert, compositeFrag));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = -1;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(compositeShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(compositeShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  const std::array<unsigned char, 4> red = {255, 0, 0, 255};
  const float halfCoverage = 0.5f;
  const std::array<unsigned char, 4> noiseWhite = {255, 255, 255, 255};

  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("eraser_canvas_red", 1, 1, red.data(), GL_RGBA8,
                               GL_RGBA, GL_UNSIGNED_BYTE));
  AnimationAPP::Texture scratchTex;
  ASSERT_TRUE(scratchTex.create("eraser_scratch_half", 1, 1, &halfCoverage,
                                GL_R16F, GL_RED, GL_FLOAT));
  AnimationAPP::Texture noiseTex;
  ASSERT_TRUE(noiseTex.create("eraser_noise_white", 1, 1, noiseWhite.data(),
                              GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("eraser_out", 1, 1, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  compositeShader.use();
  compositeShader.setInt("uCanvas", 0);
  compositeShader.setInt("uScratch", 1);
  compositeShader.setInt("uNoiseMap", 2);
  compositeShader.setInt("uScratchStoresColor", 0);
  canvasTex.bind(0);
  scratchTex.bind(1);
  noiseTex.bind(2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  std::vector<unsigned char> pixel = outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 240u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
  EXPECT_NEAR(static_cast<int>(pixel[3]), 128, 3);

  const float fullCoverage = 1.0f;
  ASSERT_TRUE(scratchTex.create("eraser_scratch_full", 1, 1, &fullCoverage,
                                GL_R16F, GL_RED, GL_FLOAT));
  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport full_viewport(0, 0, 1, 1);
  canvasTex.bind(0);
  scratchTex.bind(1);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  pixel = outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 8u);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_LT(pixel[2], 8u);
  EXPECT_LT(pixel[3], 8u);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, FilterApplyIgnoresInvalidMask) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string filterApplyFrag =
      readTextFile(root / "assets" / "shaders" / "filter_apply.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(filterApplyFrag.empty());

  AnimationAPP::Shader filterApplyShader;
  filterApplyShader.setName("filter_apply_invalid_mask");
  ASSERT_TRUE(filterApplyShader.loadFromSource(compositeVert, filterApplyFrag));

  const std::array<unsigned char, 4> white = {255, 255, 255, 255};
  const std::array<float, 4> transparentBlack = {0.0f, 0.0f, 0.0f, 0.0f};
  const float invalidMask = 0.0f;

  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("filter_apply_invalid_canvas_white", 1, 1,
                               white.data(), GL_RGBA8, GL_RGBA,
                               GL_UNSIGNED_BYTE));
  AnimationAPP::Texture resultTex;
  ASSERT_TRUE(resultTex.create("filter_apply_invalid_result", 1, 1,
                               transparentBlack.data(), GL_RGBA16F, GL_RGBA,
                               GL_FLOAT));
  AnimationAPP::Texture maskTex;
  ASSERT_TRUE(maskTex.create("filter_apply_invalid_mask", 1, 1, &invalidMask,
                             GL_R16F, GL_RED, GL_FLOAT));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("filter_apply_invalid_out", 1, 1, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;
  filterApplyShader.use();
  filterApplyShader.setInt("uCanvas", 0);
  filterApplyShader.setInt("uFilterResult", 1);
  filterApplyShader.setInt("uFilterMask", 2);
  canvasTex.bind(0);
  resultTex.bind(1);
  maskTex.bind(2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  const std::vector<unsigned char> pixel =
      outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 245u);
  EXPECT_GT(pixel[1], 245u);
  EXPECT_GT(pixel[2], 245u);
  EXPECT_GT(pixel[3], 245u);

  glDeleteVertexArrays(1, &vao);
}

TEST_F(WglOpenGLFixture,
       CompositeShaderStoresStraightColorOverTransparentDestination) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string compositeFrag =
      readTextFile(root / "assets" / "shaders" / "stroke_composite.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(compositeFrag.empty());

  AnimationAPP::Shader compositeShader;
  compositeShader.setName("composite_straight_alpha_output");
  ASSERT_TRUE(compositeShader.loadFromSource(compositeVert, compositeFrag));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(compositeShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(compositeShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  const std::array<unsigned char, 4> transparent = {0, 0, 0, 0};
  const std::array<float, 4> scratchHalfWhitePremul = {0.5f, 0.5f, 0.5f, 0.5f};
  const std::array<unsigned char, 4> noiseWhite = {255, 255, 255, 255};

  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("straight_alpha_canvas_transparent", 1, 1,
                               transparent.data(), GL_RGBA8, GL_RGBA,
                               GL_UNSIGNED_BYTE));
  AnimationAPP::Texture scratchTex;
  ASSERT_TRUE(scratchTex.create("straight_alpha_scratch_white", 1, 1,
                                scratchHalfWhitePremul.data(), GL_RGBA16F,
                                GL_RGBA, GL_FLOAT));
  AnimationAPP::Texture noiseTex;
  ASSERT_TRUE(noiseTex.create("straight_alpha_noise_white", 1, 1,
                              noiseWhite.data(), GL_RGBA8, GL_RGBA,
                              GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("straight_alpha_composite_out", 1, 1, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  AnimationAPP::GlHelpers::clearFramebuffer(outFbo, 0.0f, 0.0f, 0.0f, 0.0f);
  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;

  compositeShader.use();
  compositeShader.setInt("uCanvas", 0);
  compositeShader.setInt("uScratch", 1);
  compositeShader.setInt("uNoiseMap", 2);
  compositeShader.setInt("uScratchStoresColor", 1);
  canvasTex.bind(0);
  scratchTex.bind(1);
  noiseTex.bind(2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  std::vector<unsigned char> pixel = outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 245u);
  EXPECT_GT(pixel[1], 245u);
  EXPECT_GT(pixel[2], 245u);
  EXPECT_NEAR(static_cast<int>(pixel[3]), 128, 8)
      << "Paint targets store straight RGBA, not premultiplied RGB";

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, FilterApplyCanReduceDestinationAlpha) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string filterApplyFrag =
      readTextFile(root / "assets" / "shaders" / "filter_apply.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(filterApplyFrag.empty());

  AnimationAPP::Shader filterApplyShader;
  filterApplyShader.setName("filter_apply_reduces_alpha");
  ASSERT_TRUE(filterApplyShader.loadFromSource(compositeVert, filterApplyFrag));

  const std::array<unsigned char, 4> opaqueGreen = {0, 255, 0, 255};
  const std::array<float, 4> filterResultQuarterAlpha = {0.0f, 0.0f, 0.0f,
                                                         0.25f};
  const float validMask = 1.0f;

  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("filter_result_canvas_green", 1, 1,
                               opaqueGreen.data(), GL_RGBA8, GL_RGBA,
                               GL_UNSIGNED_BYTE));
  AnimationAPP::Texture resultTex;
  ASSERT_TRUE(resultTex.create("filter_result_straight", 1, 1,
                               filterResultQuarterAlpha.data(), GL_RGBA16F,
                               GL_RGBA, GL_FLOAT));
  AnimationAPP::Texture maskTex;
  ASSERT_TRUE(maskTex.create("filter_result_mask", 1, 1, &validMask, GL_R16F,
                             GL_RED, GL_FLOAT));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("filter_result_out", 1, 1, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);

  AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;

  filterApplyShader.use();
  filterApplyShader.setInt("uCanvas", 0);
  filterApplyShader.setInt("uFilterResult", 1);
  filterApplyShader.setInt("uFilterMask", 2);
  canvasTex.bind(0);
  resultTex.bind(1);
  maskTex.bind(2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

  const std::vector<unsigned char> pixel =
      outFbo.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_NEAR(static_cast<int>(pixel[3]), 64, 8)
      << "Filter result replacement must be able to reduce opaque destination "
         "alpha";

  glDeleteVertexArrays(1, &vao);
}

TEST_F(WglOpenGLFixture, BrushShaderMaskOpacityFlowReduceCoverage) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_mask_opacity_flow");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, false),
      staticBrushFragmentSource(brushFrag, 1, 0, 0, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  const std::array<unsigned char, 4> whiteMask{255u, 255u, 255u, 255u};
  AnimationAPP::Texture maskTex;
  ASSERT_TRUE(maskTex.create("mask_white", 1, 1, whiteMask.data(), GL_RGBA8,
                             GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer outFbo;
  ASSERT_TRUE(outFbo.create("brush_mask_out", 8, 8, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  setupPackedColorLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 1);
  brushShader.setInt("uMaskBrushTip", 7);
  brushShader.setInt("uMaskUseTexture", 1);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  maskTex.bind(7);

  auto drawAndReadCenterAlpha =
      [&](const std::vector<uint32_t> &instance) -> unsigned char {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
                 instance.data(), GL_STREAM_DRAW);
    AnimationAPP::GlHelpers::clearFramebuffer(outFbo, 0.0f, 0.0f, 0.0f, 0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(outFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    const std::vector<unsigned char> pixels =
        outFbo.getColorTexture()->read(0, 0, 8, 8);
    EXPECT_EQ(pixels.size(), 8u * 8u * 4u);
    return pixels[(4u * 8u + 4u) * 4u + 3u];
  };

  const unsigned char fullAlpha = drawAndReadCenterAlpha(
      makePackedColorStamp(glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(1.0f)));
  const unsigned char reducedAlpha = drawAndReadCenterAlpha(
      makePackedColorStamp(glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(1.0f), 1.0f,
                           0.0f, 8.0f, 0.5f, 0.5f));

  EXPECT_GT(fullAlpha, 200u);
  EXPECT_LT(reducedAlpha, fullAlpha / 2u);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, BrushShaderSmudgeAndMixSampleCanvasColor) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_smudge_mix_sample");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      staticBrushFragmentSource(brushFrag, 1, 1, 1, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  std::vector<unsigned char> blueCanvas(8u * 8u * 4u, 0u);
  for (std::size_t i = 0; i < blueCanvas.size(); i += 4) {
    blueCanvas[i + 2] = 255u;
    blueCanvas[i + 3] = 255u;
  }
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("canvas_blue", 8, 8, blueCanvas.data(), GL_RGBA8,
                               GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_out", 8, 8, false, GL_RGBA16F, GL_RGBA,
                                GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f, 0.0f);
  AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
  animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
  animationapp_test::ScopedBlendDisable blend_disabled;

  const std::vector<uint32_t> instance = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(1.0f, 0.0f, 0.0f, 1.0f), 1.0f,
      0.0f, 1.0f, 0.3f, 0.4f, 0.2f, glm::vec2(1.0f, 0.0f));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
               instance.data(), GL_STREAM_DRAW);
  setupPackedInstanceLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  canvasTex.bind(6);

  glBindVertexArray(vao);
  glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);

  const std::vector<unsigned char> pixels =
      scratchFbo.getColorTexture()->read(0, 0, 8, 8);
  ASSERT_EQ(pixels.size(), 8u * 8u * 4u);
  int chosenIndex = -1;
  for (std::size_t i = 0; i < pixels.size(); i += 4) {
    if (static_cast<int>(pixels[i]) + static_cast<int>(pixels[i + 1]) +
            static_cast<int>(pixels[i + 2]) >
        0) {
      chosenIndex = static_cast<int>(i);
      break;
    }
  }
  ASSERT_GE(chosenIndex, 0)
      << "Brush stamp produced no filter result in scratch buffer";
  EXPECT_GT(pixels[chosenIndex + 2], pixels[chosenIndex + 0])
      << "Expected sampled smudge/mix path to shift red paint toward blue "
         "canvas";

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, BrushShaderTransparentSmudgeSamplesCanvasColor) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_transparent_smudge_sample");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      staticBrushFragmentSource(brushFrag, 1, 1, 1, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  std::vector<unsigned char> greenCanvas(8u * 8u * 4u, 0u);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * 8 + x) * 4u;
      greenCanvas[i + 1] = 255u;
      greenCanvas[i + 3] = x < 4 ? 255u : 0u;
    }
  }
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("canvas_green", 8, 8, greenCanvas.data(),
                               GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_transparent_smudge", 8, 8, false,
                                GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));
  const std::vector<uint32_t> instance = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f,
      0.0f, 1.0f, 0.3f, 0.4f, 1.0f, glm::vec2(1.0f, 0.0f));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
               instance.data(), GL_STREAM_DRAW);
  setupPackedInstanceLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  canvasTex.bind(6);

  auto renderMode = [&](int mode) {
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    const std::string modeFrag =
        staticBrushFragmentSource(brushFrag, 1, 1, 1, mode);
    EXPECT_FALSE(modeFrag.empty());
    if (!brushShader.loadFromSource(
            staticBrushVertexSource(brushVert, false, true, false, false, true),
            modeFrag)) {
      return std::vector<unsigned char>{};
    }
    const GLuint modeBlockIndex =
        glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
    EXPECT_NE(modeBlockIndex, GL_INVALID_INDEX);
    glUniformBlockBinding(brushShader.getID(), modeBlockIndex, 0);
    brushShader.use();
    brushShader.setMat4("uProjection", glm::value_ptr(projection));
    brushShader.setInt("uCanvasState", 6);
    brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
    brushShader.setInt("uUseTexture", 0);
    brushShader.setInt("uUseTextureArray", 0);
    brushShader.setInt("uLayerCount", 0);
    brushShader.setInt("uMaskingEnabled", 0);
    brushShader.setInt("uMaskUseTexture", 0);
    brushShader.setInt("uMaskUseTextureArray", 0);
    brushShader.setInt("uMaskLayerCount", 0);
    brushShader.setInt("uMaskCompositeOp", 0);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    return scratchFbo.getColorTexture()->read(0, 0, 8, 8);
  };

  std::vector<unsigned char> pixels = renderMode(0);
  ASSERT_EQ(pixels.size(), 8u * 8u * 4u);
  int chosenIndex = -1;
  for (std::size_t i = 0; i < pixels.size(); i += 4) {
    if (static_cast<int>(pixels[i]) + static_cast<int>(pixels[i + 1]) +
            static_cast<int>(pixels[i + 2]) >
        0) {
      chosenIndex = static_cast<int>(i);
      break;
    }
  }
  ASSERT_GE(chosenIndex, 0)
      << "Transparent smudge stamp produced no filter result";
  EXPECT_GT(pixels[chosenIndex + 1], 180u)
      << "Expected transparent smudge to use canvas color, not black paint";
  EXPECT_LT(pixels[chosenIndex + 0], 32u);
  EXPECT_LT(pixels[chosenIndex + 2], 32u);

  pixels = renderMode(2);
  ASSERT_EQ(pixels.size(), 8u * 8u * 4u);
  chosenIndex = -1;
  for (std::size_t i = 0; i < pixels.size(); i += 4) {
    if (static_cast<int>(pixels[i]) + static_cast<int>(pixels[i + 1]) +
            static_cast<int>(pixels[i + 2]) >
        0) {
      chosenIndex = static_cast<int>(i);
      break;
    }
  }
  ASSERT_GE(chosenIndex, 0)
      << "Blender transparent smudge stamp produced no filter result";
  EXPECT_GT(pixels[chosenIndex + 1], 180u)
      << "Expected Blender to preserve green source chroma";
  EXPECT_LT(pixels[chosenIndex + 0], 16u)
      << "Blender should not inject luma into red on a green source";
  EXPECT_LT(pixels[chosenIndex + 2], 16u)
      << "Blender should not inject luma into blue on a green source";

  const std::vector<uint32_t> opaqueNoColorBlend = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), 0.0f,
      0.0f, 1.0f, 0.3f, 0.4f, 0.0f, glm::vec2(1.0f, 0.0f));
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, opaqueNoColorBlend.size() * sizeof(uint32_t),
               opaqueNoColorBlend.data(), GL_STREAM_DRAW);
  pixels = renderMode(0);
  ASSERT_EQ(pixels.size(), 8u * 8u * 4u);
  chosenIndex = -1;
  for (std::size_t i = 0; i < pixels.size(); i += 4) {
    if (static_cast<int>(pixels[i]) + static_cast<int>(pixels[i + 1]) +
            static_cast<int>(pixels[i + 2]) >
        0) {
      chosenIndex = static_cast<int>(i);
      break;
    }
  }
  ASSERT_GE(chosenIndex, 0);
  EXPECT_GT(pixels[chosenIndex + 1], 180u)
      << "Smudge colorBlend=0 should not inject opaque black brush color";
  EXPECT_LT(pixels[chosenIndex + 0], 32u);
  EXPECT_LT(pixels[chosenIndex + 2], 32u);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, BrushShaderBlurToolSamplesLiveCanvasInLinearRgb) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_blur_tool_linear_rgb");
  const std::string blurFrag = staticBrushFragmentSource(brushFrag, 1, 1, 2, 0);
  ASSERT_FALSE(blurFrag.empty());
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, false, false, true, false),
      blurFrag));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  const std::vector<uint32_t> instance =
      makePackedBlurStamp(glm::vec2(4.0f, 4.0f), 7.0f, 1.0f, 1.0f);

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
               instance.data(), GL_STREAM_DRAW);
  setupPackedBlurLayout(vao, vbo);

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_blur_tool", 8, 8, false, GL_RGBA16F,
                                GL_RGBA, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);

  auto renderPixel = [&](AnimationAPP::Texture &canvasTex, int x, int y) {
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    brushShader.use();
    canvasTex.bind(6);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    const std::vector<unsigned char> pixels =
        scratchFbo.getColorTexture()->read(x, y, 1, 1);
    EXPECT_EQ(pixels.size(), 4u);
    return pixels;
  };
  auto renderCenter = [&](AnimationAPP::Texture &canvasTex) {
    return renderPixel(canvasTex, 4, 4);
  };

  std::vector<float> redGreen(8u * 8u * 4u, 0.0f);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * 8 + x) * 4u;
      redGreen[i + (x < 4 ? 0u : 1u)] = 1.0f;
      redGreen[i + 3] = 1.0f;
    }
  }
  AnimationAPP::Texture redGreenTex;
  ASSERT_TRUE(redGreenTex.create("blur_red_green", 8, 8, redGreen.data(),
                                 GL_RGBA16F, GL_RGBA, GL_FLOAT));

  const std::vector<unsigned char> edgePixel = renderCenter(redGreenTex);
  ASSERT_EQ(edgePixel.size(), 4u);
  EXPECT_GT(edgePixel[0], 48u);
  EXPECT_GT(edgePixel[1], 80u);
  EXPECT_LT(edgePixel[2], 32u);
  EXPECT_GT(edgePixel[3], 220u)
      << "Filter brush fallback stores explicit straight alpha, not a sentinel";

  const std::vector<unsigned char> flatGreenInsideBrush =
      renderPixel(redGreenTex, 6, 4);
  ASSERT_EQ(flatGreenInsideBrush.size(), 4u);
  EXPECT_EQ(flatGreenInsideBrush[3], 0u)
      << "Blur should filter local borders, not stamp a blurred blob across "
         "flat color";

  std::vector<float> green(8u * 8u * 4u, 0.0f);
  for (std::size_t i = 0; i < green.size(); i += 4) {
    green[i + 1] = 1.0f;
    green[i + 3] = 1.0f;
  }
  AnimationAPP::Texture greenTex;
  ASSERT_TRUE(greenTex.create("blur_green", 8, 8, green.data(), GL_RGBA16F,
                              GL_RGBA, GL_FLOAT));

  const std::vector<unsigned char> greenPixel = renderCenter(greenTex);
  ASSERT_EQ(greenPixel.size(), 4u);
  EXPECT_EQ(greenPixel[3], 0u)
      << "Blur should not paint anything over a uniform color area";
  EXPECT_EQ(greenPixel[0], 0u);
  EXPECT_EQ(greenPixel[1], 0u);
  EXPECT_EQ(greenPixel[2], 0u);

  std::vector<float> hiddenTransparent(8u * 8u * 4u, 0.0f);
  for (std::size_t i = 0; i < hiddenTransparent.size(); i += 4) {
    hiddenTransparent[i + 0] = 1.0f;
    hiddenTransparent[i + 1] = 1.0f;
    hiddenTransparent[i + 2] = 0.0f;
    hiddenTransparent[i + 3] = 0.0f;
  }
  AnimationAPP::Texture hiddenTex;
  ASSERT_TRUE(hiddenTex.create("blur_hidden_transparent", 8, 8,
                               hiddenTransparent.data(), GL_RGBA16F, GL_RGBA,
                               GL_FLOAT));

  const std::vector<unsigned char> hiddenPixel = renderCenter(hiddenTex);
  ASSERT_EQ(hiddenPixel.size(), 4u);
  EXPECT_EQ(hiddenPixel[3], 0u);
  EXPECT_EQ(hiddenPixel[0], 0u);
  EXPECT_EQ(hiddenPixel[1], 0u);
  EXPECT_EQ(hiddenPixel[2], 0u);

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture, PresentShaderEncodesLinearCanvasToSrgb) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string compositeVert =
      readTextFile(root / "assets" / "shaders" / "composite.vert");
  const std::string presentFrag =
      readTextFile(root / "assets" / "shaders" / "present.frag");
  ASSERT_FALSE(compositeVert.empty());
  ASSERT_FALSE(presentFrag.empty());

  AnimationAPP::Shader shader;
  shader.setName("present_linear_to_srgb");
  ASSERT_TRUE(shader.loadFromSource(compositeVert, presentFrag));

  const float linearPixel[4] = {0.25f, 0.5f, 1.0f, 1.0f};
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("present_linear_canvas", 1, 1, linearPixel,
                               GL_RGBA16F, GL_RGBA, GL_FLOAT));

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("present_output", 1, 1, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  glGenVertexArrays(1, &vao);
  AnimationAPP::GlHelpers::bindFramebuffer(output);
  animationapp_test::ScopedViewport viewport(0, 0, 1, 1);
  animationapp_test::ScopedBlendDisable blend_disabled;
  animationapp_test::ScopedFramebuffersRgbDisable srgb_disabled;
  shader.use();
  shader.setInt("uCanvas", 0);
  canvasTex.bind(0);
  glBindVertexArray(vao);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(0);

  const std::vector<unsigned char> pixel =
      output.getColorTexture()->read(0, 0, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(static_cast<int>(pixel[0]), 137, 2);
  EXPECT_NEAR(static_cast<int>(pixel[1]), 188, 2);
  EXPECT_EQ(pixel[2], 255u);
  EXPECT_EQ(pixel[3], 255u);

  glDeleteVertexArrays(1, &vao);
}

TEST_F(WglOpenGLFixture, PresentPassShowsCheckerBehindTransparentOutput) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::PresentPass presentPass;
  ASSERT_TRUE(presentPass.initialize());

  AnimationAPP::Framebuffer transparentSource;
  ASSERT_TRUE(transparentSource.create("present_transparent_source", 32, 16,
                                       false, GL_RGBA16F, GL_RGBA, GL_FLOAT,
                                       GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(transparentSource, 0.0f, 0.0f, 0.0f,
                                            0.0f);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("present_checker_output", 32, 16, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  ASSERT_TRUE(presentPass.presentToOutput(transparentSource, output));
  const std::vector<unsigned char> left =
      readTexturePixel(output.getColorTexture()->getID(), 4, 4);
  const std::vector<unsigned char> right =
      readTexturePixel(output.getColorTexture()->getID(), 20, 4);

  ASSERT_EQ(left.size(), 4u);
  ASSERT_EQ(right.size(), 4u);
  EXPECT_EQ(left[3], 255u);
  EXPECT_EQ(right[3], 255u);
  EXPECT_NE(left[0], right[0]);
  EXPECT_NE(left[1], right[1]);
  EXPECT_NE(left[2], right[2]);
}

TEST_F(WglOpenGLFixture,
       PresentPassDestRectLimitsCanvasToRequestedOutputRegion) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::PresentPass presentPass;
  ASSERT_TRUE(presentPass.initialize());

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("present_dest_rect_source", 8, 8, false, GL_RGBA16F,
                            GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, 1.0f, 0.0f, 0.0f, 1.0f);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("present_dest_rect_output", 8, 8, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  const AnimationAPP::PresentOutputRect dest_rect{
      2, // left
      1, // bottom
      4, // width
      4, // height
  };
  ASSERT_TRUE(presentPass.presentToOutput(source, output, &dest_rect));

  const std::vector<unsigned char> inside =
      readTexturePixel(output.getColorTexture()->getID(), 3, 2);
  const std::vector<unsigned char> outside_left =
      readTexturePixel(output.getColorTexture()->getID(), 1, 2);
  const std::vector<unsigned char> outside_top =
      readTexturePixel(output.getColorTexture()->getID(), 3, 6);

  ASSERT_EQ(inside.size(), 4u);
  ASSERT_EQ(outside_left.size(), 4u);
  ASSERT_EQ(outside_top.size(), 4u);

  EXPECT_NEAR(static_cast<int>(inside[0]), 255, 2);
  EXPECT_EQ(inside[1], 0u);
  EXPECT_EQ(inside[2], 0u);
  EXPECT_EQ(inside[3], 255u);

  EXPECT_EQ(outside_left[0], 0u);
  EXPECT_EQ(outside_left[1], 0u);
  EXPECT_EQ(outside_left[2], 0u);
  EXPECT_EQ(outside_left[3], 0u);

  EXPECT_EQ(outside_top[0], 0u);
  EXPECT_EQ(outside_top[1], 0u);
  EXPECT_EQ(outside_top[2], 0u);
  EXPECT_EQ(outside_top[3], 0u);
}

TEST_F(WglOpenGLFixture,
       RendererPresentationCurrentSurfaceDoesNotDoubleEncode) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::RendererPresentation presentation;
  ASSERT_TRUE(presentation.initialize());
  ASSERT_TRUE(presentation.setViewport(0, 0, 1, 1));

  const float linearPixel[4] = {0.5f, 0.5f, 0.5f, 1.0f};
  AnimationAPP::Framebuffer composition;
  ASSERT_TRUE(composition.create("present_surface_linear_source", 1, 1, false,
                                 GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                                 GL_CLAMP_TO_EDGE));
  glBindTexture(GL_TEXTURE_2D, composition.getColorTexture()->getID());
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_FLOAT, linearPixel);
  glBindTexture(GL_TEXTURE_2D, 0);

  ASSERT_TRUE(presentation.presentComposition(composition, nullptr));

  AnimationAPP::GlHelpers::bindDefaultFramebuffer(1, 1);
  glDrawBuffer(GL_BACK);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  ASSERT_TRUE(presentation.presentOutputToCurrentSurface(1, 1));

  std::array<unsigned char, 4> pixel{};
  glBindFramebuffer(GL_READ_FRAMEBUFFER, 0u);
  glReadBuffer(GL_BACK);
  AnimationAPP::ScopedPackAlignment pack_alignment(1);
  glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());

  EXPECT_NEAR(static_cast<int>(pixel[0]), 188, 2);
  EXPECT_NEAR(static_cast<int>(pixel[1]), 188, 2);
  EXPECT_NEAR(static_cast<int>(pixel[2]), 188, 2);
  EXPECT_EQ(pixel[3], 255u);
}

TEST_F(WglOpenGLFixture,
       RendererPresentationReadPixelsSyncReturnsCurrentPixels) {
  // The new readPixelsSync path is the synchronous counterpart to
  // the PBO-ring readPixels. It must return the *current* frame's
  // pixels (not 1-frame-stale) and must produce display
  // top-to-bottom rows without going through the PBO ring. The
  // first call is a warmup for the ring; readPixelsSync skips
  // the ring entirely and is safe to call on the very first
  // frame.
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::RendererPresentation presentation;
  ASSERT_TRUE(presentation.initialize());
  constexpr int kWidth = 4;
  constexpr int kHeight = 2;
  ASSERT_TRUE(presentation.setViewport(0, 0, kWidth, kHeight));

  // The output is initialized to opaque black by the FBO creation.
  // Force a deterministic color so we can verify the order
  // (display top-to-bottom) without relying on the
  // implementation-defined clear value.
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                    presentation.outputFramebuffer().getID());
  animationapp_test::ScopedViewport viewport(0, 0, kWidth, kHeight);
  glClearColor(0.25f, 0.5f, 0.75f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);

  std::vector<std::uint8_t> sync_pixels(
      static_cast<std::size_t>(kWidth) * kHeight * 4u, 0u);
  ASSERT_TRUE(presentation.readPixelsSync(sync_pixels.data(), kWidth * 4));

  // Every row should be the cleared color (the FBO has a single
  // uniform color). The flipped blit + readback should preserve
  // row order: row 0 (display top) should hold the same pixels
  // as row kHeight - 1 in GL space.
  for (int row = 0; row < kHeight; ++row) {
    const std::size_t offset = static_cast<std::size_t>(row) * kWidth * 4u;
    EXPECT_NEAR(sync_pixels[offset + 0u], 64, 2)
        << " row " << row; // 0.25 * 255
    EXPECT_NEAR(sync_pixels[offset + 1u], 128, 2)
        << " row " << row; // 0.50 * 255
    EXPECT_NEAR(sync_pixels[offset + 2u], 191, 2)
        << " row " << row; // 0.75 * 255
    EXPECT_EQ(sync_pixels[offset + 3u], 255u);
  }
}

TEST_F(WglOpenGLFixture,
       RendererPresentationReadPixelsWarmupReturnsCurrentPixels) {
  // The C ABI contract for `engine_render_frame` is "render this
  // frame, return its pixels". A 1-frame-stale PBO would break
  // that contract, so the warmup path falls back to a synchronous
  // readback and returns the *current* frame's pixels on the very
  // first call. This test documents that behavior.
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::RendererPresentation presentation;
  ASSERT_TRUE(presentation.initialize());
  constexpr int kWidth = 4;
  constexpr int kHeight = 2;
  ASSERT_TRUE(presentation.setViewport(0, 0, kWidth, kHeight));

  glBindFramebuffer(GL_DRAW_FRAMEBUFFER,
                    presentation.outputFramebuffer().getID());
  animationapp_test::ScopedViewport viewport(0, 0, kWidth, kHeight);
  glClearColor(0.40f, 0.60f, 0.80f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0u);

  // The very first readPixels call (the warmup) must return the
  // current frame's bytes via the sync fallback. Pixels are not
  // zeros.
  std::vector<std::uint8_t> first(
      static_cast<std::size_t>(kWidth) * kHeight * 4u, 0u);
  ASSERT_TRUE(presentation.readPixels(first.data(), kWidth * 4));

  for (int row = 0; row < kHeight; ++row) {
    const std::size_t offset = static_cast<std::size_t>(row) * kWidth * 4u;
    EXPECT_NEAR(first[offset + 0u], 102, 2) << " row " << row; // 0.40 * 255
    EXPECT_NEAR(first[offset + 1u], 153, 2) << " row " << row; // 0.60 * 255
    EXPECT_NEAR(first[offset + 2u], 204, 2) << " row " << row; // 0.80 * 255
  }
}

TEST_F(WglOpenGLFixture, PresentPassDefaultsToPixelatedMagnification) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::PresentPass presentPass;
  ASSERT_TRUE(presentPass.initialize());

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("present_sampling_source", 2, 2, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR,
                            GL_CLAMP_TO_EDGE));
  const unsigned char pixels[] = {
      255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255,
  };
  glBindTexture(GL_TEXTURE_2D, source.getColorTexture()->getID());
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 2, 2, GL_RGBA, GL_UNSIGNED_BYTE,
                  pixels);
  glBindTexture(GL_TEXTURE_2D, 0);

  AnimationAPP::Framebuffer pixelatedOutput;
  ASSERT_TRUE(pixelatedOutput.create("present_pixelated_output", 4, 4, false,
                                     GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                                     GL_NEAREST, GL_CLAMP_TO_EDGE));
  ASSERT_TRUE(presentPass.presentToOutput(source, pixelatedOutput));

  const std::vector<unsigned char> pixelated =
      readTexturePixel(pixelatedOutput.getColorTexture()->getID(), 1, 1);
  ASSERT_EQ(pixelated.size(), 4u);
  EXPECT_GT(pixelated[0], 250u);
  EXPECT_LT(pixelated[1], 5u);
  EXPECT_LT(pixelated[2], 5u);
  EXPECT_EQ(pixelated[3], 255u);

  presentPass.setSamplingMode(AnimationAPP::ViewportSamplingMode::Filtered);
  AnimationAPP::Framebuffer filteredOutput;
  ASSERT_TRUE(filteredOutput.create("present_filtered_output", 4, 4, false,
                                    GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                                    GL_NEAREST, GL_CLAMP_TO_EDGE));
  ASSERT_TRUE(presentPass.presentToOutput(source, filteredOutput));

  const std::vector<unsigned char> filtered =
      readTexturePixel(filteredOutput.getColorTexture()->getID(), 1, 1);
  ASSERT_EQ(filtered.size(), 4u);
  EXPECT_LT(filtered[0], 250u);
  EXPECT_GT(filtered[1], 10u);
  EXPECT_GT(filtered[2], 10u);
  EXPECT_EQ(filtered[3], 255u);
}

TEST_F(WglOpenGLFixture, BrushTipPreviewDrawsBlackOverLightPixels) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_light_output", 32, 32, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 1.0f, 1.0f, 1.0f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(16.5f, 16.5f);
  preview.output_size = 16.0f;
  preview.aspect = 1.0f;

  ASSERT_TRUE(pass.render(output, preview));

  const std::vector<unsigned char> edge =
      readTexturePixel(output.getColorTexture()->getID(), 24, 16);
  ASSERT_EQ(edge.size(), 4u);
  EXPECT_TRUE(isDarkPixel(edge));
}

TEST_F(WglOpenGLFixture, BrushTipPreviewDrawsWhiteOverDarkPixels) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_dark_output", 32, 32, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.0f, 0.0f, 0.0f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(16.5f, 16.5f);
  preview.output_size = 16.0f;
  preview.aspect = 1.0f;

  ASSERT_TRUE(pass.render(output, preview));

  const std::vector<unsigned char> edge =
      readTexturePixel(output.getColorTexture()->getID(), 24, 16);
  ASSERT_EQ(edge.size(), 4u);
  EXPECT_TRUE(isLightPixel(edge));
}

TEST_F(WglOpenGLFixture, BrushTipPreviewConvertsDisplayYToFramebufferY) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_y_output", 32, 32, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.0f, 0.0f, 0.0f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(16.5f, 24.5f);
  preview.output_size = 8.0f;
  preview.aspect = 1.0f;

  ASSERT_TRUE(pass.render(output, preview));

  EXPECT_TRUE(
      isLightPixel(readTexturePixel(output.getColorTexture()->getID(), 20, 7)));
  EXPECT_TRUE(
      isDarkPixel(readTexturePixel(output.getColorTexture()->getID(), 20, 24)));
}

TEST_F(WglOpenGLFixture, BrushTipPreviewCircleOutlineStaysThin) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_thin_output", 32, 32, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(16.5f, 16.5f);
  preview.output_size = 16.0f;
  preview.aspect = 1.0f;

  ASSERT_TRUE(pass.render(output, preview));

  EXPECT_TRUE(
      isDarkPixel(readTexturePixel(output.getColorTexture()->getID(), 24, 16)));
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 26, 16)));
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 29, 16)));
}

TEST_F(WglOpenGLFixture, BrushTipPreviewTextureUsesOutlineTexture) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Texture outline;
  const unsigned char pixels[] = {
      0u, 255u, 255u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
  };
  ASSERT_TRUE(outline.create("brush_preview_r8_outline", 4, 4, pixels, GL_R8,
                             GL_RED, GL_UNSIGNED_BYTE));
  outline.setParameters(GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE,
                        GL_CLAMP_TO_EDGE);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_texture_output", 32, 32, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(16.5f, 16.5f);
  preview.output_size = 16.0f;
  preview.aspect = 1.0f;
  preview.outline_texture = outline.getID();
  preview.tip_width = 4;
  preview.tip_height = 4;
  preview.tip_layers = 1;

  ASSERT_TRUE(pass.render(output, preview));

  EXPECT_TRUE(isCursorContrastPixel(
      readTexturePixel(output.getColorTexture()->getID(), 14, 10)));
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 22, 16)));
}

TEST_F(WglOpenGLFixture, BrushTipPreviewUsesCachedProceduralRectOutline) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Rect;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  ASSERT_NE(preview.outline_texture, 0u);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_rect_output", 80, 80, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  ASSERT_TRUE(pass.render(output, preview));

  bool has_rect_corner_outline = false;
  for (int y = 32; y <= 42 && !has_rect_corner_outline; ++y) {
    for (int x = 24; x <= 34; ++x) {
      if (isCursorContrastPixel(
              readTexturePixel(output.getColorTexture()->getID(), x, y))) {
        has_rect_corner_outline = true;
        break;
      }
    }
  }
  EXPECT_TRUE(has_rect_corner_outline);
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 40, 40)));
}

TEST_F(WglOpenGLFixture, PaintEditSessionRequiresMappedLayerLocalCoordinates) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(32, 32));

  AnimationAPP::BrushSettings brush;
  brush.type = AnimationAPP::BrushType::Standard;
  brush.size = AnimationAPP::ParameterSettings(
      8.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(runtime.applyBrushSettings(brush), 0);

  AnimationAPP::PaintEditSession session;
  AnimationAPP::PaintEditSessionContext context;
  context.viewport_width = 64;
  context.viewport_height = 64;

  EnginePointerEvent output_event = engine_pointer_event_v2_defaults();
  output_event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  output_event.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  output_event.x = 32.0f;
  output_event.y = 32.0f;
  const AnimationAPP::PaintEditSessionResult ignored =
      session.handlePointer(output_event, runtime, context);
  EXPECT_FALSE(ignored.frame_dirty);
  EXPECT_FALSE(runtime.isDrawing());

  EnginePointerEvent layer_event = engine_pointer_event_v2_defaults();
  layer_event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  layer_event.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  layer_event.x = 16.0f;
  layer_event.y = 16.0f;
  const AnimationAPP::PaintEditSessionResult began =
      session.handlePointer(layer_event, runtime, context);
  EXPECT_TRUE(began.frame_dirty);
  EXPECT_TRUE(runtime.isDrawing());

  layer_event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  const AnimationAPP::PaintEditSessionResult ended =
      session.handlePointer(layer_event, runtime, context);
  EXPECT_TRUE(ended.stroke_committed);
}

TEST_F(WglOpenGLFixture, BrushTipPreviewSimpleCircleUsesAnalyticOutline) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Ellipse;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  EXPECT_EQ(preview.outline_texture, 0u);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_simple_circle_output", 80, 80, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  ASSERT_TRUE(pass.render(output, preview));

  bool has_top_outline = false;
  bool has_bottom_outline = false;
  for (int y = 20; y <= 28; ++y) {
    has_top_outline =
        has_top_outline || isCursorContrastPixel(readTexturePixel(
                               output.getColorTexture()->getID(), 40, y));
  }
  for (int y = 52; y <= 60; ++y) {
    has_bottom_outline =
        has_bottom_outline || isCursorContrastPixel(readTexturePixel(
                                  output.getColorTexture()->getID(), 40, y));
  }
  EXPECT_TRUE(has_top_outline);
  EXPECT_TRUE(has_bottom_outline);
  EXPECT_TRUE(isCursorContrastPixel(
      readTexturePixel(output.getColorTexture()->getID(), 24, 40)));
  EXPECT_TRUE(isCursorContrastPixel(
      readTexturePixel(output.getColorTexture()->getID(), 56, 40)));
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 40, 40)));
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewDryMarkerStyleEllipseUsesCachedOutline) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      0.4f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Ellipse;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  settings.density = 0.45f;
  settings.randomness = 0.65f;
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  EXPECT_NE(preview.outline_texture, 0u);
  EXPECT_EQ(preview.outline_texture_array, 0u);
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewImageBrushWithEllipseShapeUsesCachedOutline) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  constexpr int kTipSize = 8;
  AnimationAPP::ImageRgba8 image;
  image.width = kTipSize;
  image.height = kTipSize;
  image.pixels.resize(static_cast<std::size_t>(kTipSize * kTipSize * 4), 255u);

  const std::filesystem::path tip_png =
      uniquePath("brush_preview_ellipse_image_tip", ".png");
  ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(tip_png.string().c_str(),
                                                       image));

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Ellipse;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  settings.brushTipURI = tip_png.string();
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  ASSERT_NE(preview.outline_texture, 0u);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_ellipse_image_output", 80, 80, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  ASSERT_TRUE(pass.render(output, preview));

  int outline_pixels = 0;
  for (int y = 20; y < 61; ++y) {
    for (int x = 20; x < 61; ++x) {
      if (isCursorContrastPixel(
              readTexturePixel(output.getColorTexture()->getID(), x, y))) {
        ++outline_pixels;
      }
    }
  }
  EXPECT_GT(outline_pixels, 0);
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 40, 40)));

  std::error_code ignored;
  std::filesystem::remove(tip_png, ignored);
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewRgbaAlphaMaskUsesAlphaChannelForCachedOutline) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  constexpr int kTipSize = 8;
  AnimationAPP::ImageRgba8 image;
  image.width = kTipSize;
  image.height = kTipSize;
  image.pixels.resize(static_cast<std::size_t>(kTipSize * kTipSize * 4), 0u);
  for (int y = 1; y < kTipSize - 1; ++y) {
    for (int x = 1; x < kTipSize - 1; ++x) {
      const std::size_t index =
          static_cast<std::size_t>((y * kTipSize + x) * 4);
      image.pixels[index + 3] = 255u;
    }
  }

  const std::filesystem::path tip_png =
      uniquePath("brush_preview_rgba_alpha_mask_tip", ".png");
  ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(tip_png.string().c_str(),
                                                       image));

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Ellipse;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  settings.brushTipURI = tip_png.string();
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  ASSERT_NE(preview.outline_texture, 0u);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_rgba_alpha_mask_output", 80, 80,
                            false, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                            GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  ASSERT_TRUE(pass.render(output, preview));

  int outline_pixels = 0;
  for (int y = 20; y < 61; ++y) {
    for (int x = 20; x < 61; ++x) {
      if (isCursorContrastPixel(
              readTexturePixel(output.getColorTexture()->getID(), x, y))) {
        ++outline_pixels;
      }
    }
  }
  EXPECT_GT(outline_pixels, 0);
  EXPECT_TRUE(isMidGrayPixel(
      readTexturePixel(output.getColorTexture()->getID(), 40, 40)));

  std::error_code ignored;
  std::filesystem::remove(tip_png, ignored);
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewAnimatedImageBrushUsesCachedOutlineArray) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  constexpr int kTipSize = 8;
  std::vector<std::uint8_t> full_layer(
      static_cast<std::size_t>(kTipSize * kTipSize), 255u);
  std::vector<std::uint8_t> half_layer(
      static_cast<std::size_t>(kTipSize * kTipSize), 0u);
  for (int y = 0; y < kTipSize; ++y) {
    for (int x = 0; x < kTipSize / 2; ++x) {
      half_layer[static_cast<std::size_t>(y * kTipSize + x)] = 255u;
    }
  }

  const std::vector<std::uint8_t> gih =
      make_test_gih("2 ncells:2 cellwidth:8 cellheight:8 spacing:0.5 dim:1 "
                    "rank0:2 sel0:incremental",
                    {make_test_gbr(kTipSize, kTipSize, full_layer),
                     make_test_gbr(kTipSize, kTipSize, half_layer)});
  const std::filesystem::path tip_gih =
      uniquePath("brush_preview_animated_image_tip", ".gih");
  {
    std::ofstream file(tip_gih, std::ios::binary);
    ASSERT_TRUE(file.is_open());
    file.write(reinterpret_cast<const char *>(gih.data()),
               static_cast<std::streamsize>(gih.size()));
    ASSERT_TRUE(file.good());
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initialize(80, 80));

  AnimationAPP::BrushSettings settings;
  settings.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  settings.ratio = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.dabShape = AnimationAPP::DabShape::Ellipse;
  settings.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  settings.precision.antiAliasing = 0.0f;
  settings.brushTipURI = tip_gih.string();
  ASSERT_EQ(runtime.applyBrushSettings(settings), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 40.5f;
  event.y = 40.5f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  ASSERT_NE(preview.outline_texture_array, 0u);
  EXPECT_EQ(preview.outline_texture, 0u);
  EXPECT_EQ(preview.tip_layers, 2);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_animated_image_output", 80, 80,
                            false, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                            GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());

  auto count_dark_pixels = [&](float layer_index) {
    AnimationAPP::GlHelpers::clearFramebuffer(output, 1.0f, 1.0f, 1.0f, 1.0f);
    AnimationAPP::BrushTipPreview layer_preview = preview;
    layer_preview.layer_index = layer_index;
    EXPECT_TRUE(pass.render(output, layer_preview));
    int count = 0;
    for (int y = 20; y < 61; ++y) {
      for (int x = 20; x < 61; ++x) {
        if (isDarkPixel(
                readTexturePixel(output.getColorTexture()->getID(), x, y))) {
          ++count;
        }
      }
    }
    return count;
  };

  const int full_outline_pixels = count_dark_pixels(0.0f);
  const int half_outline_pixels = count_dark_pixels(1.0f);
  EXPECT_GT(full_outline_pixels, 0);
  EXPECT_GT(half_outline_pixels, 0);
  EXPECT_NE(full_outline_pixels, half_outline_pixels);

  std::error_code ignored;
  std::filesystem::remove(tip_gih, ignored);
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewRotatedEllipseMatchesTopLeftScreenRotation) {
  if (!supportsFramebuffers() || !supportsShaders()) {
    GTEST_SKIP()
        << "Framebuffer/shader API unavailable on this OpenGL implementation";
  }

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_rotated_ellipse_output", 64, 64,
                            false, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE,
                            GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());

  AnimationAPP::BrushTipPreview preview;
  preview.visible = true;
  preview.output_position = glm::vec2(32.0f, 32.0f);
  preview.output_size = 24.0f;
  preview.aspect = 0.25f;
  preview.rotation = 0.78539816339f;

  ASSERT_TRUE(pass.render(output, preview));

  double covariance = 0.0;
  int contrast_pixels = 0;
  for (int y = 16; y < 48; ++y) {
    for (int x = 16; x < 48; ++x) {
      if (!isCursorContrastPixel(readTexturePixelTopLeft(
              output.getColorTexture()->getID(), 64, x, y))) {
        continue;
      }
      covariance += static_cast<double>(x - 32) * static_cast<double>(y - 32);
      ++contrast_pixels;
    }
  }

  EXPECT_GT(contrast_pixels, 0);
  EXPECT_GT(covariance, 0.0);
}

TEST_F(WglOpenGLFixture, RendererBrushTipPreviewShowsPencilTextureTipOnHover) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 128;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams composition{};
  composition.width = kSize;
  composition.height = kSize;
  composition.fps_num = 24u;
  composition.fps_den = 1u;
  composition.duration_frames = 24u;
  composition.bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  ASSERT_TRUE(renderer.createProject(composition));

  EngineViewportCameraContext camera =
      engine_viewport_camera_context_defaults_v1();
  camera.viewport_width = kSize;
  camera.viewport_height = kSize;
  camera.composition_width = kSize;
  camera.composition_height = kSize;
  camera.device_pixel_ratio = 1.0f;
  ASSERT_TRUE(renderer.setViewportCameraContext(camera));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings pencil;
  pencil.name = "Pencil Preview Regression";
  pencil.type = AnimationAPP::BrushType::Texture;
  pencil.brushTipURI = "assets://brush_resources/graphite_grain.gih";
  pencil.size = AnimationAPP::ParameterSettings(
      60.0f, AnimationAPP::InputSource::Constant);
  pencil.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  pencil.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  pencil.hardness = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  pencil.angle = 1.5708f;
  pencil.rotationMode = AnimationAPP::RotationMode::StrokeDirection;
  pencil.spacing = AnimationAPP::ParameterSettings(
      0.2f, AnimationAPP::InputSource::Constant);
  pencil.density = 0.78f;
  pencil.randomness = 0.35f;
  pencil.accumulationMode = AnimationAPP::AccumulationMode::Normal;
  renderer.setBrushSettings(pencil);

  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = 64.0f;
  pointer.y = 64.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  ASSERT_TRUE(renderer.handlePointer(pointer));

  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  std::vector<unsigned char> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                    0u);
  renderer.readPixels(pixels.data(), 0);

  int dark_pixels = 0;
  for (int y = 32; y < 97; ++y) {
    for (int x = 32; x < 97; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * kSize + x) * 4);
      if (pixels[index + 0u] < 64u && pixels[index + 1u] < 64u &&
          pixels[index + 2u] < 64u) {
        ++dark_pixels;
      }
    }
  }
  EXPECT_GT(dark_pixels, 0);
}

TEST_F(WglOpenGLFixture, EngineInstanceAdjustmentEffectUsesPackageIndex) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams composition{};
  composition.width = kSize;
  composition.height = kSize;
  composition.fps_num = 24u;
  composition.fps_den = 1u;
  composition.duration_frames = 24u;
  composition.bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  ASSERT_TRUE(renderer.createProject(composition));

  EngineViewportCameraContext camera =
      engine_viewport_camera_context_defaults_v1();
  camera.viewport_width = kSize;
  camera.viewport_height = kSize;
  camera.composition_width = kSize;
  camera.composition_height = kSize;
  camera.device_pixel_ratio = 1.0f;
  ASSERT_TRUE(renderer.setViewportCameraContext(camera));

  std::uint32_t adjustment_layer_id = 0u;
  ASSERT_TRUE(renderer.createAdjustmentLayer(1u, 0u, &adjustment_layer_id));

  std::uint64_t effect_instance_id = 0u;
  std::string error;
  ASSERT_TRUE(renderer.addLayerEffect(
      1u,
      adjustment_layer_id,
      "app.effects.invert",
      "",
      R"({"amount":1.0})",
      true,
      &effect_instance_id,
      &error)) << error;

  ASSERT_EQ(renderer.renderFrame(true), AnimationAPP::RenderFrameResult::kPublished);
  std::vector<unsigned char> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                    0u);
  ASSERT_TRUE(renderer.readPixels(pixels.data(), 0));

  const std::size_t center =
      static_cast<std::size_t>(((kSize / 2) * kSize + (kSize / 2)) * 4);
  EXPECT_LT(pixels[center + 0u], 16u);
  EXPECT_LT(pixels[center + 1u], 16u);
  EXPECT_LT(pixels[center + 2u], 16u);
  EXPECT_GT(pixels[center + 3u], 240u);
}

TEST_F(WglOpenGLFixture, RendererBrushTipPreviewSurvivesDryMarkerPresetSwitch) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 128;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams composition{};
  composition.width = kSize;
  composition.height = kSize;
  composition.fps_num = 24u;
  composition.fps_den = 1u;
  composition.duration_frames = 24u;
  composition.bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  ASSERT_TRUE(renderer.createProject(composition));

  EngineViewportCameraContext camera =
      engine_viewport_camera_context_defaults_v1();
  camera.viewport_width = kSize;
  camera.viewport_height = kSize;
  camera.composition_width = kSize;
  camera.composition_height = kSize;
  camera.device_pixel_ratio = 1.0f;
  ASSERT_TRUE(renderer.setViewportCameraContext(camera));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings pencil;
  pencil.name = "Pencil Preview Regression";
  pencil.type = AnimationAPP::BrushType::Texture;
  pencil.brushTipURI = "assets://brush_resources/graphite_grain.gih";
  pencil.size = AnimationAPP::ParameterSettings(
      60.0f, AnimationAPP::InputSource::Constant);
  pencil.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  pencil.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  pencil.hardness = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  pencil.angle = 1.5708f;
  pencil.rotationMode = AnimationAPP::RotationMode::StrokeDirection;
  pencil.spacing = AnimationAPP::ParameterSettings(
      0.2f, AnimationAPP::InputSource::Constant);
  pencil.density = 0.78f;
  pencil.randomness = 0.35f;
  pencil.accumulationMode = AnimationAPP::AccumulationMode::Normal;

  AnimationAPP::BrushSettings dry_marker;
  dry_marker.name = "Dry Marker Preview Regression";
  dry_marker.size = AnimationAPP::ParameterSettings(
      35.0f, AnimationAPP::InputSource::Constant);
  dry_marker.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.softness = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  dry_marker.sharpnessThreshold = 4.0f;
  dry_marker.dabShape = AnimationAPP::DabShape::Rect;
  dry_marker.ratio = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  dry_marker.angle = 1.5708f;
  dry_marker.rotationMode = AnimationAPP::RotationMode::Ascension;
  dry_marker.spacing = AnimationAPP::ParameterSettings(
      0.06f, AnimationAPP::InputSource::Constant);
  dry_marker.density = 0.8f;
  dry_marker.randomness = 0.0f;

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = 64.0f;
  pointer.y = 64.0f;

  renderer.setBrushSettings(pencil);
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.x = 74.0f;
  pointer.y = 74.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  renderer.setBrushSettings(dry_marker);
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  renderer.setBrushSettings(pencil);
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  pointer.x = 64.0f;
  pointer.y = 64.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  std::vector<unsigned char> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                    0u);
  renderer.readPixels(pixels.data(), 0);

  int dark_pixels = 0;
  for (int y = 32; y < 97; ++y) {
    for (int x = 32; x < 97; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * kSize + x) * 4);
      if (pixels[index + 0u] < 64u && pixels[index + 1u] < 64u &&
          pixels[index + 2u] < 64u) {
        ++dark_pixels;
      }
    }
  }
  EXPECT_GT(dark_pixels, 0);
}

TEST_F(WglOpenGLFixture,
       BrushTipPreviewBakeIgnoresStaleWorkspaceInstanceTranslation) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::PaintLayerRuntime runtime;
  ASSERT_TRUE(runtime.initializeLayerWorkspace(2048, 2048));
  AnimationAPP::TiledRasterRuntime canonical;
  ASSERT_TRUE(canonical.initialize(2048, 2048));
  runtime.setCanonicalRuntime(&canonical);

  AnimationAPP::BrushSettings paint_brush;
  paint_brush.name = "Workspace Translation Brush";
  paint_brush.size = AnimationAPP::ParameterSettings(
      40.0f, AnimationAPP::InputSource::Constant);
  paint_brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  paint_brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  paint_brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  paint_brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(runtime.applyBrushSettings(paint_brush), 0);

  runtime.beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(1200.0f, 1100.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  runtime.continueStroke(AnimationAPP::StrokePoint(glm::vec2(1240.0f, 1120.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  runtime.update();
  runtime.endStroke();
  EXPECT_TRUE(runtime.usesBoundedWorkspace());
  EXPECT_GT(runtime.getWorkspaceRect().x, 0);
  EXPECT_GT(runtime.getWorkspaceRect().y, 0);

  AnimationAPP::BrushSettings dry_marker;
  dry_marker.name = "Dry Marker Preview Regression";
  dry_marker.size = AnimationAPP::ParameterSettings(
      35.0f, AnimationAPP::InputSource::Constant);
  dry_marker.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  dry_marker.softness = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  dry_marker.sharpnessThreshold = 4.0f;
  dry_marker.dabShape = AnimationAPP::DabShape::Rect;
  dry_marker.ratio = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  dry_marker.angle = 1.5708f;
  dry_marker.rotationMode = AnimationAPP::RotationMode::Ascension;
  dry_marker.spacing = AnimationAPP::ParameterSettings(
      0.06f, AnimationAPP::InputSource::Constant);
  dry_marker.density = 0.8f;
  ASSERT_EQ(runtime.applyBrushSettings(dry_marker), 0);

  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.x = 1200.0f;
  event.y = 1100.0f;

  AnimationAPP::PaintEditSessionContext context;
  AnimationAPP::BrushTipPreview preview;
  ASSERT_TRUE(runtime.buildBrushTipPreview(event, context, &preview));
  ASSERT_NE(preview.outline_texture, 0u);
  preview.output_position = glm::vec2(64.0f, 64.0f);
  preview.output_size = 58.0f;

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("brush_preview_stale_instance_translation_output",
                            128, 128, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.5f, 0.5f, 0.5f, 1.0f);

  AnimationAPP::BrushTipPreviewPass pass;
  ASSERT_TRUE(pass.initialize());
  ASSERT_TRUE(pass.render(output, preview));

  int outline_pixels = 0;
  for (int y = 24; y < 105; ++y) {
    for (int x = 24; x < 105; ++x) {
      if (isCursorContrastPixel(
              readTexturePixel(output.getColorTexture()->getID(), x, y))) {
        ++outline_pixels;
      }
    }
  }
  EXPECT_GT(outline_pixels, 0);
}

TEST_F(WglOpenGLFixture, LayerCompositePassRespectsLayerOrderAndOpacity) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  AnimationAPP::Framebuffer target;
  ASSERT_TRUE(target.create("layer_composite_target", 4, 4, false, GL_RGBA8,
                            GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::Framebuffer scratch;
  ASSERT_TRUE(scratch.create("layer_composite_scratch", 4, 4, false, GL_RGBA8,
                             GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                             GL_CLAMP_TO_EDGE));

  AnimationAPP::Framebuffer source_red;
  ASSERT_TRUE(source_red.create("layer_composite_red", 4, 4, false, GL_RGBA8,
                                GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::bindFramebuffer(source_red);
  animationapp_test::ScopedBlendDisable blend_disabled;
  glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  AnimationAPP::Framebuffer source_blue;
  ASSERT_TRUE(source_blue.create("layer_composite_blue", 4, 4, false, GL_RGBA8,
                                 GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                                 GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::bindFramebuffer(source_blue);
  animationapp_test::ScopedBlendDisable blend_disabled_2;
  glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, 4, 4};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = 4u;
  state.source_geometry.texture_height = 4u;
  state.composition_to_local = glm::mat3(1.0f);

  composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
  state.opacity = 1.0f;
  ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
      state, source_red.getColorTexture()->getID(), glm::vec4(0.0f), target));
  ASSERT_TRUE(composite_pass.compositeRasterLayerStraight(
      state, source_blue.getColorTexture()->getID(), target, scratch));
  std::vector<unsigned char> pixel =
      scratch.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 8u);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_GT(pixel[2], 247u);
  EXPECT_GT(pixel[3], 247u);

  composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
  ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
      state, source_blue.getColorTexture()->getID(), glm::vec4(0.0f), target));
  ASSERT_TRUE(composite_pass.compositeRasterLayerStraight(
      state, source_red.getColorTexture()->getID(), target, scratch));
  pixel = scratch.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 247u);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_LT(pixel[2], 8u);
  EXPECT_GT(pixel[3], 247u);

  composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
  ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
      state, source_red.getColorTexture()->getID(), glm::vec4(0.0f), target));
  state.opacity = 0.5f;
  ASSERT_TRUE(composite_pass.compositeRasterLayerStraight(
      state, source_blue.getColorTexture()->getID(), target, scratch));
  pixel = scratch.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(static_cast<int>(pixel[0]), 128, 8);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_NEAR(static_cast<int>(pixel[2]), 128, 8);
  EXPECT_GT(pixel[3], 247u);
}

TEST_F(WglOpenGLFixture,
       LayerCompositeStraightKeepsTransparentBackgroundRgbOutOfResult) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  AnimationAPP::Framebuffer destination;
  ASSERT_TRUE(destination.create("layer_straight_destination", 4, 4, false,
                                 GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                                 GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(destination, 1.0f, 1.0f, 1.0f,
                                            0.0f);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("layer_straight_output", 4, 4, false, GL_RGBA16F,
                            GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(output, 0.0f, 0.0f, 0.0f, 0.0f);

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("layer_straight_red_half", 4, 4, false, GL_RGBA16F,
                            GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, 1.0f, 0.0f, 0.0f, 0.5f);

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, 4, 4};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = 4u;
  state.source_geometry.texture_height = 4u;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);

  ASSERT_TRUE(composite_pass.compositeRasterLayerStraight(
      state, source.getColorTexture()->getID(), destination, output));

  const std::vector<unsigned char> pixel =
      output.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 240u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
  EXPECT_NEAR(static_cast<int>(pixel[3]), 128, 8);
}

TEST_F(WglOpenGLFixture, LayerCompositeBlendModesUseSrgbCoreMath) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  constexpr int kSize = 4;
  const float mid_linear =
      AnimationAPP::color_space::srgb_to_linear_channel(0.5f);

  AnimationAPP::Framebuffer destination;
  ASSERT_TRUE(destination.create("layer_blend_srgb_destination", kSize, kSize,
                                 false, GL_RGBA16F, GL_RGBA, GL_FLOAT,
                                 GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(destination, mid_linear, mid_linear,
                                            mid_linear, 1.0f);

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("layer_blend_srgb_source", kSize, kSize, false,
                            GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, mid_linear, mid_linear,
                                            mid_linear, 1.0f);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("layer_blend_srgb_output", kSize, kSize, false,
                            GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, kSize, kSize};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = kSize;
  state.source_geometry.texture_height = kSize;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);

  ASSERT_TRUE(composite_pass.composite(
      AnimationAPP::LayerCompositeRequest::overFramebuffer(
          state, AnimationAPP::BlendMode::ColorDodge,
          source.getColorTexture()->getID(), destination, output)));

  std::array<float, 4> pixel{};
  ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferFloatRgbaPixel(
      output, 2, 2, pixel.data()));
  EXPECT_NEAR(pixel[0], 1.0f, 0.01f);
  EXPECT_NEAR(pixel[1], 1.0f, 0.01f);
  EXPECT_NEAR(pixel[2], 1.0f, 0.01f);
  EXPECT_NEAR(pixel[3], 1.0f, 0.01f);
}

TEST_F(WglOpenGLFixture, LayerCompositeBlendModesRespectTransparentBackdrop) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  constexpr int kSize = 4;
  const float source_r =
      AnimationAPP::color_space::srgb_to_linear_channel(0.8f);
  const float source_g =
      AnimationAPP::color_space::srgb_to_linear_channel(0.2f);
  const float source_b =
      AnimationAPP::color_space::srgb_to_linear_channel(0.1f);

  AnimationAPP::Framebuffer destination;
  ASSERT_TRUE(destination.create("layer_blend_transparent_destination", kSize,
                                 kSize, false, GL_RGBA16F, GL_RGBA, GL_FLOAT,
                                 GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(destination, 0.0f, 1.0f, 0.0f,
                                            0.0f);

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("layer_blend_transparent_source", kSize, kSize,
                            false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, source_r, source_g,
                                            source_b, 0.5f);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("layer_blend_transparent_output", kSize, kSize,
                            false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, kSize, kSize};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = kSize;
  state.source_geometry.texture_height = kSize;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);

  ASSERT_TRUE(composite_pass.composite(
      AnimationAPP::LayerCompositeRequest::overFramebuffer(
          state, AnimationAPP::BlendMode::Multiply,
          source.getColorTexture()->getID(), destination, output)));

  std::array<float, 4> pixel{};
  ASSERT_TRUE(AnimationAPP::GlHelpers::readFramebufferFloatRgbaPixel(
      output, 2, 2, pixel.data()));
  EXPECT_NEAR(pixel[0], source_r, 0.01f);
  EXPECT_NEAR(pixel[1], source_g, 0.01f);
  EXPECT_NEAR(pixel[2], source_b, 0.01f);
  EXPECT_NEAR(pixel[3], 0.5f, 0.01f);
}

TEST_F(WglOpenGLFixture, LayerCompositePassAppliesTranslationTransform) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  AnimationAPP::Framebuffer target;
  ASSERT_TRUE(target.create("layer_composite_transform_target", 4, 4, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("layer_composite_transform_source", 4, 4, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::bindFramebuffer(source);
  animationapp_test::ScopedBlendDisable blend_disabled;
  glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, 4, 4};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = 4u;
  state.source_geometry.texture_height = 4u;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);
  state.composition_to_local[2][0] = -1.0f;

  composite_pass.beginCompositionTarget(target, glm::vec4(0.0f));
  ASSERT_TRUE(composite_pass.compositeRasterLayerOverColor(
      state, source.getColorTexture()->getID(), glm::vec4(0.0f), target));

  const std::vector<unsigned char> left_pixel =
      target.getColorTexture()->read(0, 2, 1, 1);
  const std::vector<unsigned char> shifted_pixel =
      target.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(left_pixel.size(), 4u);
  ASSERT_EQ(shifted_pixel.size(), 4u);

  EXPECT_LT(left_pixel[1], 8u);
  EXPECT_GT(shifted_pixel[1], 247u);
  EXPECT_GT(shifted_pixel[3], 247u);
}

TEST_F(WglOpenGLFixture, TintedLayerCompositePassAppliesTranslationTransform) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  AnimationAPP::Framebuffer target;
  ASSERT_TRUE(target.create("tinted_layer_transform_target", 4, 4, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("tinted_layer_transform_source", 4, 4, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, 0.0f, 0.0f, 0.0f, 1.0f);

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, 4, 4};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = 4u;
  state.source_geometry.texture_height = 4u;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);
  state.composition_to_local[2][0] = -1.0f;

  ASSERT_TRUE(composite_pass.compositeTintedRasterLayerOverColor(
      state, source.getColorTexture()->getID(),
      glm::vec4(1.0f, 0.0f, 0.0f, 1.0f), glm::vec4(0.0f), target));

  const std::vector<unsigned char> left_pixel =
      target.getColorTexture()->read(0, 2, 1, 1);
  const std::vector<unsigned char> shifted_pixel =
      target.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(left_pixel.size(), 4u);
  ASSERT_EQ(shifted_pixel.size(), 4u);

  EXPECT_LT(left_pixel[0], 8u);
  EXPECT_GT(shifted_pixel[0], 247u);
  EXPECT_LT(shifted_pixel[1], 8u);
  EXPECT_LT(shifted_pixel[2], 8u);
  EXPECT_GT(shifted_pixel[3], 247u);
}

TEST_F(WglOpenGLFixture, OnionSkinCompositeModesUseExpectedSourceAndTintRgb) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());

  AnimationAPP::Framebuffer target;
  ASSERT_TRUE(target.create("onion_mode_target", 4, 4, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));

  AnimationAPP::Framebuffer source;
  ASSERT_TRUE(source.create("onion_mode_source", 4, 4, false, GL_RGBA8, GL_RGBA,
                            GL_UNSIGNED_BYTE, GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(source, 0.0f, 1.0f, 0.0f, 1.0f);

  AnimationAPP::LayerRenderTransform state;
  state.source_geometry.full_local_rect =
      AnimationAPP::RasterIntRect{0, 0, 4, 4};
  state.source_geometry.visible_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.sample_local_rect =
      state.source_geometry.full_local_rect;
  state.source_geometry.texture_width = 4u;
  state.source_geometry.texture_height = 4u;
  state.opacity = 1.0f;
  state.composition_to_local = glm::mat3(1.0f);

  auto render_mode = [&](AnimationAPP::OnionSkinColorMode mode) {
    AnimationAPP::GlHelpers::clearFramebuffer(target, 0.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_TRUE(composite_pass.compositeOnionRasterLayerOverColor(
        state, source.getColorTexture()->getID(),
        glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), static_cast<int>(mode),
        glm::vec4(0.0f), target));
    return target.getColorTexture()->read(2, 2, 1, 1);
  };

  std::vector<unsigned char> pixel =
      render_mode(AnimationAPP::OnionSkinColorMode::Color);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 8u);
  EXPECT_GT(pixel[1], 247u);
  EXPECT_LT(pixel[2], 8u);
  EXPECT_GT(pixel[3], 247u);

  pixel = render_mode(AnimationAPP::OnionSkinColorMode::HalfColor);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 8u);
  EXPECT_NEAR(static_cast<int>(pixel[1]), 55, 8);
  EXPECT_NEAR(static_cast<int>(pixel[2]), 55, 8);
  EXPECT_GT(pixel[3], 247u);

  pixel = render_mode(AnimationAPP::OnionSkinColorMode::Monochrome);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 8u);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_GT(pixel[2], 247u);
  EXPECT_GT(pixel[3], 247u);

  state.opacity = 0.8f;
  AnimationAPP::GlHelpers::clearFramebuffer(target, 0.0f, 0.0f, 0.0f, 0.0f);
  ASSERT_TRUE(composite_pass.compositeOnionRasterLayerOverColor(
      state, source.getColorTexture()->getID(),
      glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
      static_cast<int>(AnimationAPP::OnionSkinColorMode::Monochrome),
      glm::vec4(1.0f), target));
  pixel = target.getColorTexture()->read(2, 2, 1, 1);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(static_cast<int>(pixel[0]), static_cast<int>(pixel[1]), 2);
  EXPECT_NEAR(static_cast<int>(pixel[0]), 51, 8);
  EXPECT_NEAR(static_cast<int>(pixel[1]), 51, 8);
  EXPECT_GT(pixel[2], 247u);
  EXPECT_GT(pixel[3], 247u);
}

TEST_F(WglOpenGLFixture, CompositionRendererFailsOnMissingVisibleRuntime) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer *raster = AnimationAPP::raster_content(*layer);
  ASSERT_NE(raster, nullptr);
  raster->exposures.push_back({0, 1, 0u});

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      document.active_composition_id,
      composition->active_layer_id,
      0u,
      0u,
  });

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = nullptr;

  EXPECT_FALSE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));
}

TEST_F(WglOpenGLFixture,
       CompositionRendererSkipsInvisibleLayersWithoutRuntime) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  layer->visible = false;

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  EXPECT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCompositesMultiTileRasterAsOneLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 300;
  constexpr int kHeight = 260;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  composition->width = kWidth;
  composition->height = kHeight;
  composition->duration_frames = 1u;
  composition->bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  composition->onion_skin.enabled = false;

  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer *raster = AnimationAPP::raster_content(*layer);
  ASSERT_NE(raster, nullptr);
  raster->width = kWidth;
  raster->height = kHeight;
  raster->exposures.clear();
  raster->exposures.push_back({0, 1, 0u});

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kWidth;
  runtime_states[0].height = kHeight;
  runtime_states[0].tiled_runtime =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_states[0].tiled_runtime->initialize(kWidth, kHeight));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_states[0].tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_states[0].tiled_runtime, {1, 1}, 0u, 255u, 0u, 255u));

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({
      document.active_composition_id,
      composition->active_layer_id,
      0u,
      0u,
  });

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const AnimationAPP::Texture *output_texture = output->getColorTexture();
  ASSERT_NE(output_texture, nullptr);

  const std::vector<unsigned char> first =
      readTexturePixel(output_texture->getID(), 12, kHeight - 1 - 12);
  ASSERT_EQ(first.size(), 4u);
  EXPECT_GT(first[0], 240u);
  EXPECT_LT(first[1], 16u);
  EXPECT_LT(first[2], 16u);
  EXPECT_GT(first[3], 240u);

  const std::vector<unsigned char> second =
      readTexturePixel(output_texture->getID(), 299, 1);
  ASSERT_EQ(second.size(), 4u);
  EXPECT_LT(second[0], 16u);
  EXPECT_GT(second[1], 240u);
  EXPECT_LT(second[2], 16u);
  EXPECT_GT(second[3], 240u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererRebuildsTiledSourceAfterRuntimeRecreation) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  composition->onion_skin.enabled = false;

  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  AnimationAPP::RasterLayer *raster = AnimationAPP::raster_content(*layer);
  ASSERT_NE(raster, nullptr);
  raster->width = kSize;
  raster->height = kSize;
  raster->exposures.clear();
  raster->exposures.push_back({0, 1, 0u});

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].tiled_runtime =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_states[0].tiled_runtime->initialize(kSize, kSize));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_states[0].tiled_runtime, {0, 0}, 255u, 0u, 0u, 255u));

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({
      document.active_composition_id,
      composition->active_layer_id,
      0u,
      0u,
  });

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_pixel = readTexturePixel(
      first_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  EXPECT_GT(first_pixel[0], 240u);
  EXPECT_LT(first_pixel[1], 16u);
  EXPECT_LT(first_pixel[2], 16u);

  runtime_states[0].tiled_runtime =
      std::make_unique<AnimationAPP::TiledRasterRuntime>();
  ASSERT_TRUE(runtime_states[0].tiled_runtime->initialize(kSize, kSize));
  ASSERT_TRUE(animationapp_test::solidTileRestore(
      *runtime_states[0].tiled_runtime, {0, 0}, 0u, 255u, 0u, 255u));

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_pixel = readTexturePixel(
      second_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(second_pixel.size(), 4u);
  EXPECT_LT(second_pixel[0], 16u);
  EXPECT_GT(second_pixel[1], 240u);
  EXPECT_LT(second_pixel[2], 16u);
}

TEST_F(WglOpenGLFixture, CompositionRendererCacheHitReusesUnchangedFrame) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->onion_skin.enabled = false;
  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;
  layer->content.raster.exposures.clear();
  layer->content.raster.exposures.push_back({0, 1, 0u});

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a = 255u) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = document.active_composition_id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_pixel = readTexturePixel(
      first_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  EXPECT_GT(first_pixel[0], 240u);
  EXPECT_LT(first_pixel[1], 20u);
  EXPECT_LT(first_pixel[2], 20u);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();
  EXPECT_GE(first_stats.stores, 1u);
  AnimationAPP::FrameCacheStats warmed_stats = first_stats;
  if (first_stats.hits == 0u) {
    cache.beginFrameTick();
    ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
    warmed_stats = cache.stats();
    EXPECT_EQ(warmed_stats.hits, first_stats.hits + 1u);
  }

  runtime_states[0].paint_workspace = make_canvas(0u, 255u, 0u);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_pixel = readTexturePixel(
      second_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(second_pixel.size(), 4u);
  EXPECT_GT(second_pixel[0], 240u);
  EXPECT_LT(second_pixel[1], 20u);
  EXPECT_LT(second_pixel[2], 20u);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.hits, warmed_stats.hits);
  EXPECT_EQ(second_stats.stores, warmed_stats.stores);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererUsesExplicitFrameWithoutMutatingActiveFrame) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 6u;
  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{0}));
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 6;

  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = kSize;
  raster.height = kSize;
  raster.exposures.clear();
  raster.exposures.push_back({0, 1, 0u});
  raster.exposures.push_back({5, 1, 1u});
  composition->onion_skin.enabled = false;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a = 255u) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace = make_canvas(0u, 255u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({composition->id, layer->id, 0u, 0u});
  bindings.push_back({composition->id, layer->id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, composition->id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *frame0 =
      composition_renderer.currentOutput();
  ASSERT_NE(frame0, nullptr);
  const std::vector<unsigned char> pixel0 = readTexturePixel(
      frame0->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel0.size(), 4u);
  EXPECT_GT(pixel0[0], 240u);
  EXPECT_LT(pixel0[1], 20u);

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, composition->id, AnimationAPP::FrameTime{5}, lookup));
  const AnimationAPP::Framebuffer *frame5 =
      composition_renderer.currentOutput();
  ASSERT_NE(frame5, nullptr);
  const std::vector<unsigned char> pixel5 = readTexturePixel(
      frame5->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel5.size(), 4u);
  EXPECT_LT(pixel5[0], 20u);
  EXPECT_GT(pixel5[1], 240u);
  EXPECT_EQ(composition->active_frame.frame_index, 0);
}

TEST_F(WglOpenGLFixture,
       SameCompositionCanPresentExplicitFramesToSeparateOutputs) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 6u;
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 6;

  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = kSize;
  raster.height = kSize;
  raster.exposures.clear();
  raster.exposures.push_back({0, 1, 0u});
  raster.exposures.push_back({5, 1, 1u});
  composition->onion_skin.enabled = false;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a = 255u) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace = make_canvas(0u, 255u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({composition->id, layer->id, 0u, 0u});
  bindings.push_back({composition->id, layer->id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::PresentPass present_pass;
  ASSERT_TRUE(present_pass.initialize());

  AnimationAPP::Framebuffer viewport0;
  ASSERT_TRUE(
      viewport0.create("ExplicitFrameOutput0",
                       AnimationAPP::make_output_rgba8_desc(kSize, kSize)));
  AnimationAPP::Framebuffer viewport5;
  ASSERT_TRUE(
      viewport5.create("ExplicitFrameOutput5",
                       AnimationAPP::make_output_rgba8_desc(kSize, kSize)));

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, composition->id, AnimationAPP::FrameTime{0}, lookup));
  ASSERT_TRUE(present_pass.presentToOutput(
      *composition_renderer.currentOutput(), viewport0));

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, composition->id, AnimationAPP::FrameTime{5}, lookup));
  ASSERT_TRUE(present_pass.presentToOutput(
      *composition_renderer.currentOutput(), viewport5));

  const std::vector<unsigned char> pixel0 = readTexturePixel(
      viewport0.getColorTexture()->getID(), kSize / 2, kSize / 2);
  const std::vector<unsigned char> pixel5 = readTexturePixel(
      viewport5.getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel0.size(), 4u);
  ASSERT_EQ(pixel5.size(), 4u);
  EXPECT_GT(pixel0[0], 240u);
  EXPECT_LT(pixel0[1], 20u);
  EXPECT_LT(pixel5[0], 20u);
  EXPECT_GT(pixel5[1], 240u);
}

TEST_F(WglOpenGLFixture, DetachedCompositionRendersAtExplicitFrame) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::CompositionCreateParams detached_params;
  detached_params.width = static_cast<std::uint32_t>(kSize);
  detached_params.height = static_cast<std::uint32_t>(kSize);
  detached_params.duration_frames = 6u;
  AnimationAPP::Composition *detached =
      AnimationAPP::create_composition(document, detached_params);
  ASSERT_NE(detached, nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, detached->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  detached = AnimationAPP::find_composition_by_id(document, detached->id);
  ASSERT_NE(detached, nullptr);

  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.exposures.clear();
  raster.exposures.push_back({0, 1, 0u});
  raster.exposures.push_back({5, 1, 1u});
  detached->onion_skin.enabled = false;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a = 255u) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace = make_canvas(0u, 255u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({detached->id, layer->id, 0u, 0u});
  bindings.push_back({detached->id, layer->id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, detached->id, AnimationAPP::FrameTime{5}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 20u);
  EXPECT_GT(pixel[1], 240u);
}

TEST_F(WglOpenGLFixture, CompositionLayerRendersChildPixels) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  const std::uint32_t root_id = root->id;
  root->width = kSize;
  root->height = kSize;
  root->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  root->duration_frames = 1u;
  root->onion_skin.enabled = false;

  AnimationAPP::Composition *child = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{
                    static_cast<std::uint32_t>(kSize),
                    static_cast<std::uint32_t>(kSize), 1u});
  ASSERT_NE(child, nullptr);
  const std::uint32_t child_id = child->id;
  child->bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  AnimationAPP::Layer *child_layer = AnimationAPP::create_raster_layer(
      document, child_id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(child_layer, nullptr);
  const std::uint32_t child_layer_id = child_layer->id;
  child = AnimationAPP::find_composition_by_id(document, child_id);
  ASSERT_NE(child, nullptr);
  child_layer->content.raster.exposures.clear();
  child_layer->content.raster.exposures.push_back({0, 1, 0u});

  ASSERT_NE(AnimationAPP::create_composition_layer(document, root_id, child_id),
            nullptr);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace =
      makeSolidCanvas(kSize, kSize, 255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({child_id, child_layer_id, 0u, 0u});
  AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 255u, 0u, 0u);
}

TEST_F(WglOpenGLFixture,
       CompositionLayerWithUninitializedChildDrawingRendersAsEmpty) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  const std::uint32_t root_id = root->id;
  root->width = kSize;
  root->height = kSize;
  root->bg_rgba = {0.0f, 1.0f, 0.0f, 1.0f};
  root->duration_frames = 1u;
  root->onion_skin.enabled = false;

  AnimationAPP::Composition *child = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{
                    static_cast<std::uint32_t>(kSize),
                    static_cast<std::uint32_t>(kSize), 1u});
  ASSERT_NE(child, nullptr);
  const std::uint32_t child_id = child->id;
  child->bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  AnimationAPP::Layer *child_layer = AnimationAPP::create_raster_layer(
      document, child_id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(child_layer, nullptr);
  child = AnimationAPP::find_composition_by_id(document, child_id);
  ASSERT_NE(child, nullptr);
  child_layer->content.raster.exposures.clear();
  child_layer->content.raster.exposures.push_back({0, 1, 0u});

  ASSERT_NE(AnimationAPP::create_composition_layer(document, root_id, child_id),
            nullptr);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({child_id, child_layer->id, 0u, 0u});
  AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 0u, 255u, 0u);
}

TEST_F(WglOpenGLFixture, NestedCompositionLayerRendersGrandchildPixels) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  const std::uint32_t root_id = root->id;
  root->width = kSize;
  root->height = kSize;
  root->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  root->duration_frames = 1u;
  root->onion_skin.enabled = false;

  AnimationAPP::Composition *child = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{
                    static_cast<std::uint32_t>(kSize),
                    static_cast<std::uint32_t>(kSize), 1u});
  ASSERT_NE(child, nullptr);
  const std::uint32_t child_id = child->id;
  AnimationAPP::Composition *grandchild = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{
                    static_cast<std::uint32_t>(kSize),
                    static_cast<std::uint32_t>(kSize), 1u});
  ASSERT_NE(grandchild, nullptr);
  const std::uint32_t grandchild_id = grandchild->id;

  AnimationAPP::Layer *grandchild_layer = AnimationAPP::create_raster_layer(
      document, grandchild_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(grandchild_layer, nullptr);
  const std::uint32_t grandchild_layer_id = grandchild_layer->id;
  grandchild = AnimationAPP::find_composition_by_id(document, grandchild_id);
  ASSERT_NE(grandchild, nullptr);
  grandchild_layer->content.raster.exposures.clear();
  grandchild_layer->content.raster.exposures.push_back({0, 1, 0u});

  ASSERT_NE(
      AnimationAPP::create_composition_layer(document, child_id, grandchild_id),
      nullptr);
  ASSERT_NE(AnimationAPP::create_composition_layer(document, root_id, child_id),
            nullptr);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace =
      makeSolidCanvas(kSize, kSize, 0u, 0u, 255u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({grandchild_id, grandchild_layer_id, 0u, 0u});
  AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 0u, 0u, 255u);
}

TEST_F(WglOpenGLFixture,
       SiblingCompositionLayersWithDifferentSizesKeepTheirPixels) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kRootWidth = 12;
  constexpr int kRootHeight = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  const std::uint32_t root_id = root->id;
  root->width = kRootWidth;
  root->height = kRootHeight;
  root->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  root->duration_frames = 1u;
  root->onion_skin.enabled = false;

  AnimationAPP::Composition *red_comp = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{4u, 4u, 1u});
  ASSERT_NE(red_comp, nullptr);
  const std::uint32_t red_comp_id = red_comp->id;
  AnimationAPP::Layer *red_layer = AnimationAPP::create_raster_layer(
      document, red_comp_id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(red_layer, nullptr);
  const std::uint32_t red_layer_id = red_layer->id;
  red_comp = AnimationAPP::find_composition_by_id(document, red_comp_id);
  ASSERT_NE(red_comp, nullptr);
  red_layer->content.raster.exposures.clear();
  red_layer->content.raster.exposures.push_back({0, 1, 0u});

  AnimationAPP::Composition *green_comp = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{8u, 4u, 1u});
  ASSERT_NE(green_comp, nullptr);
  const std::uint32_t green_comp_id = green_comp->id;
  AnimationAPP::Layer *green_layer = AnimationAPP::create_raster_layer(
      document, green_comp_id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(green_layer, nullptr);
  const std::uint32_t green_layer_id = green_layer->id;
  green_comp = AnimationAPP::find_composition_by_id(document, green_comp_id);
  ASSERT_NE(green_comp, nullptr);
  green_layer->content.raster.exposures.clear();
  green_layer->content.raster.exposures.push_back({0, 1, 0u});

  AnimationAPP::Layer *red_comp_layer =
      AnimationAPP::create_composition_layer(document, root_id, red_comp_id);
  ASSERT_NE(red_comp_layer, nullptr);
  red_comp_layer->transform.position = {-3.0f, 0.0f};
  AnimationAPP::Layer *green_comp_layer =
      AnimationAPP::create_composition_layer(document, root_id, green_comp_id);
  ASSERT_NE(green_comp_layer, nullptr);
  green_comp_layer->transform.position = {2.0f, 0.0f};

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = 4u;
  runtime_states[0].height = 4u;
  runtime_states[0].paint_workspace = makeSolidCanvas(4, 4, 255u, 0u, 0u);
  runtime_states[1].width = 8u;
  runtime_states[1].height = 4u;
  runtime_states[1].paint_workspace = makeSolidCanvas(8, 4, 0u, 255u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({red_comp_id, red_layer_id, 0u, 0u});
  bindings.push_back({green_comp_id, green_layer_id, 0u, 1u});
  AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, 2, 4, 255u, 0u, 0u);
  expectFramebufferPixelNear(*output, 9, 4, 0u, 255u, 0u);
}

TEST_F(WglOpenGLFixture,
       RuntimeCompositionCycleFailsThenRendererCanRenderAgain) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *root =
      AnimationAPP::find_default_composition(document);
  ASSERT_NE(root, nullptr);
  const std::uint32_t root_id = root->id;
  root->width = kSize;
  root->height = kSize;
  root->bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  root->duration_frames = 1u;
  root->onion_skin.enabled = false;

  AnimationAPP::Composition *child = AnimationAPP::create_composition(
      document, AnimationAPP::CompositionCreateParams{
                    static_cast<std::uint32_t>(kSize),
                    static_cast<std::uint32_t>(kSize), 1u});
  ASSERT_NE(child, nullptr);
  const std::uint32_t child_id = child->id;
  AnimationAPP::Layer *child_layer = AnimationAPP::create_raster_layer(
      document, child_id, AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(child_layer, nullptr);
  const std::uint32_t child_layer_id = child_layer->id;
  child = AnimationAPP::find_composition_by_id(document, child_id);
  ASSERT_NE(child, nullptr);
  child_layer->content.raster.exposures.clear();
  child_layer->content.raster.exposures.push_back({0, 1, 0u});
  ASSERT_NE(AnimationAPP::create_composition_layer(document, root_id, child_id),
            nullptr);

  AnimationAPP::Layer cycle_layer;
  cycle_layer.id = AnimationAPP::next_layer_id(*child);
  cycle_layer.name = "Corrupt Cycle";
  cycle_layer.kind = AnimationAPP::LayerKind::Composition;
  cycle_layer.visible = true;
  cycle_layer.opacity = 1.0f;
  cycle_layer.frame_range.start_frame = 0;
  cycle_layer.frame_range.end_frame_exclusive = 1;
  cycle_layer.content.composition.source_composition_id = root_id;
  cycle_layer.transform.anchor = {static_cast<float>(kSize) * 0.5f,
                                  static_cast<float>(kSize) * 0.5f};
  child->layers.push_back(cycle_layer);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace =
      makeSolidCanvas(kSize, kSize, 255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({child_id, child_layer_id, 0u, 0u});
  AnimationAPP::RasterLayerRuntimeLookup lookup{&bindings, &runtime_states};

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  EXPECT_FALSE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));

  child = AnimationAPP::find_composition_by_id(document, child_id);
  ASSERT_NE(child, nullptr);
  ASSERT_FALSE(child->layers.empty());
  child->layers.pop_back();

  ASSERT_TRUE(composition_renderer.renderComposition(
      document, root_id, AnimationAPP::FrameTime{0}, lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 255u, 0u, 0u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCacheInvalidationRerendersChangedLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->onion_skin.enabled = false;
  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;
  layer->content.raster.exposures.clear();
  layer->content.raster.exposures.push_back({0, 1, 0u});

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = document.active_composition_id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();
  ASSERT_GT(first_stats.stores, 0u);

  runtime_states[0].paint_workspace = make_canvas(0u, 255u, 0u);
  cache.invalidateLayer(document.active_composition_id,
                        composition->active_layer_id);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 20u);
  EXPECT_GT(pixel[1], 240u);
  EXPECT_LT(pixel[2], 20u);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.invalidations, first_stats.invalidations);
  EXPECT_GT(second_stats.stores, first_stats.stores);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererKeepsRasterMaskSourceLayerRenderable) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 0u, 255u, 0u));

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 0u, 255u, 0u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererSkipsUnavailableRasterMaskSourceWithoutClearingTarget) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 255u, 255u, 255u));
  ASSERT_GE(scene.runtime_states.size(), 2u);
  scene.runtime_states[1].paint_workspace.reset();
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 255u, 0u, 0u);
}

TEST_F(WglOpenGLFixture, CompositionRendererAppliesRasterMaskOpacity) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 255u, 255u, 255u));
  ASSERT_NE(scene.target(), nullptr);
  ASSERT_NE(scene.source(), nullptr);
  scene.target()->masks.front().opacity = 0.25f;
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel =
      readTexturePixel(output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 48u);
  EXPECT_LT(pixel[0], 96u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererUsesRasterMaskAlphaInsteadOfLuminance) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 0u, 0u, 0u));
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, kSize / 2, kSize / 2, 255u, 0u, 0u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererTransparentRasterMaskClearsTargetOutput) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 0u, 0u, 0u, 0u));
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 16u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
}

TEST_F(WglOpenGLFixture, CompositionRendererInvertedRasterMaskFlipsCoverage) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeSolidCanvas(kSize, kSize, 255u, 255u, 255u));
  ASSERT_NE(scene.target(), nullptr);
  scene.target()->masks.front().inverted = true;
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 16u);
  EXPECT_LT(pixel[1], 16u);
  EXPECT_LT(pixel[2], 16u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererRasterMaskTracksTransformedTargetLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kCompositionSize = 8;
  constexpr int kLayerSize = 4;
  SingleMaskScene scene(kCompositionSize, kCompositionSize, kLayerSize,
                        kLayerSize,
                        makeSolidCanvas(kLayerSize, kLayerSize, 255u, 0u, 0u),
                        makeHalfMaskCanvas(kLayerSize, kLayerSize));
  ASSERT_NE(scene.target(), nullptr);
  scene.target()->transform.position = {1.0f, 0.0f};
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, 3, 4, 255u, 0u, 0u);
  const std::vector<unsigned char> hidden_pixel =
      readTexturePixel(output->getColorTexture()->getID(), 5, 4);
  ASSERT_EQ(hidden_pixel.size(), 4u);
  EXPECT_LT(hidden_pixel[0], 16u);
  EXPECT_LT(hidden_pixel[1], 16u);
  EXPECT_LT(hidden_pixel[2], 16u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererFeatheredRasterMaskSoftensBoundary) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 12;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.target(), nullptr);
  scene.target()->masks.front().feather_radius = 2.0f;
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);

  const std::vector<unsigned char> inside =
      readTexturePixel(output->getColorTexture()->getID(), 2, kSize / 2);
  const std::vector<unsigned char> feathered_edge = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  const std::vector<unsigned char> outside = readTexturePixel(
      output->getColorTexture()->getID(), kSize - 2, kSize / 2);
  ASSERT_EQ(inside.size(), 4u);
  ASSERT_EQ(feathered_edge.size(), 4u);
  ASSERT_EQ(outside.size(), 4u);

  EXPECT_GT(inside[0], 220u);
  EXPECT_LT(outside[0], 20u);
  EXPECT_GT(feathered_edge[0], 20u);
  EXPECT_LT(feathered_edge[0], 220u);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCacheInvalidatesWhenMaskSettingsChange) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  SingleMaskScene scene(kSize, kSize, kSize, kSize,
                        makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
                        makeHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.source(), nullptr);
  scene.source()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &scene.document;
  request.composition_id = scene.composition_id;
  request.runtime_lookup = &scene.lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  expectFramebufferPixelNear(*first_output, 1, 4, 255u, 0u, 0u);
  const std::vector<unsigned char> first_hidden =
      readTexturePixel(first_output->getColorTexture()->getID(), 6, 4);
  ASSERT_EQ(first_hidden.size(), 4u);
  EXPECT_LT(first_hidden[0], 16u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();

  ASSERT_NE(scene.target(), nullptr);
  scene.target()->masks.front().inverted = true;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_hidden =
      readTexturePixel(second_output->getColorTexture()->getID(), 1, 4);
  ASSERT_EQ(second_hidden.size(), 4u);
  EXPECT_LT(second_hidden[0], 16u);
  expectFramebufferPixelNear(*second_output, 6, 4, 255u, 0u, 0u);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.misses, first_stats.misses);
  EXPECT_EQ(second_stats.hits, first_stats.hits);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererAppliesTwoRasterMasksAsIntersection) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  MultiMaskScene scene(
      kSize, kSize, kSize, kSize, makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
      makeHalfMaskCanvas(kSize, kSize), makeTopHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.sourceA(), nullptr);
  ASSERT_NE(scene.sourceB(), nullptr);
  ASSERT_NE(scene.target(), nullptr);
  ASSERT_EQ(scene.target()->masks.size(), 2u);
  scene.target()->masks[0].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.target()->masks[1].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.sourceA()->visible = false;
  scene.sourceB()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, 1, 6, 255u, 0u, 0u);

  for (const auto [x, y] : {
           std::pair<int, int>{1, 1},
           std::pair<int, int>{6, 1},
           std::pair<int, int>{6, 6},
       }) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(output->getColorTexture()->getID(), x, y);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_LT(pixel[0], 16u);
    EXPECT_LT(pixel[1], 16u);
    EXPECT_LT(pixel[2], 16u);
  }
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCombinesRasterMaskAddAndSubtractModes) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  MultiMaskScene scene(
      kSize, kSize, kSize, kSize, makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
      makeHalfMaskCanvas(kSize, kSize), makeTopHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.target(), nullptr);
  ASSERT_EQ(scene.target()->masks.size(), 2u);
  ASSERT_NE(scene.sourceA(), nullptr);
  ASSERT_NE(scene.sourceB(), nullptr);
  scene.target()->masks[0].mode = AnimationAPP::LayerMaskMode::Add;
  scene.target()->masks[1].mode = AnimationAPP::LayerMaskMode::Subtract;
  scene.sourceA()->visible = false;
  scene.sourceB()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition_renderer.renderComposition(
      scene.document, scene.composition_id, AnimationAPP::FrameTime{0},
      scene.lookup));
  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  expectFramebufferPixelNear(*output, 1, 1, 255u, 0u, 0u);

  for (const auto [x, y] : {
           std::pair<int, int>{1, 6},
           std::pair<int, int>{6, 1},
           std::pair<int, int>{6, 6},
       }) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(output->getColorTexture()->getID(), x, y);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_LT(pixel[0], 16u);
    EXPECT_LT(pixel[1], 16u);
    EXPECT_LT(pixel[2], 16u);
  }
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCacheInvalidatesWhenMaskSourceContentChangesInStack) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  MultiMaskScene scene(
      kSize, kSize, kSize, kSize, makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
      makeHalfMaskCanvas(kSize, kSize), makeTopHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.sourceA(), nullptr);
  ASSERT_NE(scene.sourceB(), nullptr);
  ASSERT_NE(scene.target(), nullptr);
  ASSERT_EQ(scene.target()->masks.size(), 2u);
  scene.target()->masks[0].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.target()->masks[1].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.sourceA()->visible = false;
  scene.sourceB()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &scene.document;
  request.composition_id = scene.composition_id;
  request.runtime_lookup = &scene.lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  expectFramebufferPixelNear(*first_output, 1, 6, 255u, 0u, 0u);
  const std::vector<unsigned char> first_bottom_left =
      readTexturePixel(first_output->getColorTexture()->getID(), 1, 1);
  ASSERT_EQ(first_bottom_left.size(), 4u);
  EXPECT_LT(first_bottom_left[0], 16u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();

  scene.runtime_states[2].paint_workspace =
      makeSolidCanvas(kSize, kSize, 255u, 255u, 255u);
  ASSERT_NE(scene.sourceB(), nullptr);
  scene.sourceB()->content_revision += 1u;
  scene.sourceB()->render_revision += 1u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  expectFramebufferPixelNear(*second_output, 1, 1, 255u, 0u, 0u);
  expectFramebufferPixelNear(*second_output, 1, 6, 255u, 0u, 0u);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.misses, first_stats.misses);
  EXPECT_EQ(second_stats.hits, first_stats.hits);
}

TEST_F(WglOpenGLFixture,
       CompositionRendererCacheInvalidatesWhenMaskOrderChanges) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;
  MultiMaskScene scene(
      kSize, kSize, kSize, kSize, makeSolidCanvas(kSize, kSize, 255u, 0u, 0u),
      makeHalfMaskCanvas(kSize, kSize), makeTopHalfMaskCanvas(kSize, kSize));
  ASSERT_NE(scene.sourceA(), nullptr);
  ASSERT_NE(scene.sourceB(), nullptr);
  ASSERT_NE(scene.target(), nullptr);
  ASSERT_EQ(scene.target()->masks.size(), 2u);
  scene.target()->masks[0].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.target()->masks[1].mode = AnimationAPP::LayerMaskMode::Intersect;
  scene.sourceA()->visible = false;
  scene.sourceB()->visible = false;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &scene.document;
  request.composition_id = scene.composition_id;
  request.runtime_lookup = &scene.lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  expectFramebufferPixelNear(*first_output, 1, 6, 255u, 0u, 0u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();

  ASSERT_NE(scene.target(), nullptr);
  ASSERT_EQ(scene.target()->masks.size(), 2u);
  std::swap(scene.target()->masks[0], scene.target()->masks[1]);
  scene.target()->render_revision += 1u;
  scene.target()->content_revision += 1u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  expectFramebufferPixelNear(*second_output, 1, 6, 255u, 0u, 0u);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.misses, first_stats.misses);
  EXPECT_EQ(second_stats.hits, first_stats.hits);
}

TEST_F(WglOpenGLFixture, CompositionRendererAppliesRasterLayerBlendMode) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);

  AnimationAPP::Layer *bottom = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(bottom, nullptr);
  const std::uint32_t bottom_id = bottom->id;

  AnimationAPP::Layer *top = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(top, nullptr);
  const std::uint32_t top_id = top->id;
  bottom = AnimationAPP::find_layer_by_id(*composition, bottom_id);
  top = AnimationAPP::find_layer_by_id(*composition, top_id);
  ASSERT_NE(bottom, nullptr);
  ASSERT_NE(top, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->onion_skin.enabled = false;

  bottom->content.raster.width = kSize;
  bottom->content.raster.height = kSize;
  bottom->content.raster.exposures.clear();
  bottom->content.raster.exposures.push_back({0, 1, 0u});

  top->content.raster.width = kSize;
  top->content.raster.height = kSize;
  top->content.raster.exposures.clear();
  top->content.raster.exposures.push_back({0, 1, 1u});
  top->blend_mode = AnimationAPP::BlendMode::Screen;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace = make_canvas(0u, 0u, 255u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back({document.active_composition_id, bottom_id, 0u, 0u});
  bindings.push_back({document.active_composition_id, top_id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::FrameTime frame;
  frame.frame_index = 0;
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, frame, lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 240u);
  EXPECT_LT(pixel[1], 20u);
  EXPECT_GT(pixel[2], 240u);
  EXPECT_GT(pixel[3], 240u);

  top->blend_mode = AnimationAPP::BlendMode::Multiply;
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, frame, lookup));

  output = composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  pixel = readTexturePixel(output->getColorTexture()->getID(), kSize / 2,
                           kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 20u);
  EXPECT_LT(pixel[1], 20u);
  EXPECT_LT(pixel[2], 20u);
  EXPECT_GT(pixel[3], 240u);
}

TEST_F(WglOpenGLFixture, CachedCompositionOutputStillPresentsAndReadsBack) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->onion_skin.enabled = false;
  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;
  layer->content.raster.exposures.clear();
  layer->content.raster.exposures.push_back({0, 1, 0u});

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 8u)));
  AnimationAPP::PresentPass present_pass;
  ASSERT_TRUE(present_pass.initialize());
  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("phase10_cache_present_output", kSize, kSize, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = document.active_composition_id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_composition =
      composition_renderer.currentOutput();
  ASSERT_NE(first_composition, nullptr);
  ASSERT_TRUE(present_pass.presentToOutput(*first_composition, output));
  std::vector<unsigned char> first_pixel =
      readTexturePixel(output.getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  EXPECT_GT(first_pixel[0], 240u);
  EXPECT_LT(first_pixel[1], 20u);
  EXPECT_LT(first_pixel[2], 20u);
  ASSERT_GT(cache.stats().stores, 0u);

  runtime_states[0].paint_workspace = make_canvas(0u, 255u, 0u);
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *cached_composition =
      composition_renderer.currentOutput();
  ASSERT_NE(cached_composition, nullptr);
  ASSERT_TRUE(present_pass.presentToOutput(*cached_composition, output));
  std::vector<unsigned char> cached_pixel =
      readTexturePixel(output.getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(cached_pixel.size(), 4u);
  EXPECT_GT(cached_pixel[0], 240u);
  EXPECT_LT(cached_pixel[1], 20u);
  EXPECT_LT(cached_pixel[2], 20u);
  EXPECT_GE(cache.stats().hits, 1u);
}

TEST_F(WglOpenGLFixture,
       DefaultCacheConfigStoresCompositionPreviewEntries) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 1u;
  composition->onion_skin.enabled = false;
  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;
  layer->content.raster.exposures.clear();
  layer->content.raster.exposures.push_back({0, 1, 0u});

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  AnimationAPP::FrameCache cache;
  AnimationAPP::FrameCacheConfig config;
  config.max_entries = 2u;
  config.max_megapixels_per_entry = 8u;
  config.preview_min_render_cost_us = 0u;
  config.preview_min_repeat_requests = 1u;
  ASSERT_TRUE(cache.initialize(config));

  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = document.active_composition_id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_pixel = readTexturePixel(
      first_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  EXPECT_GT(first_pixel[0], 240u);
  EXPECT_LT(first_pixel[1], 20u);
  EXPECT_LT(first_pixel[2], 20u);
  EXPECT_GT(cache.stats().stores, 0u);
  EXPECT_EQ(cache.stats().hits, 0u);
  EXPECT_GT(cache.stats().current_bytes, 0u);

  runtime_states[0].paint_workspace = make_canvas(0u, 255u, 0u);
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_pixel = readTexturePixel(
      second_output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(second_pixel.size(), 4u);
  EXPECT_GT(second_pixel[0], 240u);
  EXPECT_LT(second_pixel[1], 20u);
  EXPECT_LT(second_pixel[2], 20u);
  EXPECT_GT(cache.stats().stores, 0u);
  EXPECT_EQ(cache.stats().hits, 1u);
  EXPECT_GT(cache.stats().current_bytes, 0u);
}

TEST_F(WglOpenGLFixture, CompositionPreviewSkipsTemporalEffectCaching) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = 4u;
  composition->height = 4u;
  AnimationAPP::RasterLayer& raster = layer->content.raster;
  raster.width = 4u;
  raster.height = 4u;
  raster.exposures.push_back({0, 1, 1u});

  std::vector<std::uint8_t> white_pixels(4u * 4u * 4u, 255u);
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(4, 4));
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, white_pixels.data(), 4, 4, true));

  AnimationAPP::RasterLayerRuntimeState runtime;
  runtime.width = 4u;
  runtime.height = 4u;
  runtime.paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime));
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      composition->id, layer->id, raster.exposures.front().drawing_id, 0u});

  const std::filesystem::path temp_root = uniquePath("temporal_effect_pkg", "");
  const std::filesystem::path package_root =
      temp_root / "app.effects.temporal_invert";
  write_temporal_invert_effect_package(package_root);

  animationapp_test::configure_source_assets_path();
  AnimationAPP::EffectPackageIndex effect_package_index;
  effect_package_index.rebuild(temp_root, {});
  const AnimationAPP::EffectPackage* temporal_package =
      effect_package_index.find_by_id("app.effects.temporal_invert");
  ASSERT_NE(temporal_package, nullptr);

  AnimationAPP::Effect effect = instantiate_effect_from_package(
      *temporal_package,
      AnimationAPP::EffectParameterMap{},
      true);
  layer->effect_stack.add(effect);

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::EffectExecutor effect_executor;
  ASSERT_TRUE(effect_executor.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(
      &composite_pass,
      &effect_executor,
      &effect_package_index);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::FrameCache cache;
  AnimationAPP::FrameCacheConfig config = make_cache_config(2u, 8u);
  config.preview_min_render_cost_us = 0u;
  config.preview_min_repeat_requests = 1u;
  ASSERT_TRUE(cache.initialize(config));

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;
  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = composition->id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;
  request.frame = AnimationAPP::FrameTime{0};

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer* first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_pixel =
      readTexturePixel(first_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();
  EXPECT_EQ(first_stats.hits, 0u);
  EXPECT_EQ(first_stats.misses, 0u);
  EXPECT_EQ(first_stats.stores, 0u);
  EXPECT_EQ(first_stats.admission_attempts, 0u);
  EXPECT_EQ(first_stats.current_bytes, 0u);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer* second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_pixel =
      readTexturePixel(second_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(second_pixel.size(), 4u);
  EXPECT_EQ(second_pixel, first_pixel);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_EQ(second_stats.hits, 0u);
  EXPECT_EQ(second_stats.misses, 0u);
  EXPECT_EQ(second_stats.stores, 0u);
  EXPECT_EQ(second_stats.admission_attempts, 0u);
  EXPECT_EQ(second_stats.current_bytes, 0u);

  std::error_code remove_ec;
  std::filesystem::remove_all(temp_root, remove_ec);
}

TEST_F(WglOpenGLFixture, OnionSkinDisabledRendersCurrentFrameOnly) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 4u;
  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 4;

  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;

  AnimationAPP::RasterLayer &canonical = layer->content.raster;
  canonical.exposures.clear();
  canonical.exposures.push_back({0, 1, 0u});
  canonical.exposures.push_back({1, 1, 1u});
  canonical.exposures.push_back({2, 1, 2u});

  composition->onion_skin.enabled = false;
  composition->onion_skin.previous_count = 1u;
  composition->onion_skin.next_count = 1u;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(3);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace = make_canvas(0u, 255u, 0u);
  runtime_states[2].width = kSize;
  runtime_states[2].height = kSize;
  runtime_states[2].paint_workspace = make_canvas(0u, 0u, 255u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 1u, 1u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 2u, 2u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{1},
      lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 20u);
  EXPECT_GT(pixel[1], 235u);
  EXPECT_LT(pixel[2], 20u);
}

TEST_F(WglOpenGLFixture, OnionSkinOverlaysTintedFramesAndSkipsMissingExposure) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 5u;
  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 5;

  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;

  AnimationAPP::RasterLayer &canonical = layer->content.raster;
  canonical.exposures.clear();
  canonical.exposures.push_back({0, 1, 0u});
  canonical.exposures.push_back({1, 1, 1u});
  canonical.exposures.push_back({2, 1, 2u});

  composition->onion_skin.enabled = true;
  composition->onion_skin.previous_count =
      2u; // frame -1 is missing and should be skipped
  composition->onion_skin.next_count =
      2u; // frame +2 is missing and should be skipped
  composition->onion_skin.opacity_levels_enabled = false;
  composition->onion_skin.opacity_start = 0.5f;
  composition->onion_skin.previous_tint_rgba = {1.0f, 0.0f, 0.0f, 1.0f};
  composition->onion_skin.next_tint_rgba = {0.0f, 0.0f, 1.0f, 1.0f};

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a = 255u) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t index = static_cast<std::size_t>(i) * 4u;
      pixels[index + 0] = r;
      pixels[index + 1] = g;
      pixels[index + 2] = b;
      pixels[index + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(3);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace =
      make_canvas(255u, 255u, 255u); // previous frame
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace =
      make_canvas(0u, 0u, 0u, 0u); // transparent current frame
  runtime_states[2].width = kSize;
  runtime_states[2].height = kSize;
  runtime_states[2].paint_workspace =
      make_canvas(255u, 255u, 255u); // next frame

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 1u, 1u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 2u, 2u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{1},
      lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);

  EXPECT_NEAR(static_cast<int>(pixel[0]), 85, 8);
  EXPECT_NEAR(static_cast<int>(pixel[1]), 0, 8);
  EXPECT_NEAR(static_cast<int>(pixel[2]), 170, 8);
  EXPECT_NEAR(static_cast<int>(pixel[3]), 191, 8);
}

TEST_F(WglOpenGLFixture, OnionSkinIgnoresNonActiveRasterLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *inactive_layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(inactive_layer, nullptr);
  const std::uint32_t inactive_layer_id = inactive_layer->id;
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  inactive_layer =
      AnimationAPP::find_layer_by_id(*composition, inactive_layer_id);
  ASSERT_NE(inactive_layer, nullptr);
  AnimationAPP::Layer *active_layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(active_layer, nullptr);
  ASSERT_NE(active_layer->id, inactive_layer->id);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 3u;
  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
  composition->active_layer_id = active_layer->id;
  composition->onion_skin.enabled = true;
  composition->onion_skin.previous_count = 1u;
  composition->onion_skin.next_count = 0u;
  composition->onion_skin.opacity_start = 1.0f;
  composition->onion_skin.previous_tint_rgba = {1.0f, 0.0f, 0.0f, 1.0f};

  inactive_layer->frame_range.start_frame = 0;
  inactive_layer->frame_range.end_frame_exclusive = 3;
  active_layer->frame_range.start_frame = 0;
  active_layer->frame_range.end_frame_exclusive = 3;

  ASSERT_NE(AnimationAPP::raster_content(*inactive_layer), nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*active_layer), nullptr);
  AnimationAPP::RasterLayer &inactive_raster = inactive_layer->content.raster;
  inactive_raster.width = kSize;
  inactive_raster.height = kSize;
  inactive_raster.exposures.clear();
  inactive_raster.exposures.push_back({0, 1, 0u});

  AnimationAPP::RasterLayer &active_raster = active_layer->content.raster;
  active_raster.width = kSize;
  active_raster.height = kSize;
  active_raster.exposures.clear();

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   255u);
  for (int i = 0; i < kSize * kSize; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    pixels[index + 0] = 255u;
    pixels[index + 1] = 255u;
    pixels[index + 2] = 255u;
    pixels[index + 3] = 255u;
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize, true));

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(1);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, inactive_layer->id, 0u, 0u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{1},
      lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_EQ(pixel[0], 0u);
  EXPECT_EQ(pixel[1], 0u);
  EXPECT_EQ(pixel[2], 0u);
  EXPECT_EQ(pixel[3], 0u);
}

TEST_F(WglOpenGLFixture, ActiveFrameSwitchKeepsCompositionOutputSizeStable) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 16;
  constexpr int kHeight = 12;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = kWidth;
  composition->height = kHeight;
  composition->duration_frames = 3u;
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 3;

  layer->content.raster.width = kWidth;
  layer->content.raster.height = kHeight;

  AnimationAPP::RasterLayer &canonical = layer->content.raster;
  canonical.exposures.clear();
  canonical.exposures.push_back({0, 1, 0u});
  canonical.exposures.push_back({1, 1, 1u});
  composition->onion_skin.enabled = false;

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kWidth, kHeight));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth * kHeight * 4), 0u);
    for (int i = 0; i < kWidth * kHeight; ++i) {
      const std::size_t idx = static_cast<std::size_t>(i) * 4u;
      pixels[idx + 0] = r;
      pixels[idx + 1] = g;
      pixels[idx + 2] = b;
      pixels[idx + 3] = 255u;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kWidth, kHeight, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kWidth;
  runtime_states[0].height = kHeight;
  runtime_states[0].paint_workspace = make_canvas(255u, 0u, 0u);
  runtime_states[1].width = kWidth;
  runtime_states[1].height = kHeight;
  runtime_states[1].paint_workspace = make_canvas(0u, 255u, 0u);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());

  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));
  const AnimationAPP::Framebuffer *output0 =
      composition_renderer.currentOutput();
  ASSERT_NE(output0, nullptr);
  EXPECT_EQ(output0->getWidth(), kWidth);
  EXPECT_EQ(output0->getHeight(), kHeight);

  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{1},
      lookup));
  const AnimationAPP::Framebuffer *output1 =
      composition_renderer.currentOutput();
  ASSERT_NE(output1, nullptr);
  EXPECT_EQ(output1->getWidth(), kWidth);
  EXPECT_EQ(output1->getHeight(), kHeight);
}

TEST_F(WglOpenGLFixture, OnionSkinTintUsesAlphaMaskForBlackSourceStrokes) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 8;

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = kSize;
  composition->height = kSize;
  composition->duration_frames = 3u;
  ASSERT_TRUE(composition->set_active_frame(AnimationAPP::FrameTime{1}));
  layer->frame_range.start_frame = 0;
  layer->frame_range.end_frame_exclusive = 3;

  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;

  AnimationAPP::RasterLayer &canonical = layer->content.raster;
  canonical.exposures.clear();
  canonical.exposures.push_back({0, 1, 0u});
  canonical.exposures.push_back({1, 1, 1u});

  composition->onion_skin.enabled = true;
  composition->onion_skin.previous_count = 1u;
  composition->onion_skin.next_count = 0u;
  composition->onion_skin.opacity_start = 1.0f;
  composition->onion_skin.previous_tint_rgba = {1.0f, 0.0f, 0.0f, 1.0f};

  auto make_canvas = [&](std::uint8_t r, std::uint8_t g, std::uint8_t b,
                         std::uint8_t a) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int i = 0; i < kSize * kSize; ++i) {
      const std::size_t idx = static_cast<std::size_t>(i) * 4u;
      pixels[idx + 0] = r;
      pixels[idx + 1] = g;
      pixels[idx + 2] = b;
      pixels[idx + 3] = a;
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize, true));
    return canvas;
  };

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states(2);
  runtime_states[0].width = kSize;
  runtime_states[0].height = kSize;
  runtime_states[0].paint_workspace =
      make_canvas(0u, 0u, 0u, 255u); // black source alpha mask
  runtime_states[1].width = kSize;
  runtime_states[1].height = kSize;
  runtime_states[1].paint_workspace =
      make_canvas(0u, 0u, 0u, 0u); // transparent current

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 0u, 0u});
  bindings.push_back(
      {document.active_composition_id, composition->active_layer_id, 1u, 1u});

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{1},
      lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel = readTexturePixel(
      output->getColorTexture()->getID(), kSize / 2, kSize / 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[0], 230u);
  EXPECT_LT(pixel[1], 20u);
  EXPECT_LT(pixel[2], 20u);
  EXPECT_GT(pixel[3], 230u);
}

TEST_F(WglOpenGLFixture, LiveCanvasBrushStrokeComposesAndPresents) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  AnimationAPP::BrushSettings brush;
  brush.name = "Composition Regression Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(canvas->applyBrushSettings(brush), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(16.0f, 12.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const GLuint sourceTextureId = canvas->getDisplayTextureID();
  ASSERT_NE(sourceTextureId, 0u);

  auto countDarkPixels = [&](GLuint textureId, int yBegin, int yEnd) {
    int count = 0;
    for (int y = yBegin; y < yEnd; ++y) {
      for (int x = 0; x < kSize; ++x) {
        const std::vector<unsigned char> pixel =
            readTexturePixel(textureId, x, y);
        if (pixel.size() == 4u && pixel[3] > 96u && pixel[0] < 96u &&
            pixel[1] < 96u && pixel[2] < 96u) {
          ++count;
        }
      }
    }
    return count;
  };

  const int sourceBottomDark = countDarkPixels(sourceTextureId, 0, kSize / 2);
  const int sourceTopDark = countDarkPixels(sourceTextureId, kSize / 2, kSize);
  ASSERT_GT(sourceTopDark, 20);
  ASSERT_LT(sourceBottomDark, sourceTopDark / 4);

  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  composition->width = kSize;
  composition->height = kSize;
  composition->bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  AnimationAPP::Layer *layer = AnimationAPP::create_raster_layer(
      document, composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(layer, nullptr);
  ASSERT_EQ(composition->layers.size(), 1u);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);
  layer->content.raster.width = kSize;
  layer->content.raster.height = kSize;
  layer->content.raster.exposures.push_back({0, 1, 0u});

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtimeStates;
  runtimeStates.emplace_back();
  runtimeStates[0].width = kSize;
  runtimeStates[0].height = kSize;
  runtimeStates[0].paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      document.active_composition_id,
      composition->active_layer_id,
      0u,
      0u,
  });

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtimeStates;

  AnimationAPP::LayerCompositePass compositePass;
  ASSERT_TRUE(compositePass.initialize());
  AnimationAPP::CompositionRenderer compositionRenderer(&compositePass);
  ASSERT_TRUE(compositionRenderer.initialize());
  ASSERT_TRUE(compositionRenderer.renderComposition(
      document, document.active_composition_id, AnimationAPP::FrameTime{0},
      lookup));

  const AnimationAPP::Framebuffer *compositionOutput =
      compositionRenderer.currentOutput();
  ASSERT_NE(compositionOutput, nullptr);
  ASSERT_TRUE(compositionOutput->isValid());

  const GLuint compositionTextureId =
      compositionOutput->getColorTexture()->getID();
  const int compositionBottomDark =
      countDarkPixels(compositionTextureId, 0, kSize / 2);
  const int compositionTopDark =
      countDarkPixels(compositionTextureId, kSize / 2, kSize);
  EXPECT_GT(compositionTopDark, 20);
  EXPECT_LT(compositionBottomDark, compositionTopDark / 4);

  AnimationAPP::PresentPass presentPass;
  ASSERT_TRUE(presentPass.initialize());

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create("live_canvas_composed_output", kSize, kSize, false,
                            GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST,
                            GL_CLAMP_TO_EDGE));
  ASSERT_TRUE(presentPass.presentToOutput(*compositionOutput, output));

  const GLuint outputTextureId = output.getColorTexture()->getID();
  const int outputBottomDark = countDarkPixels(outputTextureId, 0, kSize / 2);
  const int outputTopDark = countDarkPixels(outputTextureId, kSize / 2, kSize);
  EXPECT_GT(outputTopDark, 20);
  EXPECT_LT(outputBottomDark, outputTopDark / 4);
}

TEST_F(WglOpenGLFixture, BrushStampAdditiveBlendAccumulatesCoverage) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;

  AnimationAPP::PaintLayerRuntime canvas;
  ASSERT_TRUE(canvas.initialize(kSize, kSize));

  AnimationAPP::BrushSettings brush;
  brush.name = "Additive Blend Regression Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      14.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      0.2f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(canvas.applyBrushSettings(brush), 0);

  auto stamp_center = [&]() {
    canvas.beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(16.0f, 16.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
    canvas.update();
    canvas.endStroke();
    return readTexturePixel(canvas.getDisplayTextureID(), 16, 16);
  };

  const std::vector<unsigned char> first = stamp_center();
  const std::vector<unsigned char> second = stamp_center();
  ASSERT_EQ(first.size(), 4u);
  ASSERT_EQ(second.size(), 4u);

  EXPECT_GT(first[3], 0u);
  EXPECT_LT(first[3], 255u);
  EXPECT_GT(second[3], first[3]);
  EXPECT_LE(second[0], first[0]);
  EXPECT_LE(second[1], first[1]);
  EXPECT_LE(second[2], first[2]);
}

TEST_F(WglOpenGLFixture, EraserStrokeClearsActiveLayerAlpha) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> red(static_cast<std::size_t>(kSize * kSize * 4),
                                0u);
  for (int i = 0; i < kSize * kSize; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    red[index + 0u] = 255u;
    red[index + 3u] = 255u;
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, red.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::BrushSettings eraser;
  eraser.name = "Alpha Eraser";
  eraser.type = AnimationAPP::BrushType::Eraser;
  eraser.blendMode = AnimationAPP::BlendMode::Normal;
  eraser.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  eraser.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  eraser.rotationMode = AnimationAPP::RotationMode::Fixed;
  eraser.color = glm::vec4(1.0f);
  ASSERT_EQ(canvas->applyBrushSettings(eraser), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(16.0f, 16.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const GLuint erasedTextureId = canvas->getDisplayTextureID();
  ASSERT_NE(erasedTextureId, 0u);
  const std::vector<unsigned char> center =
      readTexturePixel(erasedTextureId, kSize / 2, kSize / 2);
  ASSERT_EQ(center.size(), 4u);
  EXPECT_LT(center[0], 8u);
  EXPECT_LT(center[1], 8u);
  EXPECT_LT(center[2], 8u);
  EXPECT_LT(center[3], 8u);

  const std::vector<unsigned char> corner =
      readTexturePixel(erasedTextureId, 0, 0);
  ASSERT_EQ(corner.size(), 4u);
  EXPECT_GT(corner[0], 240u);
  EXPECT_LT(corner[1], 8u);
  EXPECT_LT(corner[2], 8u);
  EXPECT_GT(corner[3], 240u);
}

TEST_F(WglOpenGLFixture, EraserStrokeUsesBrushTipTextureCoverage) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;
  constexpr int kTipSize = 8;
  AnimationAPP::ImageRgba8 tip;
  tip.width = kTipSize;
  tip.height = kTipSize;
  tip.pixels.resize(static_cast<std::size_t>(kTipSize * kTipSize * 4), 0u);
  for (int y = 0; y < kTipSize; ++y) {
    for (int x = 0; x < kTipSize / 2; ++x) {
      const std::size_t index = (static_cast<std::size_t>(y) * kTipSize +
                                 static_cast<std::size_t>(x)) *
                                4u;
      tip.pixels[index + 0u] = 255u;
      tip.pixels[index + 3u] = 255u;
    }
  }

  const std::filesystem::path tip_png =
      uniquePath("eraser_texture_tip", ".png");
  ASSERT_TRUE(
      AnimationAPP::write_image_rgba8_for_test(tip_png.string().c_str(), tip));

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> red(static_cast<std::size_t>(kSize * kSize * 4),
                                0u);
  for (int i = 0; i < kSize * kSize; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    red[index + 0u] = 255u;
    red[index + 3u] = 255u;
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, red.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::BrushSettings eraser;
  eraser.name = "Textured Alpha Eraser";
  eraser.type = AnimationAPP::BrushType::Eraser;
  eraser.brushTipURI = tip_png.string();
  eraser.size = AnimationAPP::ParameterSettings(
      16.0f, AnimationAPP::InputSource::Constant);
  eraser.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  eraser.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  eraser.rotationMode = AnimationAPP::RotationMode::Fixed;
  eraser.color = glm::vec4(1.0f);
  ASSERT_EQ(canvas->applyBrushSettings(eraser), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(16.0f, 16.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const GLuint erasedTextureId = canvas->getDisplayTextureID();
  ASSERT_NE(erasedTextureId, 0u);
  const std::vector<unsigned char> erasedSide =
      readTexturePixel(erasedTextureId, 12, 16);
  const std::vector<unsigned char> protectedSide =
      readTexturePixel(erasedTextureId, 20, 16);
  ASSERT_EQ(erasedSide.size(), 4u);
  ASSERT_EQ(protectedSide.size(), 4u);
  EXPECT_LT(erasedSide[3], 16u);
  EXPECT_GT(protectedSide[0], 240u);
  EXPECT_GT(protectedSide[3], 240u);

  std::error_code ignored;
  std::filesystem::remove(tip_png, ignored);
}

TEST_F(WglOpenGLFixture,
       TextureBrushSourceImageColorIgnoresSelectedBrushColor) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;
  constexpr int kTipSize = 8;
  AnimationAPP::ImageRgba8 tip;
  tip.width = kTipSize;
  tip.height = kTipSize;
  tip.pixels.resize(static_cast<std::size_t>(kTipSize * kTipSize * 4), 0u);
  for (int i = 0; i < kTipSize * kTipSize; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    tip.pixels[index + 2u] = 255u;
    tip.pixels[index + 3u] = 255u;
  }

  const std::filesystem::path tip_png =
      uniquePath("source_image_texture_tip", ".png");
  ASSERT_TRUE(
      AnimationAPP::write_image_rgba8_for_test(tip_png.string().c_str(), tip));

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  AnimationAPP::BrushSettings brush;
  brush.name = "Source Image Tip Brush";
  brush.type = AnimationAPP::BrushType::Texture;
  brush.tipColorMode = AnimationAPP::BrushTipColorMode::SourceImage;
  brush.brushTipURI = tip_png.string();
  brush.size = AnimationAPP::ParameterSettings(
      16.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(canvas->applyBrushSettings(brush), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(16.0f, 16.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const std::vector<unsigned char> pixel =
      readTexturePixel(canvas->getDisplayTextureID(), 16, 16);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_LT(pixel[0], 32u);
  EXPECT_LT(pixel[1], 32u);
  EXPECT_GT(pixel[2], 220u);
  EXPECT_GT(pixel[3], 220u);

  std::error_code ignored;
  std::filesystem::remove(tip_png, ignored);
}

TEST_F(WglOpenGLFixture,
       BlurStrokePreservesUntouchedLivePixelsAcrossPingPongSwaps) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 8; y < 18; ++y) {
    for (int x = 8; x < 18; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  auto countDarkPixels = [&](GLuint texture_id) {
    int count = 0;
    for (int y = 0; y < kSize; ++y) {
      for (int x = 0; x < kSize; ++x) {
        const std::vector<unsigned char> pixel =
            readTexturePixel(texture_id, x, y);
        if (pixel.size() == 4u && pixel[3] > 160u && pixel[0] < 64u &&
            pixel[1] < 64u && pixel[2] < 64u) {
          ++count;
        }
      }
    }
    return count;
  };

  const int before_count = countDarkPixels(canvas->getDisplayTextureID());
  ASSERT_GT(before_count, 80);

  AnimationAPP::BrushSettings blur;
  blur.name = "Transparent No-op Blur";
  blur.type = AnimationAPP::BrushType::Blur;
  blur.blendMode = AnimationAPP::BlendMode::Normal;
  blur.size = AnimationAPP::ParameterSettings(
      12.0f, AnimationAPP::InputSource::Constant);
  blur.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.spacing = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.rotationMode = AnimationAPP::RotationMode::Fixed;
  blur.color = glm::vec4(0.0f);
  blur.blur.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.blur.radius = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(blur), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(50.0f, 50.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const int after_count = countDarkPixels(canvas->getDisplayTextureID());
  EXPECT_GE(after_count, before_count - 4)
      << "A blur stamp away from existing pixels must not commit a partial "
         "live_next buffer";
}

TEST_F(WglOpenGLFixture, BlurStrokeWritesSourceDrivenScratchBackToActiveLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 24; y < 40; ++y) {
    for (int x = 20; x < 36; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  const auto readAlpha = [&](int x, int y) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(canvas->getDisplayTextureID(), x, y);
    return pixel.size() == 4u ? pixel[3] : 0u;
  };

  ASSERT_EQ(readAlpha(36, 32), 0u);

  AnimationAPP::BrushSettings blur;
  blur.name = "Scratch Target Blur";
  blur.type = AnimationAPP::BrushType::Blur;
  blur.blendMode = AnimationAPP::BlendMode::Normal;
  blur.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  blur.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.spacing = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.rotationMode = AnimationAPP::RotationMode::Fixed;
  blur.color = glm::vec4(0.0f);
  blur.blur.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.blur.radius = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(blur), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(37.0f, 32.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  EXPECT_GT(readAlpha(36, 32), 0u)
      << "Source-driven blur must render its stamp into scratch before "
         "compositing to live pixels";
}

TEST_F(WglOpenGLFixture,
       BlurStrokeRefreshesCanvasSampleBetweenSequentialStamps) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 80;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 24; y < 56; ++y) {
    for (int x = 20; x < 31; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  const auto readAlpha = [&](int x, int y) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(canvas->getDisplayTextureID(), x, y);
    return pixel.size() == 4u ? pixel[3] : 0u;
  };

  ASSERT_EQ(readAlpha(42, 40), 0u);

  AnimationAPP::BrushSettings blur;
  blur.name = "Sequential Source Cache Blur";
  blur.type = AnimationAPP::BrushType::Blur;
  blur.blendMode = AnimationAPP::BlendMode::Normal;
  blur.size = AnimationAPP::ParameterSettings(
      20.0f, AnimationAPP::InputSource::Constant);
  blur.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  blur.rotationMode = AnimationAPP::RotationMode::Fixed;
  blur.color = glm::vec4(0.0f);
  blur.blur.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.blur.radius = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(blur), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(32.0f, 40.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(40.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(48.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.032),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(56.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.048),
                         0.016f);
  canvas->update();
  canvas->endStroke();

  EXPECT_GT(readAlpha(42, 40), 8u) << "Later source-driven stamps must sample "
                                      "pixels written by earlier stamps";
}

TEST_F(WglOpenGLFixture,
       StandardStrokeKeepsBridgeSegmentAcrossIncrementalUpdates) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 96;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  AnimationAPP::BrushSettings brush;
  brush.name = "Incremental Hard Round";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      12.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.01f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(canvas->applyBrushSettings(brush), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(12.0f, 48.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(28.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  EXPECT_TRUE(canvas->update().painted);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(44.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.032),
                         0.016f);
  EXPECT_TRUE(canvas->update().painted);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(60.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.048),
                         0.016f);
  EXPECT_TRUE(canvas->update().painted);
  canvas->endStroke();

  std::vector<std::uint8_t> output;
  ASSERT_TRUE(
      AnimationAPP::export_paint_layer_rgba8_for_test(*canvas, &output));
  const auto alpha_at = [&](int x, int y) {
    return output[static_cast<std::size_t>((y * kSize + x) * 4 + 3)];
  };

  EXPECT_GT(alpha_at(20, 48), 180u);
  EXPECT_GT(alpha_at(36, 48), 180u) << "Incremental updates must not drop the "
                                       "bridge segment between stroke batches";
}

TEST_F(WglOpenGLFixture,
       LiquifyStrokeSamplesUpdatedWorkDestBetweenSequentialStamps) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 80;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 24; y < 56; ++y) {
    for (int x = 20; x < 31; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  const auto readAlpha = [&](int x, int y) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(canvas->getDisplayTextureID(), x, y);
    return pixel.size() == 4u ? pixel[3] : 0u;
  };

  ASSERT_EQ(readAlpha(50, 40), 0u);

  AnimationAPP::BrushSettings liquify;
  liquify.name = "Sequential Work Dest Liquify";
  liquify.type = AnimationAPP::BrushType::Liquify;
  liquify.blendMode = AnimationAPP::BlendMode::Normal;
  liquify.size = AnimationAPP::ParameterSettings(
      16.0f, AnimationAPP::InputSource::Constant);
  liquify.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  liquify.rotationMode = AnimationAPP::RotationMode::Fixed;
  liquify.color = glm::vec4(0.0f);
  liquify.liquify.mode = AnimationAPP::LiquifyMode::Push;
  liquify.liquify.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.liquify.radius = AnimationAPP::ParameterSettings(
      0.35f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(liquify), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(32.0f, 40.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(40.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(48.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.032),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(56.0f, 40.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.048),
                         0.016f);
  canvas->update();
  canvas->endStroke();

  EXPECT_GT(readAlpha(50, 40), 8u)
      << "Liquify push stamps must sample and carry from updated active-layer "
         "work_dest";
}

TEST_F(WglOpenGLFixture,
       LiquifyStrokeDoesNotBakeOpaqueUnderlayIntoActiveLayer) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  AnimationAPP::Framebuffer underlay;
  ASSERT_TRUE(underlay.create("liquify_opaque_underlay", kSize, kSize, false,
                              GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                              GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(underlay, 0.0f, 1.0f, 0.0f, 1.0f);
  canvas->setCanvasSampleUnderlay(&underlay);

  AnimationAPP::BrushSettings liquify;
  liquify.name = "Underlay Isolation Liquify";
  liquify.type = AnimationAPP::BrushType::Liquify;
  liquify.blendMode = AnimationAPP::BlendMode::Normal;
  liquify.size = AnimationAPP::ParameterSettings(
      24.0f, AnimationAPP::InputSource::Constant);
  liquify.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.spacing = AnimationAPP::ParameterSettings(
      0.08f, AnimationAPP::InputSource::Constant);
  liquify.rotationMode = AnimationAPP::RotationMode::Fixed;
  liquify.color = glm::vec4(0.0f);
  liquify.liquify.mode = AnimationAPP::LiquifyMode::Push;
  liquify.liquify.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.liquify.radius = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(liquify), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(24.0f, 32.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(40.0f, 32.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  canvas->update();
  canvas->endStroke();

  const auto readPixel = [&](int x, int y) {
    return readTexturePixel(canvas->getDisplayTextureID(), x, y);
  };
  const std::vector<unsigned char> p0 = readPixel(24, 32);
  const std::vector<unsigned char> p1 = readPixel(32, 32);
  const std::vector<unsigned char> p2 = readPixel(40, 32);
  ASSERT_EQ(p0.size(), 4u);
  ASSERT_EQ(p1.size(), 4u);
  ASSERT_EQ(p2.size(), 4u);
  EXPECT_EQ(p0[3], 0u);
  EXPECT_EQ(p1[3], 0u);
  EXPECT_EQ(p2[3], 0u);
}

TEST_F(WglOpenGLFixture, LiquifyShaderModesVisiblyDifferAndPreserveAlpha) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;
  constexpr int kCenter = 32;

  const auto render_mode = [&](AnimationAPP::LiquifyMode mode) {
    auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
    EXPECT_TRUE(canvas->initialize(kSize, kSize));

    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kSize * kSize * 4), 0u);
    for (int y = 10; y < 54; ++y) {
      for (int x = 10; x < 54; ++x) {
        const std::size_t index = (static_cast<std::size_t>(y) * kSize +
                                   static_cast<std::size_t>(x)) *
                                  4u;
        pixels[index + 0u] = static_cast<std::uint8_t>(x * 4);
        pixels[index + 1u] = static_cast<std::uint8_t>(y * 4);
        pixels[index + 2u] = static_cast<std::uint8_t>((x + y) * 2);
        pixels[index + 3u] = 255u;
      }
    }
    EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
        *canvas, pixels.data(), kSize, kSize,
        /*pixels_top_to_bottom=*/true));

    AnimationAPP::BrushSettings liquify;
    liquify.name = "Mode Test Liquify";
    liquify.type = AnimationAPP::BrushType::Liquify;
    liquify.blendMode = AnimationAPP::BlendMode::Normal;
    liquify.size = AnimationAPP::ParameterSettings(
        36.0f, AnimationAPP::InputSource::Constant);
    liquify.opacity = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    liquify.flow = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    liquify.hardness = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    liquify.spacing = AnimationAPP::ParameterSettings(
        0.12f, AnimationAPP::InputSource::Constant);
    liquify.rotationMode = AnimationAPP::RotationMode::Fixed;
    liquify.color = glm::vec4(0.0f);
    liquify.liquify.mode = mode;
    liquify.liquify.strength = AnimationAPP::ParameterSettings(
        0.65f, AnimationAPP::InputSource::Constant);
    liquify.liquify.radius = AnimationAPP::ParameterSettings(
        0.75f, AnimationAPP::InputSource::Constant);
    EXPECT_EQ(canvas->applyBrushSettings(liquify), 0);

    canvas->beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(static_cast<float>(kCenter), static_cast<float>(kCenter)),
        1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
    canvas->continueStroke(
        AnimationAPP::StrokePoint(glm::vec2(static_cast<float>(kCenter + 1),
                                            static_cast<float>(kCenter)),
                                  1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.016),
        0.016f);
    canvas->update();
    canvas->endStroke();

    const GLuint texture_id = canvas->getDisplayTextureID();
    return std::array<std::vector<unsigned char>, 4>{
        readTexturePixel(texture_id, 42, 32),
        readTexturePixel(texture_id, 40, 24),
        readTexturePixel(texture_id, 32, 32),
        readTexturePixel(texture_id, 4, 4),
    };
  };

  const auto push = render_mode(AnimationAPP::LiquifyMode::Push);
  const auto twirl_cw = render_mode(AnimationAPP::LiquifyMode::TwirlClockwise);
  const auto twirl_ccw =
      render_mode(AnimationAPP::LiquifyMode::TwirlCounterClockwise);
  const auto pucker = render_mode(AnimationAPP::LiquifyMode::Pucker);
  const auto bloat = render_mode(AnimationAPP::LiquifyMode::Bloat);

  const auto pixel_distance = [](const std::vector<unsigned char> &a,
                                 const std::vector<unsigned char> &b) {
    int distance = 0;
    for (std::size_t i = 0; i < 4u; ++i) {
      distance += std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
    }
    return distance;
  };

  ASSERT_EQ(push[0].size(), 4u);
  ASSERT_EQ(twirl_cw[1].size(), 4u);
  ASSERT_EQ(twirl_ccw[1].size(), 4u);
  ASSERT_EQ(pucker[0].size(), 4u);
  ASSERT_EQ(bloat[0].size(), 4u);

  EXPECT_GT(pixel_distance(twirl_cw[1], twirl_ccw[1]), 24)
      << "Twirl directions should produce different source samples";
  EXPECT_GT(static_cast<int>(pucker[0][0]), static_cast<int>(bloat[0][0]) + 12)
      << "Pucker should sample farther from center than bloat on an x gradient";
  EXPECT_GT(pixel_distance(push[0], pucker[0]), 24)
      << "Push should remain distinct from radial pucker";

  for (const auto &mode_pixels : {push, twirl_cw, twirl_ccw, pucker, bloat}) {
    EXPECT_GT(mode_pixels[2][3], 200u)
        << "Opaque center source should stay opaque through liquify";
    EXPECT_EQ(mode_pixels[3][3], 0u)
        << "Transparent pixels outside the affected brush footprint must stay "
           "transparent";
  }
}

TEST_F(WglOpenGLFixture,
       LiquifyRadialModesUseTopLeftLayerCoordinatesOffCenter) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;
  constexpr int kCenterX = 20;
  constexpr int kCenterY = 14;
  constexpr int kProbeX = 32;
  constexpr int kProbeY = 14;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 0; y < kSize; ++y) {
    for (int x = 0; x < kSize; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 0u] = static_cast<std::uint8_t>(x * 4);
      pixels[index + 1u] = static_cast<std::uint8_t>(y * 4);
      pixels[index + 2u] = 0u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::BrushSettings liquify;
  liquify.name = "Off Center Radial Liquify";
  liquify.type = AnimationAPP::BrushType::Liquify;
  liquify.blendMode = AnimationAPP::BlendMode::Normal;
  liquify.size = AnimationAPP::ParameterSettings(
      34.0f, AnimationAPP::InputSource::Constant);
  liquify.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.spacing = AnimationAPP::ParameterSettings(
      0.12f, AnimationAPP::InputSource::Constant);
  liquify.rotationMode = AnimationAPP::RotationMode::Fixed;
  liquify.color = glm::vec4(0.0f);
  liquify.liquify.mode = AnimationAPP::LiquifyMode::Pucker;
  liquify.liquify.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.liquify.radius = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(liquify), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(static_cast<float>(kCenterX), static_cast<float>(kCenterY)),
      1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(
      AnimationAPP::StrokePoint(glm::vec2(static_cast<float>(kCenterX + 1),
                                          static_cast<float>(kCenterY)),
                                1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.016),
      0.016f);
  canvas->update();
  canvas->endStroke();

  const std::vector<unsigned char> probe = readTexturePixel(
      canvas->getDisplayTextureID(), kProbeX, kSize - 1 - kProbeY);
  ASSERT_EQ(probe.size(), 4u);
  EXPECT_GT(probe[3], 220u);
  EXPECT_LT(probe[1], 120u) << "Off-center radial liquify sampled from "
                               "bottom-origin coordinates instead of layer Y";
}

TEST_F(WglOpenGLFixture, BlurStrokeDoesNotPullRgbFromTransparentWhiteUnderlay) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 0; y < kSize; ++y) {
    for (int x = 20; x < 32; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 128u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::Framebuffer underlay;
  ASSERT_TRUE(underlay.create("blur_transparent_white_underlay", kSize, kSize,
                              false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                              GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(underlay, 1.0f, 1.0f, 1.0f, 0.0f);
  canvas->setCanvasSampleUnderlay(&underlay);

  AnimationAPP::BrushSettings blur;
  blur.name = "Transparent White Underlay Blur";
  blur.type = AnimationAPP::BrushType::Blur;
  blur.blendMode = AnimationAPP::BlendMode::Normal;
  blur.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  blur.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.spacing = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.rotationMode = AnimationAPP::RotationMode::Fixed;
  blur.color = glm::vec4(0.0f);
  blur.blur.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  blur.blur.radius = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(blur), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(32.0f, 32.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->update();
  canvas->endStroke();

  const std::vector<unsigned char> pixel =
      readTexturePixel(canvas->getDisplayTextureID(), 32, 32);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[3], 12u);
  EXPECT_GT(pixel[0], pixel[1] + 48u);
  EXPECT_GT(pixel[0], pixel[2] + 48u);
}

TEST_F(WglOpenGLFixture,
       SmudgeStrokeDoesNotPullRgbFromTransparentWhiteUnderlay) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                   0u);
  for (int y = 0; y < kSize; ++y) {
    for (int x = 20; x < 32; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kSize + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 128u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kSize, kSize,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::Framebuffer underlay;
  ASSERT_TRUE(underlay.create("smudge_transparent_white_underlay", kSize, kSize,
                              false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                              GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(underlay, 1.0f, 1.0f, 1.0f, 0.0f);
  canvas->setCanvasSampleUnderlay(&underlay);

  AnimationAPP::BrushSettings smudge;
  smudge.name = "Transparent White Underlay Smudge";
  smudge.type = AnimationAPP::BrushType::Smudge;
  smudge.blendMode = AnimationAPP::BlendMode::Normal;
  smudge.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  smudge.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
  smudge.color = glm::vec4(0.0f);
  smudge.smudge.mode = AnimationAPP::SmudgeMode::Smear;
  smudge.smudge.pickup = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.length = AnimationAPP::ParameterSettings(
      0.8f, AnimationAPP::InputSource::Constant);
  smudge.smudge.radius = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(smudge), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(28.0f, 32.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(32.0f, 32.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(38.0f, 32.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.032),
                         0.016f);
  canvas->update();
  canvas->endStroke();

  const std::vector<unsigned char> pixel =
      readTexturePixel(canvas->getDisplayTextureID(), 34, 32);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[3], 4u);
  EXPECT_GT(pixel[0], pixel[1] + 32u);
  EXPECT_GT(pixel[0], pixel[2] + 32u);
}

TEST_F(WglOpenGLFixture, FastSmudgeStrokeKeepsInflatedSourceSamplesValid) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 192;
  constexpr int kHeight = 96;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kWidth, kHeight));

  std::vector<std::uint8_t> pixels(
      static_cast<std::size_t>(kWidth * kHeight * 4), 0u);
  for (int y = 0; y < kHeight; ++y) {
    for (int x = 0; x < kWidth; ++x) {
      const std::size_t index =
          (static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)) *
          4u;
      pixels[index + 1u] = 255u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, pixels.data(), kWidth, kHeight,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::Framebuffer underlay;
  ASSERT_TRUE(underlay.create("fast_smudge_transparent_white_underlay", kWidth,
                              kHeight, false, GL_RGBA16F, GL_RGBA, GL_FLOAT,
                              GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(underlay, 1.0f, 1.0f, 1.0f, 0.0f);
  canvas->setCanvasSampleUnderlay(&underlay);

  AnimationAPP::BrushSettings smudge;
  smudge.name = "Fast Source Sampling Smudge";
  smudge.type = AnimationAPP::BrushType::Smudge;
  smudge.blendMode = AnimationAPP::BlendMode::Normal;
  smudge.size = AnimationAPP::ParameterSettings(
      30.0f, AnimationAPP::InputSource::Constant);
  smudge.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.spacing = AnimationAPP::ParameterSettings(
      0.08f, AnimationAPP::InputSource::Constant);
  smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
  smudge.color = glm::vec4(0.0f);
  smudge.smudge.mode = AnimationAPP::SmudgeMode::Smear;
  smudge.smudge.pickup = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.length = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.radius = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas->applyBrushSettings(smudge), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(22.0f, 48.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(82.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.008),
                         0.008f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(142.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.008f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(170.0f, 48.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.024),
                         0.008f);
  canvas->update();
  canvas->endStroke();

  for (int x = 32; x <= 160; x += 16) {
    const std::vector<unsigned char> pixel =
        readTexturePixel(canvas->getDisplayTextureID(), x, 48);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(pixel[3], 220u) << "x=" << x;
    EXPECT_GT(pixel[1], 220u) << "x=" << x;
    EXPECT_LT(pixel[0], 48u) << "x=" << x;
    EXPECT_LT(pixel[2], 48u) << "x=" << x;
  }
}

TEST_F(WglOpenGLFixture, MediumMarkerStyleSmudgeBrushPaintsColorOnBlankCanvas) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(kSize, kSize));

  AnimationAPP::BrushSettings marker;
  marker.name = "Medium Marker Regression";
  marker.type = AnimationAPP::BrushType::Smudge;
  marker.blendMode = AnimationAPP::BlendMode::Normal;
  marker.size = AnimationAPP::ParameterSettings(
      20.2f, AnimationAPP::InputSource::Constant);
  marker.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  marker.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  marker.hardness = AnimationAPP::ParameterSettings(
      0.52f, AnimationAPP::InputSource::Constant);
  marker.ratio =
      AnimationAPP::ParameterSettings(0.5f, AnimationAPP::InputSource::Speed);
  marker.ratio.curve.clear();
  marker.ratio.curve.addPoint(0.0f, 0.9f);
  marker.ratio.curve.addPoint(0.45f, 0.7f);
  marker.ratio.curve.addPoint(1.0f, 0.5f);
  marker.angle = 1.5708f;
  marker.rotationMode = AnimationAPP::RotationMode::DrawingAngle;
  marker.rotationSmoothingSeconds = 0.16f;
  marker.smoothing = 0.5f;
  marker.spacing = AnimationAPP::ParameterSettings(
      0.01f, AnimationAPP::InputSource::Constant);
  marker.dabsPerBasicRadius = 7.0f;
  marker.smudge.mode = AnimationAPP::SmudgeMode::Smear;
  marker.smudge.pickup = AnimationAPP::ParameterSettings(
      0.9f, AnimationAPP::InputSource::Constant);
  marker.smudge.length = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  marker.smudge.radius = AnimationAPP::ParameterSettings(
      0.5f, AnimationAPP::InputSource::Constant);
  marker.smudge.colorBlend = AnimationAPP::ParameterSettings(
      0.43f, AnimationAPP::InputSource::Pressure);
  marker.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  marker.precision.autoSmoothing = true;
  marker.precision.antiAliasing = 0.65f;
  ASSERT_EQ(canvas->applyBrushSettings(marker), 0);

  canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(18.0f, 32.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(32.0f, 32.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.016),
                         0.016f);
  canvas->continueStroke(AnimationAPP::StrokePoint(glm::vec2(46.0f, 32.0f),
                                                   1.0f, glm::vec2(0.0f), 0.0f,
                                                   0.0f, 0u, 0.032),
                         0.016f);
  canvas->update();
  canvas->endStroke();

  const std::vector<unsigned char> pixel =
      readTexturePixel(canvas->getDisplayTextureID(), 32, 32);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_GT(pixel[3], 32u)
      << "Medium Marker-style smudge brush must deposit paint on blank canvas";
  EXPECT_GT(pixel[0], pixel[1] + 48u);
  EXPECT_GT(pixel[0], pixel[2] + 48u);
}

TEST_F(WglOpenGLFixture,
       ProjectIoRoundTripPreservesNonDefaultCompositionSizeAndRasterPixels) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 96;
  constexpr int kHeight = 48;

  AnimationAPP::ProjectDocument source_document =
      AnimationAPP::make_default_project_document();

  AnimationAPP::Composition *source_composition =
      AnimationAPP::find_composition_by_id(
          source_document, source_document.active_composition_id);
  ASSERT_NE(source_composition, nullptr);
  source_composition->width = static_cast<std::uint32_t>(kWidth);
  source_composition->height = static_cast<std::uint32_t>(kHeight);
  source_composition->fps_num = 24u;
  source_composition->fps_den = 1u;
  source_composition->duration_frames = 120u;
  source_composition->bg_rgba = {1.0f, 1.0f, 1.0f, 1.0f};
  AnimationAPP::Layer *source_layer = AnimationAPP::create_raster_layer(
      source_document, source_composition->id,
      AnimationAPP::ExposureCreationMode::HoldUntilNext);
  ASSERT_NE(source_layer, nullptr);
  ASSERT_EQ(source_composition->layers.size(), 1u);
  ASSERT_NE(AnimationAPP::raster_content(*source_layer), nullptr);
  source_layer->content.raster.width = static_cast<std::uint32_t>(kWidth);
  source_layer->content.raster.height = static_cast<std::uint32_t>(kHeight);
  source_layer->content.raster.exposures.push_back({0, 120, 0u});

  auto source_canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(source_canvas->initialize(kWidth, kHeight));

  AnimationAPP::BrushSettings brush;
  brush.name = "Phase07 Io Smoke Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      20.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.04f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(source_canvas->applyBrushSettings(brush), 0);

  source_canvas->beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(20.0f, 20.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  source_canvas->continueStroke(
      AnimationAPP::StrokePoint(glm::vec2(70.0f, 24.0f), 1.0f, glm::vec2(0.0f),
                                0.0f, 0.0f, 0u, 0.05),
      0.05f);
  source_canvas->update();
  source_canvas->endStroke();

  std::vector<AnimationAPP::RasterLayerRuntimeState> source_runtime_states;
  source_runtime_states.emplace_back();
  source_runtime_states[0].width = static_cast<std::uint32_t>(kWidth);
  source_runtime_states[0].height = static_cast<std::uint32_t>(kHeight);
  source_runtime_states[0].paint_workspace = std::move(source_canvas);
  ASSERT_TRUE(
      AnimationAPP::flush_paint_workspace_to_tiled_runtime(source_runtime_states[0]));

  std::vector<AnimationAPP::RasterLayerBinding> source_bindings;
  source_bindings.push_back(AnimationAPP::RasterLayerBinding{
      source_document.active_composition_id,
      source_composition->active_layer_id,
      0u,
      0u,
  });

  struct SourceIoContext {
    const std::vector<AnimationAPP::RasterLayerBinding> *bindings = nullptr;
    const std::vector<AnimationAPP::RasterLayerRuntimeState> *runtime_states =
        nullptr;
  } source_io_context{&source_bindings, &source_runtime_states};

  const auto read_layer =
      [](void *user_context, std::uint32_t composition_id,
         std::uint32_t layer_id, AnimationAPP::DrawingId payload_id,
         AnimationAPP::RasterPayloadManifest *out_manifest,
         std::vector<AnimationAPP::RasterPayloadTilePixels> *out_tiles) -> bool {
    if (!user_context || !out_manifest || !out_tiles) {
      return false;
    }
    const auto *context = static_cast<const SourceIoContext *>(user_context);
    if (!context->bindings || !context->runtime_states) {
      return false;
    }
    for (const AnimationAPP::RasterLayerBinding &binding : *context->bindings) {
      if (binding.composition_id != composition_id ||
          binding.layer_id != layer_id || binding.drawing_id != payload_id) {
        continue;
      }
      if (binding.runtime_index >= context->runtime_states->size()) {
        return false;
      }
      const AnimationAPP::RasterLayerRuntimeState &runtime =
          (*context->runtime_states)[binding.runtime_index];
      if (!AnimationAPP::make_raster_payload_manifest(
              payload_id,
              runtime.width,
              runtime.height,
              out_manifest) ||
          !AnimationAPP::export_all_raster_runtime_payload_tiles_rgba8(
              runtime,
              out_tiles)) {
        return false;
      }
      return true;
    }
    return false;
  };

  AnimationAPP::ProjectRuntimeRasterSource source_io;
  source_io.user_context = &source_io_context;
  source_io.read_layer_tiles = read_layer;

  const std::filesystem::path project_path =
      std::filesystem::temp_directory_path() /
      "phase07_project_io_gl_smoke.aapp";
  std::error_code remove_ec;
  std::filesystem::remove(project_path, remove_ec);
  ASSERT_TRUE(AnimationAPP::save_project(source_document, source_io,
                                         project_path.string().c_str()));

  AnimationAPP::ProjectDocument loaded_document;
  std::vector<std::tuple<std::uint32_t, std::uint32_t, AnimationAPP::DrawingId,
                         AnimationAPP::ImageRgba8>>
      loaded_payloads;

  const auto write_layer =
      [](void *user_context, std::uint32_t composition_id,
         std::uint32_t layer_id, AnimationAPP::DrawingId payload_id,
         const AnimationAPP::RasterPayloadManifest &manifest,
         const std::vector<AnimationAPP::RasterPayloadTilePixels> &tiles) -> bool {
    if (!user_context) {
      return false;
    }
    AnimationAPP::ImageRgba8 image;
    if (!AnimationAPP::compose_raster_payload_image(manifest, tiles, &image)) {
      return false;
    }
    auto *payloads = static_cast<std::vector<
        std::tuple<std::uint32_t, std::uint32_t, AnimationAPP::DrawingId,
                   AnimationAPP::ImageRgba8>> *>(user_context);
    payloads->push_back(
        {composition_id, layer_id, payload_id, image});
    return true;
  };

  AnimationAPP::ProjectRuntimeRasterSink sink_io;
  sink_io.user_context = &loaded_payloads;
  sink_io.write_layer_tiles = write_layer;
  ASSERT_TRUE(AnimationAPP::load_project(&loaded_document, sink_io,
                                         project_path.string().c_str()));

  ASSERT_EQ(loaded_payloads.size(), 1u);
  const AnimationAPP::Composition *loaded_composition =
      AnimationAPP::find_composition_by_id(
          loaded_document, loaded_document.active_composition_id);
  ASSERT_NE(loaded_composition, nullptr);
  EXPECT_EQ(loaded_composition->width, static_cast<std::uint32_t>(kWidth));
  EXPECT_EQ(loaded_composition->height, static_cast<std::uint32_t>(kHeight));

  auto restored_canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  const AnimationAPP::ImageRgba8 &restored_image =
      std::get<3>(loaded_payloads[0]);
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *restored_canvas, restored_image.pixels.data(), restored_image.width,
      restored_image.height,
      /*pixels_top_to_bottom=*/true));

  std::vector<AnimationAPP::RasterLayerRuntimeState> loaded_runtime_states;
  loaded_runtime_states.emplace_back();
  loaded_runtime_states[0].width = static_cast<std::uint32_t>(kWidth);
  loaded_runtime_states[0].height = static_cast<std::uint32_t>(kHeight);
  loaded_runtime_states[0].paint_workspace = std::move(restored_canvas);

  std::vector<AnimationAPP::RasterLayerBinding> loaded_bindings;
  loaded_bindings.push_back(AnimationAPP::RasterLayerBinding{
      loaded_document.active_composition_id,
      loaded_composition->active_layer_id,
      0u,
      0u,
  });

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &loaded_bindings;
  lookup.runtime_states = &loaded_runtime_states;

  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(&composite_pass);
  ASSERT_TRUE(composition_renderer.initialize());
  ASSERT_TRUE(composition_renderer.renderComposition(
      loaded_document, loaded_document.active_composition_id,
      AnimationAPP::FrameTime{0}, lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  EXPECT_EQ(output->getWidth(), kWidth);
  EXPECT_EQ(output->getHeight(), kHeight);

  const auto count_dark = [&](GLuint texture_id) {
    int dark = 0;
    for (int y = 0; y < kHeight; ++y) {
      for (int x = 0; x < kWidth; ++x) {
        const std::vector<unsigned char> pixel =
            readTexturePixel(texture_id, x, y);
        if (pixel.size() == 4u && pixel[0] < 80u && pixel[1] < 80u &&
            pixel[2] < 80u) {
          ++dark;
        }
      }
    }
    return dark;
  };

  const GLuint output_texture_id = output->getColorTexture()->getID();
  EXPECT_GT(count_dark(output_texture_id), 20);

  std::filesystem::remove(project_path, remove_ec);
}

TEST_F(WglOpenGLFixture, BrushShaderSmudgeModesSampleDistinctly) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_smudge_modes");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      staticBrushFragmentSource(brushFrag, 1, 1, 1, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  std::vector<unsigned char> gradient(8u * 8u * 4u, 0u);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * 8 + x) * 4u;
      gradient[i + 0] = static_cast<unsigned char>(x * 32);
      gradient[i + 1] = 0u;
      gradient[i + 2] = 0u;
      gradient[i + 3] = 255u;
    }
  }
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("canvas_gradient", 8, 8, gradient.data(),
                               GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_modes", 8, 8, false, GL_RGBA16F,
                                GL_RGBA, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));

  const std::vector<uint32_t> instance = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f,
      0.0f, 1.0f, 0.7f, 0.5f, 0.0f, glm::vec2(1.0f, 0.0f),
      glm::vec2(-2.0f, 0.0f));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
               instance.data(), GL_STREAM_DRAW);
  setupPackedInstanceLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  canvasTex.bind(6);

  glBindVertexArray(vao);

  auto renderModeRed = [&](int mode) {
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    const std::string modeFrag =
        staticBrushFragmentSource(brushFrag, 1, 1, 1, mode);
    EXPECT_FALSE(modeFrag.empty());
    if (!brushShader.loadFromSource(
            staticBrushVertexSource(brushVert, false, true, false, false, true),
            modeFrag)) {
      return 0;
    }
    const GLuint modeBlockIndex =
        glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
    EXPECT_NE(modeBlockIndex, GL_INVALID_INDEX);
    glUniformBlockBinding(brushShader.getID(), modeBlockIndex, 0);
    brushShader.use();
    brushShader.setMat4("uProjection", glm::value_ptr(projection));
    brushShader.setInt("uCanvasState", 6);
    brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
    brushShader.setInt("uUseTexture", 0);
    brushShader.setInt("uUseTextureArray", 0);
    brushShader.setInt("uLayerCount", 0);
    brushShader.setInt("uMaskingEnabled", 0);
    brushShader.setInt("uMaskUseTexture", 0);
    brushShader.setInt("uMaskUseTextureArray", 0);
    brushShader.setInt("uMaskLayerCount", 0);
    brushShader.setInt("uMaskCompositeOp", 0);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    const std::vector<unsigned char> pixels =
        scratchFbo.getColorTexture()->read(4, 4, 1, 1);
    EXPECT_EQ(pixels.size(), 4u);
    return static_cast<int>(pixels[0]);
  };

  const int smearRed = renderModeRed(0);
  const int blenderRed = renderModeRed(2);
  const int kritaSmearRed = renderModeRed(3);
  const int kritaDullRed = renderModeRed(4);

  EXPECT_LT(smearRed, 40)
      << "Smear should use the old long trailing source sample";
  EXPECT_NEAR(blenderRed, 98, 8)
      << "Blender should use the known-good short weighted source footprint";
  EXPECT_NEAR(kritaSmearRed, 36, 8) << "KritaSmear should combine the previous "
                                       "dab offset with the carry trail";
  EXPECT_NEAR(kritaDullRed, 81, 8)
      << "Dull should use the directional partial-follow footprint";

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture,
       BrushShaderAppSmudgeUsesCanvasSpaceDirectionAndCenter) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("brush_app_smudge_canvas_space");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      staticBrushFragmentSource(brushFrag, 1, 1, 1, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  std::vector<float> topRedBottomGreen(8u * 8u * 4u, 0.0f);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * 8 + x) * 4u;
      if (y >= 4) {
        topRedBottomGreen[i + 0u] = 1.0f;
      } else {
        topRedBottomGreen[i + 1u] = 1.0f;
      }
      topRedBottomGreen[i + 3u] = 1.0f;
    }
  }
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("app_smudge_vertical_canvas", 8, 8,
                               topRedBottomGreen.data(), GL_RGBA16F, GL_RGBA,
                               GL_FLOAT));

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_app_smudge_canvas_space", 8, 8, false,
                                GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  canvasTex.bind(6);

  auto renderSmudgePixel = [&](const std::vector<uint32_t> &instance, int mode,
                               int x, int y) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
                 instance.data(), GL_STREAM_DRAW);
    setupPackedInstanceLayout(vao, vbo);
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    const std::string modeFrag =
        staticBrushFragmentSource(brushFrag, 1, 1, 1, mode);
    EXPECT_FALSE(modeFrag.empty());
    if (!brushShader.loadFromSource(
            staticBrushVertexSource(brushVert, false, true, false, false, true),
            modeFrag)) {
      return std::vector<unsigned char>{};
    }
    const GLuint modeBlockIndex =
        glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
    EXPECT_NE(modeBlockIndex, GL_INVALID_INDEX);
    glUniformBlockBinding(brushShader.getID(), modeBlockIndex, 0);
    brushShader.use();
    brushShader.setMat4("uProjection", glm::value_ptr(projection));
    brushShader.setInt("uCanvasState", 6);
    brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
    brushShader.setInt("uUseTexture", 0);
    brushShader.setInt("uUseTextureArray", 0);
    brushShader.setInt("uLayerCount", 0);
    brushShader.setInt("uMaskingEnabled", 0);
    brushShader.setInt("uMaskUseTexture", 0);
    brushShader.setInt("uMaskUseTextureArray", 0);
    brushShader.setInt("uMaskLayerCount", 0);
    brushShader.setInt("uMaskCompositeOp", 0);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    std::vector<unsigned char> pixels =
        scratchFbo.getColorTexture()->read(x, y, 1, 1);
    EXPECT_EQ(pixels.size(), 4u);
    return pixels;
  };

  const std::vector<uint32_t> smearDown = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f,
      0.0f, 1.0f, 0.5f, 0.0f, 1.0f, glm::vec2(0.0f, 1.0f));
  const std::vector<unsigned char> smearPixel =
      renderSmudgePixel(smearDown, 0, 4, 4);
  ASSERT_EQ(smearPixel.size(), 4u);
  EXPECT_GT(smearPixel[0], 180u);
  EXPECT_LT(smearPixel[1], 64u) << "Smear should sample behind a downward "
                                   "app-space stroke from the top canvas half";

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture,
       SourceBackedSmudgeModesDoNotPaintTransparentBrushColor) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  const auto root = engineCoreRoot();
  const std::string brushVert =
      readTextFile(root / "assets" / "shaders" / "brush.vert");
  const std::string brushFrag =
      readTextFile(root / "assets" / "shaders" / "brush.frag");
  ASSERT_FALSE(brushVert.empty());
  ASSERT_FALSE(brushFrag.empty());

  AnimationAPP::Shader brushShader;
  brushShader.setName("source_backed_smudge_transparent_color");
  ASSERT_TRUE(brushShader.loadFromSource(
      staticBrushVertexSource(brushVert, false, true, false, false, true),
      staticBrushFragmentSource(brushFrag, 1, 1, 1, 0)));

  AnimationAPP::BrushSettingsLayout uboData{};
  uboData.bufferUniformColor = glm::vec4(1.0f);
  uboData.bufferUniformStrokeOpacity = 1.0f;
  uboData.bufferUniformSharpness = 1.0f;
  uboData.bufferUniformHardness = 1.0f;
  uboData.bufferUniformMode = 0;
  uboData.bufferUniformAccumulationMode = 0;
  uboData.bufferUniformSoftness = 0.0f;
  uboData.bufferUniformSharpnessThreshold = 0.0f;
  uboData.bufferUniformAntiAliasing = 1.0f;
  uboData.bufferUniformTipShape0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
  uboData.bufferUniformTipShape1 = glm::vec4(2.0f, 5.0f, 0.5f, 0.0f);

  GLuint ubo = 0;
  glGenBuffers(1, &ubo);
  glBindBuffer(GL_UNIFORM_BUFFER, ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(uboData), &uboData, GL_STATIC_DRAW);
  const GLuint blockIndex =
      glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
  ASSERT_NE(blockIndex, GL_INVALID_INDEX);
  glUniformBlockBinding(brushShader.getID(), blockIndex, 0);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  std::vector<unsigned char> canvas(8u * 8u * 4u, 0u);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const std::size_t i = static_cast<std::size_t>(y * 8 + x) * 4u;
      canvas[i + 0] = static_cast<unsigned char>(x * 32);
      canvas[i + 1] = static_cast<unsigned char>(255 - y * 24);
      canvas[i + 2] = 0u;
      canvas[i + 3] = 255u;
    }
  }
  AnimationAPP::Texture canvasTex;
  ASSERT_TRUE(canvasTex.create("smudge_source_canvas", 8, 8, canvas.data(),
                               GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));

  AnimationAPP::Framebuffer scratchFbo;
  ASSERT_TRUE(scratchFbo.create("scratch_source_smudge", 8, 8, false,
                                GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST,
                                GL_CLAMP_TO_EDGE));

  const std::vector<uint32_t> instance = makePackedStamp(
      glm::vec2(4.0f, 4.0f), 7.0f, glm::vec4(0.0f, 0.0f, 0.0f, 0.0f), 0.0f,
      0.0f, 1.0f, 0.5f, 0.5f, 1.0f, glm::vec2(1.0f, 0.0f),
      glm::vec2(-1.0f, 0.0f));

  GLuint vao = 0;
  GLuint vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, instance.size() * sizeof(uint32_t),
               instance.data(), GL_STREAM_DRAW);
  setupPackedInstanceLayout(vao, vbo);

  brushShader.use();
  const glm::mat4 projection = glm::ortho(0.0f, 8.0f, 8.0f, 0.0f, -1.0f, 1.0f);
  brushShader.setMat4("uProjection", glm::value_ptr(projection));
  brushShader.setInt("uCanvasState", 6);
  brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
  brushShader.setInt("uUseTexture", 0);
  brushShader.setInt("uUseTextureArray", 0);
  brushShader.setInt("uLayerCount", 0);
  brushShader.setInt("uMaskingEnabled", 0);
  brushShader.setInt("uMaskUseTexture", 0);
  brushShader.setInt("uMaskUseTextureArray", 0);
  brushShader.setInt("uMaskLayerCount", 0);
  brushShader.setInt("uMaskCompositeOp", 0);
  canvasTex.bind(6);

  auto renderModePixel = [&](int mode) {
    AnimationAPP::GlHelpers::clearFramebuffer(scratchFbo, 0.0f, 0.0f, 0.0f,
                                              0.0f);
    AnimationAPP::GlHelpers::bindFramebuffer(scratchFbo);
    animationapp_test::ScopedViewport viewport(0, 0, 8, 8);
    animationapp_test::ScopedBlendDisable blend_disabled;
    const std::string modeFrag =
        staticBrushFragmentSource(brushFrag, 1, 1, 1, mode);
    EXPECT_FALSE(modeFrag.empty());
    if (!brushShader.loadFromSource(
            staticBrushVertexSource(brushVert, false, true, false, false, true),
            modeFrag)) {
      return std::vector<unsigned char>{};
    }
    const GLuint modeBlockIndex =
        glGetUniformBlockIndex(brushShader.getID(), "bufferBrushSettings");
    EXPECT_NE(modeBlockIndex, GL_INVALID_INDEX);
    glUniformBlockBinding(brushShader.getID(), modeBlockIndex, 0);
    brushShader.use();
    brushShader.setMat4("uProjection", glm::value_ptr(projection));
    brushShader.setInt("uCanvasState", 6);
    brushShader.setVec2("uCanvasTexelSize", 1.0f / 8.0f, 1.0f / 8.0f);
    brushShader.setInt("uUseTexture", 0);
    brushShader.setInt("uUseTextureArray", 0);
    brushShader.setInt("uLayerCount", 0);
    brushShader.setInt("uMaskingEnabled", 0);
    brushShader.setInt("uMaskUseTexture", 0);
    brushShader.setInt("uMaskUseTextureArray", 0);
    brushShader.setInt("uMaskLayerCount", 0);
    brushShader.setInt("uMaskCompositeOp", 0);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    std::vector<unsigned char> pixels =
        scratchFbo.getColorTexture()->read(4, 4, 1, 1);
    EXPECT_EQ(pixels.size(), 4u);
    return pixels;
  };

  for (int mode : {3, 4}) {
    const std::vector<unsigned char> pixel = renderModePixel(mode);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_GT(static_cast<int>(pixel[0]) + static_cast<int>(pixel[1]) +
                  static_cast<int>(pixel[2]),
              80)
        << "mode " << mode
        << " rendered transparent black brush color instead of source color";
    EXPECT_GT(pixel[3], 220u)
        << "mode " << mode
        << " should write explicit straight alpha for valid filter output";
  }

  std::vector<unsigned char> transparentCanvas(8u * 8u * 4u, 0u);
  AnimationAPP::Texture transparentCanvasTex;
  ASSERT_TRUE(transparentCanvasTex.create("smudge_transparent_source_canvas", 8,
                                          8, transparentCanvas.data(), GL_RGBA8,
                                          GL_RGBA, GL_UNSIGNED_BYTE));
  transparentCanvasTex.bind(6);
  for (int mode : {0, 2, 3, 4}) {
    const std::vector<unsigned char> pixel = renderModePixel(mode);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_LT(pixel[3], 8u)
        << "mode " << mode
        << " should not create opaque black from transparent source";
  }

  std::vector<unsigned char> whiteCanvas(8u * 8u * 4u, 255u);
  AnimationAPP::Texture whiteCanvasTex;
  ASSERT_TRUE(whiteCanvasTex.create("smudge_uniform_white_source_canvas", 8, 8,
                                    whiteCanvas.data(), GL_RGBA8, GL_RGBA,
                                    GL_UNSIGNED_BYTE));
  whiteCanvasTex.bind(6);
  for (int mode : {0, 2, 3, 4}) {
    const std::vector<unsigned char> pixel = renderModePixel(mode);
    ASSERT_EQ(pixel.size(), 4u);
    EXPECT_LT(pixel[3], 8u)
        << "mode " << mode
        << " should not stamp when source-only smudge samples uniform white";
  }

  glDeleteVertexArrays(1, &vao);
  glDeleteBuffers(1, &vbo);
  glDeleteBuffers(1, &ubo);
}

TEST_F(WglOpenGLFixture,
       LoadProjectFailureWithoutCurrentContextRollsBackLiveState) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings brush;
  brush.name = "Load Rollback Guard Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  renderer.setBrushSettings(brush);

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = 18.0f;
  pointer.y = 32.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));

  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  pointer.x = 34.0f;
  ASSERT_TRUE(renderer.handlePointer(pointer));

  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  auto export_pixels = [&](std::vector<std::uint8_t> *out_pixels) {
    AnimationAPP::PaintLayerRuntime *runtime =
        renderer.getActivePaintLayerRuntime();
    ASSERT_NE(runtime, nullptr);
    ASSERT_TRUE(
        AnimationAPP::export_paint_layer_rgba8_for_test(*runtime, out_pixels));
  };
  const auto alpha_at = [&](const std::vector<std::uint8_t> &pixels, int x,
                            int y) {
    return pixels[static_cast<std::size_t>((y * kSize + x) * 4 + 3)];
  };

  std::vector<std::uint8_t> before_pixels;
  export_pixels(&before_pixels);
  EXPECT_GT(alpha_at(before_pixels, 26, 32), 180u);

  const std::filesystem::path project_path =
      uniquePath("phase11_load_project_rollback", ".aapp");
  ASSERT_TRUE(renderer.saveProjectToFile(project_path.string()));

  {
    animationapp_test::ScopedCurrentContextReleased released;
    EXPECT_FALSE(renderer.loadProjectFromFile(project_path.string()));
  }
  ASSERT_TRUE(GlTestFixture::sharedContext()->makeCurrent());

  std::vector<std::uint8_t> after_failed_load_pixels;
  export_pixels(&after_failed_load_pixels);
  EXPECT_EQ(after_failed_load_pixels, before_pixels);

  pointer.x = 42.0f;
  pointer.y = 18.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  pointer.x = 52.0f;
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  std::vector<std::uint8_t> after_repaint_pixels;
  export_pixels(&after_repaint_pixels);
  EXPECT_GT(alpha_at(after_repaint_pixels, 47, 18), 180u);
  EXPECT_GT(alpha_at(after_repaint_pixels, 26, 32), 180u);

  std::error_code ec;
  std::filesystem::remove(project_path, ec);
}

TEST_F(WglOpenGLFixture,
       TimelineMutationFailureWithoutCurrentContextRollsBackLiveState) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  enum class FailureCase {
    CreateBlankFrame,
    DuplicateDrawing,
  };

  const auto case_name = [](FailureCase failure_case) {
    switch (failure_case) {
    case FailureCase::CreateBlankFrame:
      return "create_blank_frame";
    case FailureCase::DuplicateDrawing:
      return "duplicate_drawing";
    }
    return "unknown";
  };

  const std::array<FailureCase, 2u> failure_cases{{
      FailureCase::CreateBlankFrame,
      FailureCase::DuplicateDrawing,
  }};

  constexpr int kSize = 64;
  for (const FailureCase failure_case : failure_cases) {
    SCOPED_TRACE(case_name(failure_case));

    AnimationAPP::EngineInstance renderer;
    const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
    const std::string docs_base =
        std::filesystem::temp_directory_path().string();

    EngineInitParams params{};
    params.viewport_width = kSize;
    params.viewport_height = kSize;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    params.log_callback = nullptr;
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = kSize;
    settings.height = kSize;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    std::uint32_t raster_layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
        &raster_layer_id));
    ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                          AnimationAPP::FrameTime{0}));
    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));

    AnimationAPP::BrushSettings brush;
    brush.name = "Timeline Rollback Guard Brush";
    brush.type = AnimationAPP::BrushType::Standard;
    brush.blendMode = AnimationAPP::BlendMode::Normal;
    brush.size = AnimationAPP::ParameterSettings(
        18.0f, AnimationAPP::InputSource::Constant);
    brush.opacity = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    brush.flow = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    brush.hardness = AnimationAPP::ParameterSettings(
        1.0f, AnimationAPP::InputSource::Constant);
    brush.spacing = AnimationAPP::ParameterSettings(
        0.05f, AnimationAPP::InputSource::Constant);
    brush.rotationMode = AnimationAPP::RotationMode::Fixed;
    brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    renderer.setBrushSettings(brush);

    auto paint_segment = [&](float start_x, float end_x, float y) {
      auto pointer = engine_pointer_event_v2_defaults();
      pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
      pointer.coordinate_space = static_cast<std::uint16_t>(
          ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
      pointer.pressure = 1.0f;
      pointer.x = start_x;
      pointer.y = y;
      pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
      ASSERT_TRUE(renderer.handlePointer(pointer));

      pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
      pointer.x = end_x;
      ASSERT_TRUE(renderer.handlePointer(pointer));

      pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
      ASSERT_TRUE(renderer.handlePointer(pointer));
      ASSERT_EQ(renderer.renderFrame(),
                AnimationAPP::RenderFrameResult::kPublished);
    };

    const auto render_alpha_at = [&](int x, int y) {
      EXPECT_EQ(renderer.renderFrame(),
                AnimationAPP::RenderFrameResult::kPublished);
      std::vector<unsigned char> pixels(
          static_cast<std::size_t>(kSize * kSize * 4), 0u);
      renderer.readPixels(pixels.data(), 0);
      return pixels[static_cast<std::size_t>((y * kSize + x) * 4 + 3)];
    };

    struct TimelineSnapshot {
      EngineCompositionTimeline timeline =
          engine_composition_timeline_defaults_v1();
      std::vector<EngineRasterLayerTimeline> layers;
      std::vector<EngineExposureSpanSummary> exposures;
    };

    auto capture_timeline = [&]() {
      TimelineSnapshot snapshot;
      EXPECT_TRUE(renderer.getCompositionTimeline(
          1u, &snapshot.timeline, nullptr, 0u, nullptr, 0u, nullptr, 0u,
          nullptr, 0u, nullptr, 0u));
      snapshot.layers.assign(snapshot.timeline.raster_layer_count,
                             engine_raster_layer_timeline_defaults_v1());
      snapshot.exposures.assign(snapshot.timeline.exposure_count,
                                engine_exposure_span_summary_defaults_v1());
      EXPECT_TRUE(renderer.getCompositionTimeline(
          1u, &snapshot.timeline, snapshot.layers.data(),
          static_cast<std::uint32_t>(snapshot.layers.size()),
          snapshot.exposures.data(),
          static_cast<std::uint32_t>(snapshot.exposures.size()), nullptr, 0u,
          nullptr, 0u, nullptr, 0u));
      return snapshot;
    };

    auto expect_timeline_equal = [](const TimelineSnapshot &actual,
                                    const TimelineSnapshot &expected) {
      EXPECT_EQ(actual.timeline.active_layer_id,
                expected.timeline.active_layer_id);
      EXPECT_EQ(actual.timeline.active_frame, expected.timeline.active_frame);
      EXPECT_EQ(actual.timeline.raster_layer_count,
                expected.timeline.raster_layer_count);
      EXPECT_EQ(actual.timeline.exposure_count,
                expected.timeline.exposure_count);
      ASSERT_EQ(actual.layers.size(), expected.layers.size());
      for (std::size_t index = 0u; index < actual.layers.size(); ++index) {
        EXPECT_EQ(actual.layers[index].layer_id,
                  expected.layers[index].layer_id);
        EXPECT_EQ(actual.layers[index].exposure_start_index,
                  expected.layers[index].exposure_start_index);
        EXPECT_EQ(actual.layers[index].exposure_count,
                  expected.layers[index].exposure_count);
      }
      ASSERT_EQ(actual.exposures.size(), expected.exposures.size());
      for (std::size_t index = 0u; index < actual.exposures.size(); ++index) {
        EXPECT_EQ(actual.exposures[index].layer_id,
                  expected.exposures[index].layer_id);
        EXPECT_EQ(actual.exposures[index].start,
                  expected.exposures[index].start);
        EXPECT_EQ(actual.exposures[index].length,
                  expected.exposures[index].length);
        EXPECT_EQ(actual.exposures[index].drawing_id,
                  expected.exposures[index].drawing_id);
        EXPECT_EQ(actual.exposures[index].is_blank,
                  expected.exposures[index].is_blank);
      }
    };

    paint_segment(18.0f, 34.0f, 32.0f);

    switch (failure_case) {
    case FailureCase::CreateBlankFrame:
      break;
    case FailureCase::DuplicateDrawing:
      ASSERT_TRUE(renderer.insertHoldFrame(1u, raster_layer_id,
                                           AnimationAPP::FrameTime{1}));
      break;
    }

    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));
    const TimelineSnapshot before_timeline = capture_timeline();
    EXPECT_GT(render_alpha_at(26, 32), 180u);

    bool operation_result = false;
    {
      animationapp_test::ScopedCurrentContextReleased released;
      switch (failure_case) {
      case FailureCase::CreateBlankFrame:
        operation_result = renderer.createBlankFrame(
            1u, raster_layer_id, AnimationAPP::FrameTime{1});
        break;
      case FailureCase::DuplicateDrawing:
        operation_result = renderer.duplicateDrawing(
            1u, raster_layer_id, AnimationAPP::FrameTime{1});
        break;
      }
    }
    const bool should_fail_without_context =
        failure_case == FailureCase::DuplicateDrawing;
    EXPECT_EQ(operation_result, !should_fail_without_context);
    ASSERT_TRUE(GlTestFixture::sharedContext()->makeCurrent());

    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));
    const TimelineSnapshot after_failed_operation_timeline = capture_timeline();
    if (should_fail_without_context) {
      expect_timeline_equal(after_failed_operation_timeline, before_timeline);
    } else {
      EXPECT_EQ(after_failed_operation_timeline.timeline.exposure_count,
                before_timeline.timeline.exposure_count + 1u);
    }
    EXPECT_GT(render_alpha_at(26, 32), 180u);

    paint_segment(42.0f, 52.0f, 18.0f);
    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));
    EXPECT_GT(render_alpha_at(47, 18), 180u);
  }
}

TEST_F(WglOpenGLFixture, BrushColorMatchesSameOpaqueCompositionBackground) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 48;
  constexpr std::uint8_t kRed = 0x67u;
  constexpr std::uint8_t kGreen = 0x13u;
  constexpr std::uint8_t kBlue = 0x0Cu;
  const glm::vec4 color(static_cast<float>(kRed) / 255.0f,
                        static_cast<float>(kGreen) / 255.0f,
                        static_cast<float>(kBlue) / 255.0f, 1.0f);

  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {color.r, color.g, color.b, color.a};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings brush;
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      20.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.color = color;
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = static_cast<float>(kSize / 2);
  pointer.y = static_cast<float>(kSize / 2);
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  std::vector<unsigned char> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                    0u);
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  ASSERT_TRUE(renderer.readPixels(pixels.data(), 0));
  auto pixel_at = [&](int x, int y) -> const unsigned char * {
    return &pixels[static_cast<std::size_t>((y * kSize + x) * 4)];
  };

  const unsigned char *background = pixel_at(2, 2);
  const unsigned char *stroke = pixel_at(kSize / 2, kSize / 2);
  for (int i = 0; i < 3; ++i) {
    EXPECT_NEAR(static_cast<int>(stroke[i]), static_cast<int>(background[i]),
                2);
  }
  EXPECT_NEAR(static_cast<int>(background[0]), static_cast<int>(kRed), 5);
  EXPECT_NEAR(static_cast<int>(background[1]), static_cast<int>(kGreen), 5);
  EXPECT_NEAR(static_cast<int>(background[2]), static_cast<int>(kBlue), 5);
  EXPECT_EQ(background[3], 255u);
  EXPECT_EQ(stroke[3], 255u);
}

TEST_F(WglOpenGLFixture, RasterPayloadThumbnailAbiRejectsInvalidRequests) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;

  void *engine = engine_create(&params);
  ASSERT_NE(engine, nullptr);

  EngineRasterPayloadThumbnailRequest request =
      engine_raster_payload_thumbnail_request_defaults_v1();
  request.output_size = 32u;
  std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
  EngineRasterPayloadThumbnailResult result =
      engine_raster_payload_thumbnail_result_defaults_v1();

  EXPECT_EQ(engine_render_raster_payload_thumbnail_rgba8(
                engine, &request, pixels.data(), pixels.size(), &result),
            ENGINE_STATUS_INVALID_ARGUMENT);

  request.payload_id = 1u;
  request.output_size = 0u;
  EXPECT_EQ(engine_render_raster_payload_thumbnail_rgba8(
                engine, &request, pixels.data(), pixels.size(), &result),
            ENGINE_STATUS_INVALID_ARGUMENT);

  engine_destroy(engine);
}

TEST_F(WglOpenGLFixture, GlobalBrushSettingsPaintNewDrawingRuntime) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 32;

  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_NE(raster_layer_id, 0u);

  AnimationAPP::BrushSettings brush;
  brush.name = "Global Brush New Drawing";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{2}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{2}));

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = static_cast<float>(kSize / 2);
  pointer.y = static_cast<float>(kSize / 2);
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  AnimationAPP::PaintLayerRuntime *runtime =
      renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> pixels;
  ASSERT_TRUE(
      AnimationAPP::export_paint_layer_rgba8_for_test(*runtime, &pixels));
  const std::size_t index =
      static_cast<std::size_t>(((kSize / 2) * kSize + (kSize / 2)) * 4);
  EXPECT_GT(pixels[index + 0u], 180u);
  EXPECT_LT(pixels[index + 1u], 32u);
  EXPECT_LT(pixels[index + 2u], 32u);
  EXPECT_GT(pixels[index + 3u], 180u);
}

TEST_F(WglOpenGLFixture, OutputSpaceBrushInputRendersAtTopLeftDisplayY) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 64;
  constexpr int kPointerX = 20;
  constexpr int kPointerY = 12;
  constexpr int kMirroredY = kSize - 1 - kPointerY;

  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();

  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  EngineViewportCameraContext camera =
      engine_viewport_camera_context_defaults_v1();
  camera.viewport_width = kSize;
  camera.viewport_height = kSize;
  camera.composition_width = kSize;
  camera.composition_height = kSize;
  camera.device_pixel_ratio = 1.0f;
  ASSERT_TRUE(renderer.setViewportCameraContext(camera));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_NE(raster_layer_id, 0u);
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings brush;
  brush.name = "Output Space Y Regression Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      7.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = static_cast<float>(kPointerX) + 0.5f;
  pointer.y = static_cast<float>(kPointerY) + 0.5f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));

  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  std::vector<unsigned char> pixels(static_cast<std::size_t>(kSize * kSize * 4),
                                    0u);
  renderer.readPixels(pixels.data(), 0);

  auto pixel_at = [&](int x, int y) {
    return &pixels[static_cast<std::size_t>((y * kSize + x) * 4)];
  };
  const std::uint8_t *painted = pixel_at(kPointerX, kPointerY);
  EXPECT_GT(painted[0], 180u);
  EXPECT_LT(painted[1], 80u);
  EXPECT_LT(painted[2], 80u);
  EXPECT_EQ(painted[3], 255u);

  const std::uint8_t *mirrored = pixel_at(kPointerX, kMirroredY);
  EXPECT_GT(mirrored[1], 100u);
  EXPECT_GT(mirrored[2], 100u);
}

TEST_F(WglOpenGLFixture, ActivePaintUsesBoundedTileWorkspace) {
  constexpr int kSize = 512;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();
  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));

  AnimationAPP::BrushSettings brush;
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      16.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{2}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{2}));

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.x = 24.0f;
  pointer.y = 24.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  AnimationAPP::PaintLayerRuntime *runtime =
      renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  EXPECT_TRUE(runtime->usesBoundedWorkspace());
  EXPECT_EQ(runtime->getLayerWidth(), kSize);
  EXPECT_EQ(runtime->getLayerHeight(), kSize);
  EXPECT_LE(runtime->getWorkspaceWidth(), AnimationAPP::kRasterTileSize);
  EXPECT_LE(runtime->getWorkspaceHeight(), AnimationAPP::kRasterTileSize);
  EXPECT_EQ(runtime->getWorkspaceRect(), (AnimationAPP::RasterIntRect{}));
}

TEST_F(WglOpenGLFixture, BoundedSmudgeSamplesAcrossTileBoundary) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 512;
  constexpr int kHeight = 128;
  AnimationAPP::TiledRasterRuntime canonical;
  ASSERT_TRUE(canonical.initialize(kWidth, kHeight));

  std::vector<std::uint8_t> pixels(
      static_cast<std::size_t>(kWidth * kHeight * 4), 0u);
  for (int y = 48; y < 80; ++y) {
    for (int x = 232; x < 256; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * kWidth + x) * 4);
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_rgba8_for_test(
      canonical, pixels.data(), kWidth, kHeight,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::PaintLayerRuntime canvas;
  ASSERT_TRUE(canvas.initializeLayerWorkspace(kWidth, kHeight));
  canvas.setCanonicalRuntime(&canonical);

  AnimationAPP::BrushSettings smudge;
  smudge.name = "Tile Boundary Smudge";
  smudge.type = AnimationAPP::BrushType::Smudge;
  smudge.blendMode = AnimationAPP::BlendMode::Normal;
  smudge.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  smudge.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
  smudge.color = glm::vec4(0.0f);
  smudge.smudge.mode = AnimationAPP::SmudgeMode::Smear;
  smudge.smudge.pickup = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.length = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.radius = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas.applyBrushSettings(smudge), 0);

  canvas.beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(248.0f, 64.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas.continueStroke(AnimationAPP::StrokePoint(glm::vec2(280.0f, 64.0f),
                                                  1.0f, glm::vec2(0.0f), 0.0f,
                                                  0.0f, 0u, 0.016),
                        0.016f);
  const AnimationAPP::PaintLayerUpdateResult result = canvas.update();
  EXPECT_TRUE(result.painted);
  canvas.endStroke();

  EXPECT_TRUE(canvas.usesBoundedWorkspace());
  EXPECT_LE(canvas.getWorkspaceWidth(), AnimationAPP::kRasterTileSize * 2);

  std::vector<std::uint8_t> output;
  ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_rgba8_for_test(
      canonical, &output));
  const auto pixel_at = [&](int x, int y) -> const std::uint8_t * {
    return output.data() + static_cast<std::size_t>((y * kWidth + x) * 4);
  };
  const std::uint8_t *dragged = pixel_at(264, 64);
  EXPECT_GT(dragged[3], 8u);
  EXPECT_GT(dragged[0], dragged[1] + 24u);
  EXPECT_GT(dragged[0], dragged[2] + 24u);
}

TEST_F(WglOpenGLFixture, BoundedLiquifySamplesAcrossTileBoundary) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 512;
  constexpr int kHeight = 128;
  AnimationAPP::TiledRasterRuntime canonical;
  ASSERT_TRUE(canonical.initialize(kWidth, kHeight));

  std::vector<std::uint8_t> pixels(
      static_cast<std::size_t>(kWidth * kHeight * 4), 0u);
  for (int y = 48; y < 80; ++y) {
    for (int x = 232; x < 256; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * kWidth + x) * 4);
      pixels[index + 0u] = 255u;
      pixels[index + 3u] = 255u;
    }
  }
  ASSERT_TRUE(AnimationAPP::import_tiled_raster_runtime_rgba8_for_test(
      canonical, pixels.data(), kWidth, kHeight,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::PaintLayerRuntime canvas;
  ASSERT_TRUE(canvas.initializeLayerWorkspace(kWidth, kHeight));
  canvas.setCanonicalRuntime(&canonical);

  AnimationAPP::BrushSettings liquify;
  liquify.name = "Tile Boundary Liquify";
  liquify.type = AnimationAPP::BrushType::Liquify;
  liquify.blendMode = AnimationAPP::BlendMode::Normal;
  liquify.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  liquify.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  liquify.rotationMode = AnimationAPP::RotationMode::Fixed;
  liquify.color = glm::vec4(0.0f);
  liquify.liquify.mode = AnimationAPP::LiquifyMode::Push;
  liquify.liquify.strength = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  liquify.liquify.radius = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas.applyBrushSettings(liquify), 0);

  canvas.beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(248.0f, 64.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas.continueStroke(AnimationAPP::StrokePoint(glm::vec2(280.0f, 64.0f),
                                                  1.0f, glm::vec2(0.0f), 0.0f,
                                                  0.0f, 0u, 0.016),
                        0.016f);
  const AnimationAPP::PaintLayerUpdateResult result = canvas.update();
  EXPECT_TRUE(result.painted);
  canvas.endStroke();

  EXPECT_TRUE(canvas.usesBoundedWorkspace());
  EXPECT_LE(canvas.getWorkspaceWidth(), AnimationAPP::kRasterTileSize * 2);

  std::vector<std::uint8_t> output;
  ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_rgba8_for_test(
      canonical, &output));
  const auto pixel_at = [&](int x, int y) -> const std::uint8_t * {
    return output.data() + static_cast<std::size_t>((y * kWidth + x) * 4);
  };
  const std::uint8_t *dragged = pixel_at(264, 64);
  EXPECT_GT(dragged[3], 8u);
  EXPECT_GT(dragged[0], dragged[1] + 24u);
  EXPECT_GT(dragged[0], dragged[2] + 24u);
}

TEST_F(WglOpenGLFixture, SmudgeHqAndDullCarryColorAcrossEdgeInTiledRuntime) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 256;
  constexpr int kHeight = 128;

  auto render_mode = [&](AnimationAPP::SmudgeMode mode, bool tiled) {
    std::srand(1337u);

    AnimationAPP::TiledRasterRuntime canonical;

    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(kWidth * kHeight * 4), 0u);
    for (int y = 0; y < kHeight; ++y) {
      for (int x = 0; x < kWidth; ++x) {
        const std::size_t index =
            static_cast<std::size_t>((y * kWidth + x) * 4);
        if (x < 128) {
          pixels[index + 0u] = 255u;
        } else {
          pixels[index + 1u] = 255u;
        }
        pixels[index + 3u] = 255u;
      }
    }

    AnimationAPP::PaintLayerRuntime canvas;
    if (tiled) {
      EXPECT_TRUE(canonical.initialize(kWidth, kHeight));
      EXPECT_TRUE(AnimationAPP::import_tiled_raster_runtime_rgba8_for_test(
          canonical, pixels.data(), kWidth, kHeight,
          /*pixels_top_to_bottom=*/true));
      EXPECT_TRUE(canvas.initializeLayerWorkspace(kWidth, kHeight));
      canvas.setCanonicalRuntime(&canonical);
    } else {
      EXPECT_TRUE(canvas.initialize(kWidth, kHeight));
      EXPECT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
          canvas, pixels.data(), kWidth, kHeight,
          /*pixels_top_to_bottom=*/true));
    }

    AnimationAPP::BrushSettings smudge;
    smudge.name = "Carry Regression Smudge";
    smudge.type = AnimationAPP::BrushType::Smudge;
    smudge.blendMode = AnimationAPP::BlendMode::Normal;
    smudge.size = AnimationAPP::ParameterSettings(
        42.0f, AnimationAPP::InputSource::Constant);
    smudge.opacity = AnimationAPP::ParameterSettings(
        0.85f, AnimationAPP::InputSource::Constant);
    smudge.flow = AnimationAPP::ParameterSettings(
        0.95f, AnimationAPP::InputSource::Constant);
    smudge.hardness = AnimationAPP::ParameterSettings(
        0.35f, AnimationAPP::InputSource::Constant);
    smudge.spacing = AnimationAPP::ParameterSettings(
        0.025f, AnimationAPP::InputSource::Constant);
    smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
    smudge.color = glm::vec4(0.0f);
    smudge.smudge.mode = mode;
    smudge.smudge.pickup = AnimationAPP::ParameterSettings(
        0.82f, AnimationAPP::InputSource::Constant);
    smudge.smudge.length = AnimationAPP::ParameterSettings(
        0.45f, AnimationAPP::InputSource::Constant);
    smudge.smudge.radius = AnimationAPP::ParameterSettings(
        0.5f, AnimationAPP::InputSource::Constant);
    smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
        0.0f, AnimationAPP::InputSource::Constant);
    EXPECT_EQ(canvas.applyBrushSettings(smudge), 0);

    canvas.beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(96.0f, 64.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
    for (int i = 1; i <= 12; ++i) {
      const float t = static_cast<float>(i) / 12.0f;
      const glm::vec2 pos(glm::mix(96.0f, 176.0f, t),
                          64.0f + std::sin(t * 3.14159265f) * 10.0f);
      canvas.continueStroke(
          AnimationAPP::StrokePoint(pos, 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u,
                                    static_cast<double>(i) * 0.016),
          0.016f);
    }
    (void)canvas.update();
    canvas.endStroke();

    std::vector<std::uint8_t> output;
    if (tiled) {
      EXPECT_TRUE(AnimationAPP::export_tiled_raster_runtime_rgba8_for_test(
          canonical, &output));
    } else {
      EXPECT_TRUE(
          AnimationAPP::export_paint_layer_rgba8_for_test(canvas, &output));
    }
    const auto pixel_at = [&](int x, int y) -> std::array<std::uint8_t, 4> {
      const std::size_t index = static_cast<std::size_t>((y * kWidth + x) * 4);
      return {
          output[index + 0u],
          output[index + 1u],
          output[index + 2u],
          output[index + 3u],
      };
    };
    std::array<std::uint8_t, 4> strongest = pixel_at(156, 68);
    for (int y = 48; y <= 84; ++y) {
      for (int x = 132; x <= 176; ++x) {
        const std::array<std::uint8_t, 4> candidate = pixel_at(x, y);
        if (candidate[0] > strongest[0]) {
          strongest = candidate;
        }
      }
    }
    return strongest;
  };

  const std::array<std::uint8_t, 4> hq =
      render_mode(AnimationAPP::SmudgeMode::KritaSmear, true);
  const std::array<std::uint8_t, 4> dull =
      render_mode(AnimationAPP::SmudgeMode::KritaDull, true);

  EXPECT_GT(hq[0], 40u) << "Smear HQ/KritaSmear should visibly carry red into "
                           "the green side, got rgba=("
                        << static_cast<int>(hq[0]) << ", "
                        << static_cast<int>(hq[1]) << ", "
                        << static_cast<int>(hq[2]) << ", "
                        << static_cast<int>(hq[3]) << ")";
  EXPECT_EQ(dull[3], 255u) << "Dull should produce an opaque sample in the "
                              "stroked region, got rgba=("
                           << static_cast<int>(dull[0]) << ", "
                           << static_cast<int>(dull[1]) << ", "
                           << static_cast<int>(dull[2]) << ", "
                           << static_cast<int>(dull[3]) << ")";
}

TEST_F(WglOpenGLFixture,
       BoundedSmudgeDoesNotBakeUniformUnderlayIntoActiveTiles) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kWidth = 512;
  constexpr int kHeight = 128;
  AnimationAPP::TiledRasterRuntime canonical;
  ASSERT_TRUE(canonical.initialize(kWidth, kHeight));

  AnimationAPP::Framebuffer underlay;
  ASSERT_TRUE(underlay.create("bounded_smudge_uniform_underlay", kWidth,
                              kHeight, false, GL_RGBA16F, GL_RGBA, GL_FLOAT,
                              GL_NEAREST, GL_CLAMP_TO_EDGE));
  AnimationAPP::GlHelpers::clearFramebuffer(underlay, 0.0f, 1.0f, 0.0f, 1.0f);

  AnimationAPP::PaintLayerRuntime canvas;
  ASSERT_TRUE(canvas.initializeLayerWorkspace(kWidth, kHeight));
  canvas.setCanonicalRuntime(&canonical);
  canvas.setCanvasSampleUnderlay(&underlay);

  AnimationAPP::BrushSettings smudge;
  smudge.name = "Uniform Underlay Smudge";
  smudge.type = AnimationAPP::BrushType::Smudge;
  smudge.blendMode = AnimationAPP::BlendMode::Normal;
  smudge.size = AnimationAPP::ParameterSettings(
      32.0f, AnimationAPP::InputSource::Constant);
  smudge.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  smudge.rotationMode = AnimationAPP::RotationMode::Fixed;
  smudge.color = glm::vec4(0.0f);
  smudge.smudge.mode = AnimationAPP::SmudgeMode::Smear;
  smudge.smudge.pickup = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.length = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  smudge.smudge.radius = AnimationAPP::ParameterSettings(
      0.75f, AnimationAPP::InputSource::Constant);
  smudge.smudge.colorBlend = AnimationAPP::ParameterSettings(
      0.0f, AnimationAPP::InputSource::Constant);
  ASSERT_EQ(canvas.applyBrushSettings(smudge), 0);

  canvas.beginStroke(AnimationAPP::StrokePoint(
      glm::vec2(248.0f, 64.0f), 1.0f, glm::vec2(0.0f), 0.0f, 0.0f, 0u, 0.0));
  canvas.continueStroke(AnimationAPP::StrokePoint(glm::vec2(280.0f, 64.0f),
                                                  1.0f, glm::vec2(0.0f), 0.0f,
                                                  0.0f, 0u, 0.016),
                        0.016f);
  canvas.update();
  canvas.endStroke();

  std::vector<std::uint8_t> output;
  ASSERT_TRUE(AnimationAPP::export_tiled_raster_runtime_rgba8_for_test(
      canonical, &output));
  for (std::size_t i = 3u; i < output.size(); i += 4u) {
    ASSERT_LT(output[i], 8u) << "uniform underlay source should not be baked "
                                "into active raster tiles";
  }
}

TEST_F(WglOpenGLFixture, BrushStrokeUndoRedoRestoresTiledPixels) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 512;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();
  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{2}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{2}));

  AnimationAPP::BrushSettings brush;
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      24.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  AnimationAPP::debugPaintLayerGpuReadbackCountReset();

  auto paint_stroke = [&](float start_x, float end_x, float y) {
    auto pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.pressure = 1.0f;
    pointer.y = y;
    pointer.x = start_x;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    EXPECT_TRUE(renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = end_x;
    EXPECT_TRUE(renderer.handlePointer(pointer));
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    EXPECT_TRUE(renderer.handlePointer(pointer));
  };

  paint_stroke(244.0f, 268.0f, 128.0f);

  std::vector<std::uint8_t> snapshot;
  ASSERT_TRUE(renderer.consumeBrushStrokeUndoSnapshot(&snapshot));
  ASSERT_EQ(snapshot.size(), AnimationAPP::kUndoTokenWithKindSize);
  std::uint32_t raw_kind = 0u;
  std::uint64_t token_id = 0u;
  std::uint64_t token_generation = 0u;
  ASSERT_TRUE(AnimationAPP::decode_undo_token_with_kind(
      snapshot, kUndoEntryTokenMagicForTest, kUndoEntryTokenVersionForTest,
      &raw_kind, &token_id, &token_generation));
  EXPECT_EQ(static_cast<AnimationAPP::NativeUndoEntryKind>(raw_kind),
            AnimationAPP::NativeUndoEntryKind::BrushStroke);
  EXPECT_NE(token_id, 0u);
  EXPECT_NE(token_generation, 0u);
  EXPECT_EQ(AnimationAPP::debugPaintLayerGpuReadbackCount(), 0u);
  std::vector<std::uint8_t> consumed_again;
  ASSERT_TRUE(renderer.consumeBrushStrokeUndoSnapshot(&consumed_again));
  EXPECT_TRUE(consumed_again.empty());

  AnimationAPP::PaintLayerRuntime *runtime =
      renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> painted_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(*runtime,
                                                              &painted_pixels));
  auto alpha_at = [=](const std::vector<std::uint8_t> &pixels, int x, int y) {
    return pixels[static_cast<std::size_t>((y * kSize + x) * 4 + 3)];
  };
  EXPECT_GT(alpha_at(painted_pixels, 252, 128), 180u);
  EXPECT_GT(alpha_at(painted_pixels, 260, 128), 180u);

  paint_stroke(56.0f, 80.0f, 64.0f);
  std::vector<std::uint8_t> second_snapshot;
  ASSERT_TRUE(renderer.consumeBrushStrokeUndoSnapshot(&second_snapshot));
  ASSERT_EQ(second_snapshot.size(), AnimationAPP::kUndoTokenWithKindSize);
  std::uint32_t second_raw_kind = 0u;
  std::uint64_t second_token_id = 0u;
  std::uint64_t second_token_generation = 0u;
  ASSERT_TRUE(AnimationAPP::decode_undo_token_with_kind(
      second_snapshot, kUndoEntryTokenMagicForTest,
      kUndoEntryTokenVersionForTest, &second_raw_kind, &second_token_id,
      &second_token_generation));
  EXPECT_EQ(static_cast<AnimationAPP::NativeUndoEntryKind>(second_raw_kind),
            AnimationAPP::NativeUndoEntryKind::BrushStroke);
  EXPECT_NE(second_token_id, token_id);
  EXPECT_NE(second_token_generation, token_generation);

  runtime = renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> twice_painted_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(
      *runtime, &twice_painted_pixels));
  EXPECT_GT(alpha_at(twice_painted_pixels, 64, 64), 180u);

  ASSERT_TRUE(renderer.undoBrushStroke(second_snapshot));
  runtime = renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> second_undone_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(
      *runtime, &second_undone_pixels));
  EXPECT_GT(alpha_at(second_undone_pixels, 252, 128), 180u);
  EXPECT_GT(alpha_at(second_undone_pixels, 260, 128), 180u);
  EXPECT_LT(alpha_at(second_undone_pixels, 64, 64), 8u);

  ASSERT_TRUE(renderer.undoBrushStroke(snapshot));
  runtime = renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> both_undone_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(*runtime,
                                                              &both_undone_pixels));
  EXPECT_LT(alpha_at(both_undone_pixels, 252, 128), 8u);
  EXPECT_LT(alpha_at(both_undone_pixels, 260, 128), 8u);
  EXPECT_LT(alpha_at(both_undone_pixels, 64, 64), 8u);

  ASSERT_TRUE(renderer.redoBrushStroke(snapshot));
  runtime = renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> first_redone_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(*runtime,
                                                              &first_redone_pixels));
  EXPECT_EQ(first_redone_pixels, painted_pixels);

  ASSERT_TRUE(renderer.redoBrushStroke(second_snapshot));
  runtime = renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  std::vector<std::uint8_t> both_redone_pixels;
  ASSERT_TRUE(AnimationAPP::export_paint_layer_rgba8_for_test(
      *runtime, &both_redone_pixels));
  EXPECT_EQ(both_redone_pixels, twice_painted_pixels);

  ASSERT_TRUE(renderer.releaseBrushStrokeUndoSnapshot(snapshot));
  EXPECT_FALSE(renderer.undoBrushStroke(snapshot));
  ASSERT_TRUE(renderer.releaseBrushStrokeUndoSnapshot(second_snapshot));
  EXPECT_FALSE(renderer.undoBrushStroke(second_snapshot));
}

TEST_F(WglOpenGLFixture,
       LiveStrokeRerendersWithoutManualCacheInvalidationWhileAirbrushIsActive) {
  if (!supportsShaders() || !supportsFramebuffers()) {
    GTEST_SKIP() << "Required GL APIs unavailable";
  }

  constexpr int kSize = 128;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();
  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{0}));

  AnimationAPP::BrushSettings brush;
  brush.name = "Live Stroke Cache Guard Brush";
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      20.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      0.15f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.rotationMode = AnimationAPP::RotationMode::Fixed;
  brush.airbrush.enabled = true;
  brush.airbrush.ignoreSpacing = true;
  brush.airbrush.rate = 24.0f;
  brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
  renderer.setBrushSettings(brush);
  const std::uint64_t bypasses_before_stroke =
      renderer.renderer().frameCacheStats().live_edit_bypasses;

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.y = 64.0f;
  pointer.x = 48.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));

  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  EXPECT_TRUE(renderer.needsContinuousRendering());
  EXPECT_EQ(
      renderer.renderer().frameCacheStats().live_edit_bypasses,
      bypasses_before_stroke + 1u);
  EXPECT_EQ(renderer.renderer().frameCacheStats().stores, 0u);

  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
  EXPECT_TRUE(renderer.needsContinuousRendering());
  EXPECT_EQ(
      renderer.renderer().frameCacheStats().live_edit_bypasses,
      bypasses_before_stroke + 2u);
  EXPECT_EQ(renderer.renderer().frameCacheStats().stores, 0u);

  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
}

TEST_F(WglOpenGLFixture, BoundedPaintWorkspaceDoesNotGrowAcrossWholeStroke) {
  constexpr int kSize = 1024;
  AnimationAPP::EngineInstance renderer;
  const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
  const std::string docs_base = std::filesystem::temp_directory_path().string();
  EngineInitParams params{};
  params.viewport_width = kSize;
  params.viewport_height = kSize;
  params.assets_path = assets_base.c_str();
  params.docs_path = docs_base.c_str();
  params.log_callback = nullptr;
  ASSERT_TRUE(renderer.initEngine(&params));

  AnimationAPP::CompositionCreateParams settings{};
  settings.width = kSize;
  settings.height = kSize;
  settings.fps_num = 24u;
  settings.fps_den = 1u;
  settings.duration_frames = 24u;
  settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
  ASSERT_TRUE(renderer.createProject(settings));

  std::uint32_t raster_layer_id = 0u;
  ASSERT_TRUE(renderer.createRasterLayer(
      1u, AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u,
      &raster_layer_id));
  ASSERT_TRUE(renderer.createBlankFrame(1u, raster_layer_id,
                                        AnimationAPP::FrameTime{2}));
  ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{2}));

  AnimationAPP::BrushSettings brush;
  brush.type = AnimationAPP::BrushType::Standard;
  brush.blendMode = AnimationAPP::BlendMode::Normal;
  brush.size = AnimationAPP::ParameterSettings(
      18.0f, AnimationAPP::InputSource::Constant);
  brush.opacity = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.flow = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.hardness = AnimationAPP::ParameterSettings(
      1.0f, AnimationAPP::InputSource::Constant);
  brush.spacing = AnimationAPP::ParameterSettings(
      0.05f, AnimationAPP::InputSource::Constant);
  brush.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
  ASSERT_EQ(renderer.applyBrushSettings(brush), 0);

  auto pointer = engine_pointer_event_v2_defaults();
  pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
  pointer.coordinate_space =
      static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
  pointer.pressure = 1.0f;
  pointer.y = 128.0f;
  pointer.x = 24.0f;
  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  pointer.x = 280.0f;
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  pointer.x = 536.0f;
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  pointer.x = 792.0f;
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);

  AnimationAPP::PaintLayerRuntime *runtime =
      renderer.getActivePaintLayerRuntime();
  ASSERT_NE(runtime, nullptr);
  EXPECT_TRUE(runtime->usesBoundedWorkspace());
  EXPECT_LE(runtime->getWorkspaceWidth(), AnimationAPP::kRasterTileSize * 2);

  pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
  ASSERT_TRUE(renderer.handlePointer(pointer));
  ASSERT_EQ(renderer.renderFrame(),
            AnimationAPP::RenderFrameResult::kPublished);
}

TEST_F(WglOpenGLFixture, LayerEffectColorMultiplyVisibleInComposedOutput) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = 4u;
  composition->height = 4u;
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = 4u;
  raster.height = 4u;
  raster.exposures.push_back({0, 1, 1u});

  std::vector<std::uint8_t> red_pixels(4u * 4u * 4u, 0u);
  for (std::size_t i = 0; i < red_pixels.size(); i += 4u) {
    red_pixels[i + 0u] = 255u;
    red_pixels[i + 3u] = 255u;
  }

  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(4, 4));
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, red_pixels.data(), 4, 4, /*pixels_top_to_bottom=*/true));

  AnimationAPP::RasterLayerRuntimeState runtime;
  runtime.width = 4u;
  runtime.height = 4u;
  runtime.paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime));
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      composition->id, layer->id, raster.exposures.front().drawing_id, 0u});

  AnimationAPP::Effect effect =
      make_color_multiply_effect(0.5f, 1.0f, 1.0f, 1.0f);
  layer->effect_stack.add(effect);

  AnimationAPP::EffectPackageIndex effect_package_index =
      animationapp_test::make_effect_package_index();
  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::EffectExecutor effect_executor;
  ASSERT_TRUE(effect_executor.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(
      &composite_pass,
      &effect_executor,
      &effect_package_index);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;
  ASSERT_TRUE(composition_renderer.renderComposition(
      document, composition->id, AnimationAPP::FrameTime{0}, lookup));

  const AnimationAPP::Framebuffer *output =
      composition_renderer.currentOutput();
  ASSERT_NE(output, nullptr);
  const std::vector<unsigned char> pixel =
      readTexturePixel(output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(pixel[0], 128, 4);
  EXPECT_LT(pixel[1], 8u);
  EXPECT_LT(pixel[2], 8u);
}

TEST_F(WglOpenGLFixture, MeshEffectWarpsInputSampling) {
  animationapp_test::ScopedSourceAssetsPath assets_scope;
  AnimationAPP::EffectPackageIndex effect_package_index =
      animationapp_test::make_effect_package_index();
  const AnimationAPP::EffectPackage* mesh_package =
      effect_package_index.find_by_id("app.effects.mesh_warp");
  ASSERT_NE(mesh_package, nullptr);
  ASSERT_EQ(mesh_package->implementation.operations.size(), 1u);

  AnimationAPP::Framebuffer input;
  ASSERT_TRUE(input.create(
      "mesh_warp_input",
      AnimationAPP::make_output_rgba8_desc(9, 9)));
  std::vector<std::uint8_t> input_pixels(9u * 9u * 4u, 0u);
  for (std::uint32_t y = 0u; y < 9u; ++y) {
    for (std::uint32_t x = 0u; x < 9u; ++x) {
      const std::size_t pixel_index = ((y * 9u) + x) * 4u;
      input_pixels[pixel_index + 0u] = static_cast<std::uint8_t>(x * 24u);
      input_pixels[pixel_index + 1u] = static_cast<std::uint8_t>(y * 24u);
      input_pixels[pixel_index + 3u] = 255u;
    }
  }
  uploadFramebufferTopToBottomRgba8(&input, input_pixels);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create(
      "mesh_warp_output",
      AnimationAPP::make_output_rgba8_desc(9, 9)));

  AnimationAPP::EffectExecutor executor;
  ASSERT_TRUE(executor.initialize());
  AnimationAPP::EffectPackageRuntime runtime;
  ASSERT_TRUE(executor.prepareRuntime(*mesh_package, &runtime));

  AnimationAPP::Effect effect = make_mesh_warp_effect();
  AnimationAPP::EffectExecutionRequest request;
  request.package = mesh_package;
  request.effect = &effect;
  request.operation = &mesh_package->implementation.operations.front();
  request.runtime = &runtime;
  request.images.input = &input;
  request.output = &output;
  ASSERT_TRUE(executor.execute(request));

  const std::vector<unsigned char> input_readback =
      input.getColorTexture()->read(0, 0, 9, 9);
  const std::vector<unsigned char> output_readback =
      output.getColorTexture()->read(0, 0, 9, 9);
  ASSERT_EQ(input_readback.size(), output_readback.size());
  EXPECT_NE(output_readback, input_readback);

  bool has_nonzero_rgb = false;
  for (std::size_t index = 0u; index + 3u < output_readback.size(); index += 4u) {
    if (output_readback[index + 0u] > 0u ||
        output_readback[index + 1u] > 0u ||
        output_readback[index + 2u] > 0u) {
      has_nonzero_rgb = true;
      break;
    }
  }
  EXPECT_TRUE(has_nonzero_rgb);
}

TEST_F(WglOpenGLFixture, CopyOperationCanBlendWithoutUserShaderProgram) {
  AnimationAPP::Framebuffer input;
  ASSERT_TRUE(input.create(
      "copy_op_input",
      AnimationAPP::make_output_rgba8_desc(4, 4)));
  std::vector<std::uint8_t> input_pixels(4u * 4u * 4u, 0u);
  for (std::size_t index = 0u; index < input_pixels.size(); index += 4u) {
    input_pixels[index + 0u] = 255u;
    input_pixels[index + 3u] = 128u;
  }
  uploadFramebufferTopToBottomRgba8(&input, input_pixels);

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create(
      "copy_op_output",
      AnimationAPP::make_output_rgba8_desc(4, 4)));
  std::vector<std::uint8_t> output_pixels(4u * 4u * 4u, 0u);
  for (std::size_t index = 0u; index < output_pixels.size(); index += 4u) {
    output_pixels[index + 1u] = 255u;
    output_pixels[index + 3u] = 255u;
  }
  uploadFramebufferTopToBottomRgba8(&output, output_pixels);

  AnimationAPP::EffectPackage package;
  package.id = "app.effects.copy_test";
  package.version = "1.0.0";
  AnimationAPP::EffectOperation operation;
  operation.id = "copy";
  operation.op = "copy";
  operation.samples.emplace("source", "input");
  operation.blend = "alphaOver";
  operation.output = "output";
  package.implementation.operations.push_back(operation);

  AnimationAPP::Effect effect;
  effect.effect_id = package.id;
  effect.version = package.version;
  effect.package_hash = package.last_known_package_hash;
  AnimationAPP::EffectExecutor executor;
  ASSERT_TRUE(executor.initialize());
  AnimationAPP::EffectPackageRuntime runtime;
  ASSERT_TRUE(executor.prepareRuntime(package, &runtime));

  AnimationAPP::EffectExecutionRequest request;
  request.package = &package;
  request.effect = &effect;
  request.operation = &package.implementation.operations.front();
  request.runtime = &runtime;
  request.images.input = &input;
  request.output = &output;
  ASSERT_TRUE(executor.execute(request));

  const std::vector<unsigned char> pixel =
      readTexturePixel(output.getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(pixel[0], 128, 8);
  EXPECT_NEAR(pixel[1], 127, 8);
  EXPECT_LT(pixel[2], 8u);
  EXPECT_EQ(pixel[3], 255u);
}

TEST_F(WglOpenGLFixture, EffectContextTransformMatricesAvailableInShader) {
  const std::filesystem::path package_root =
      uniquePath("effect_transform_probe", "");
  const std::filesystem::path fragment_path =
      package_root / "shaders" / "main.frag";
  writeTextFile(
      fragment_path,
      "#include <app/common.glsl>\n"
      "void app_main() {\n"
      "    app_outColor = vec4(\n"
      "        (app_layerToComposition[2][0] + 16.0) / 32.0,\n"
      "        (app_compositionToLayer[2][1] + 16.0) / 32.0,\n"
      "        (app_layerToSource[2][0] + 16.0) / 32.0,\n"
      "        (app_sourceToLayer[2][1] + 16.0) / 32.0);\n"
      "}\n");

  AnimationAPP::EffectPackage package;
  package.id = "app.effects.transform_probe";
  package.version = "1.0.0";
  package.package_root = package_root;
  package.last_known_package_hash = "transform_probe_hash";
  package.programs.emplace(
      "main",
      AnimationAPP::EffectProgram{
          std::nullopt,
          std::filesystem::path("shaders/main.frag"),
      });
  AnimationAPP::EffectOperation operation;
  operation.id = "probe";
  operation.op = "draw";
  operation.program = "main";
  operation.output = "output";
  package.implementation.operations.push_back(operation);

  AnimationAPP::Effect effect;
  effect.effect_id = package.id;
  effect.version = package.version;
  effect.package_hash = package.last_known_package_hash;

  AnimationAPP::Framebuffer output;
  ASSERT_TRUE(output.create(
      "transform_probe_output",
      AnimationAPP::make_output_rgba8_desc(2, 2)));

  AnimationAPP::LayerRenderTransform render_transform;
  render_transform.local_to_composition = glm::mat3(1.0f);
  render_transform.local_to_composition[2][0] = 3.0f;
  render_transform.local_to_composition[2][1] = 5.0f;
  render_transform.composition_to_local = glm::mat3(1.0f);
  render_transform.composition_to_local[2][0] = -3.0f;
  render_transform.composition_to_local[2][1] = -5.0f;
  render_transform.source_geometry.full_local_rect = {0, 0, 8, 8};
  render_transform.source_geometry.visible_local_rect = {0, 0, 8, 8};
  render_transform.source_geometry.sample_local_rect = {2, 1, 6, 7};
  render_transform.source_geometry.clip_local_rect = {0, 0, 0, 0};
  render_transform.source_geometry.texture_width = 6u;
  render_transform.source_geometry.texture_height = 7u;

  AnimationAPP::EffectExecutor executor;
  ASSERT_TRUE(executor.initialize());
  AnimationAPP::EffectPackageRuntime runtime;
  ASSERT_TRUE(executor.prepareRuntime(package, &runtime));

  AnimationAPP::EffectExecutionRequest request;
  request.package = &package;
  request.effect = &effect;
  request.operation = &package.implementation.operations.front();
  request.runtime = &runtime;
  request.output = &output;
  request.render_transform = &render_transform;
  request.composition_width = 64u;
  request.composition_height = 32u;
  ASSERT_TRUE(executor.execute(request));

  const std::vector<unsigned char> pixel =
      readTexturePixel(output.getColorTexture()->getID(), 0, 0);
  ASSERT_EQ(pixel.size(), 4u);
  EXPECT_NEAR(pixel[0], 151, 2);
  EXPECT_NEAR(pixel[1], 88, 2);
  EXPECT_NEAR(pixel[2], 112, 2);
  EXPECT_NEAR(pixel[3], 135, 2);

  std::error_code remove_ec;
  std::filesystem::remove_all(package_root, remove_ec);
}

TEST_F(WglOpenGLFixture, EffectEditInvalidatesFrameCacheRenderKey) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = 4u;
  composition->height = 4u;
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = 4u;
  raster.height = 4u;
  raster.exposures.push_back({0, 1, 1u});

  std::vector<std::uint8_t> white_pixels(4u * 4u * 4u, 255u);
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(4, 4));
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, white_pixels.data(), 4, 4, /*pixels_top_to_bottom=*/true));

  AnimationAPP::RasterLayerRuntimeState runtime;
  runtime.width = 4u;
  runtime.height = 4u;
  runtime.paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime));
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      composition->id, layer->id, raster.exposures.front().drawing_id, 0u});

  AnimationAPP::Effect effect =
      make_color_multiply_effect(1.0f, 1.0f, 1.0f, 1.0f);
  const std::size_t effect_index = layer->effect_stack.add(effect);

  AnimationAPP::EffectPackageIndex effect_package_index =
      animationapp_test::make_effect_package_index();
  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::EffectExecutor effect_executor;
  ASSERT_TRUE(effect_executor.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(
      &composite_pass,
      &effect_executor,
      &effect_package_index);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(3u, 4u)));

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;
  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = composition->id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> before_pixel =
      readTexturePixel(first_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(before_pixel.size(), 4u);

  ASSERT_TRUE(layer->effect_stack.set_params(
      effect_index,
      {
          {"multiplyR", 0.25f},
          {"multiplyG", 0.25f},
          {"multiplyB", 0.25f},
          {"multiplyA", 1.0f},
      }));
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> after_pixel =
      readTexturePixel(second_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(after_pixel.size(), 4u);

  EXPECT_LT(after_pixel[0], before_pixel[0]);
  EXPECT_LT(after_pixel[1], before_pixel[1]);
  EXPECT_LT(after_pixel[2], before_pixel[2]);
}

TEST_F(WglOpenGLFixture,
       TwoEffectChainSecondEffectChangeMissesCacheAndStableRerenderHits) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = 4u;
  composition->height = 4u;
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = 4u;
  raster.height = 4u;
  raster.exposures.push_back({0, 1, 1u});

  std::vector<std::uint8_t> white_pixels(4u * 4u * 4u, 255u);
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(4, 4));
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, white_pixels.data(), 4, 4, /*pixels_top_to_bottom=*/true));

  AnimationAPP::RasterLayerRuntimeState runtime;
  runtime.width = 4u;
  runtime.height = 4u;
  runtime.paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime));
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      composition->id, layer->id, raster.exposures.front().drawing_id, 0u});

  AnimationAPP::Effect effect_one =
      make_color_multiply_effect(0.5f, 1.0f, 1.0f, 1.0f);
  const std::size_t effect_one_index = layer->effect_stack.add(effect_one);

  AnimationAPP::Effect effect_two =
      make_color_multiply_effect(1.0f, 0.5f, 1.0f, 1.0f);
  const std::size_t effect_two_index = layer->effect_stack.add(effect_two);
  ASSERT_NE(effect_one_index, effect_two_index);

  AnimationAPP::EffectPackageIndex effect_package_index =
      animationapp_test::make_effect_package_index();
  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::EffectExecutor effect_executor;
  ASSERT_TRUE(effect_executor.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(
      &composite_pass,
      &effect_executor,
      &effect_package_index);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(2u, 4u)));

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;
  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = composition->id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_pixel =
      readTexturePixel(first_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(first_pixel.size(), 4u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();
  EXPECT_EQ(first_stats.hits, 0u);
  EXPECT_GE(first_stats.misses, 1u);
  EXPECT_GE(first_stats.stores, 1u);

  ASSERT_TRUE(layer->effect_stack.set_params(
      effect_two_index,
      {
          {"multiplyR", 1.0f},
          {"multiplyG", 0.25f},
          {"multiplyB", 1.0f},
          {"multiplyA", 1.0f},
      }));
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_pixel =
      readTexturePixel(second_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(second_pixel.size(), 4u);

  EXPECT_NEAR(second_pixel[0], first_pixel[0], 1);
  EXPECT_LT(second_pixel[1], first_pixel[1]);
  EXPECT_EQ(second_pixel[2], first_pixel[2]);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.misses, first_stats.misses);
  EXPECT_GE(second_stats.stores, first_stats.stores);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *third_output =
      composition_renderer.currentOutput();
  ASSERT_NE(third_output, nullptr);
  const std::vector<unsigned char> third_pixel =
      readTexturePixel(third_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(third_pixel.size(), 4u);
  EXPECT_NEAR(third_pixel[0], second_pixel[0], 1);
  EXPECT_EQ(third_pixel[1], second_pixel[1]);
  EXPECT_EQ(third_pixel[2], second_pixel[2]);
  EXPECT_EQ(third_pixel[3], second_pixel[3]);
  const AnimationAPP::FrameCacheStats third_stats = cache.stats();
  if (second_stats.stores > first_stats.stores) {
    EXPECT_GT(third_stats.hits, second_stats.hits);
    EXPECT_EQ(third_stats.stores, second_stats.stores);
  } else {
    EXPECT_EQ(third_stats.hits, second_stats.hits);
    EXPECT_GT(third_stats.stores, second_stats.stores);
  }

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *fourth_output =
      composition_renderer.currentOutput();
  ASSERT_NE(fourth_output, nullptr);
  const std::vector<unsigned char> fourth_pixel =
      readTexturePixel(fourth_output->getColorTexture()->getID(), 2, 2);
  ASSERT_EQ(fourth_pixel.size(), 4u);
  EXPECT_EQ(fourth_pixel, third_pixel);
  const AnimationAPP::FrameCacheStats fourth_stats = cache.stats();
  EXPECT_GT(fourth_stats.hits, third_stats.hits);
  EXPECT_EQ(fourth_stats.stores, third_stats.stores);
}

TEST_F(WglOpenGLFixture,
       BlurEffectCacheMissesOnParamChangeAndHitsOnStableRerender) {
  AnimationAPP::ProjectDocument document =
      AnimationAPP::make_default_project_document();
  AnimationAPP::Composition *composition = AnimationAPP::find_composition_by_id(
      document, document.active_composition_id);
  ASSERT_NE(composition, nullptr);
  ASSERT_NE(AnimationAPP::create_raster_layer(
                document, composition->id,
                AnimationAPP::ExposureCreationMode::HoldUntilNext),
            nullptr);
  AnimationAPP::Layer *layer = AnimationAPP::find_layer_by_id(
      *composition, composition->active_layer_id);
  ASSERT_NE(layer, nullptr);
  ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

  composition->width = 7u;
  composition->height = 7u;
  AnimationAPP::RasterLayer &raster = layer->content.raster;
  raster.width = 7u;
  raster.height = 7u;
  raster.exposures.push_back({0, 1, 1u});

  std::vector<std::uint8_t> impulse_pixels(7u * 7u * 4u, 0u);
  for (std::size_t i = 0; i < impulse_pixels.size() / 4u; ++i) {
    impulse_pixels[i * 4u + 3u] = 255u;
  }
  const std::size_t center_index = ((3u * 7u) + 3u) * 4u;
  impulse_pixels[center_index + 0u] = 255u;
  impulse_pixels[center_index + 1u] = 255u;
  impulse_pixels[center_index + 2u] = 255u;
  impulse_pixels[center_index + 3u] = 255u;
  auto canvas = std::make_unique<AnimationAPP::PaintLayerRuntime>();
  ASSERT_TRUE(canvas->initialize(7, 7));
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *canvas, impulse_pixels.data(), 7, 7,
      /*pixels_top_to_bottom=*/true));

  AnimationAPP::RasterLayerRuntimeState runtime;
  runtime.width = 7u;
  runtime.height = 7u;
  runtime.paint_workspace = std::move(canvas);

  std::vector<AnimationAPP::RasterLayerRuntimeState> runtime_states;
  runtime_states.push_back(std::move(runtime));
  std::vector<AnimationAPP::RasterLayerBinding> bindings;
  bindings.push_back(AnimationAPP::RasterLayerBinding{
      composition->id, layer->id, raster.exposures.front().drawing_id, 0u});

  AnimationAPP::Effect blur = make_fast_blur_effect(1.0f, 1.0f, true, 1.0f);
  const std::size_t blur_index = layer->effect_stack.add(blur);

  AnimationAPP::EffectPackageIndex effect_package_index =
      animationapp_test::make_effect_package_index();
  AnimationAPP::LayerCompositePass composite_pass;
  ASSERT_TRUE(composite_pass.initialize());
  AnimationAPP::EffectExecutor effect_executor;
  ASSERT_TRUE(effect_executor.initialize());
  AnimationAPP::CompositionRenderer composition_renderer(
      &composite_pass,
      &effect_executor,
      &effect_package_index);
  ASSERT_TRUE(composition_renderer.initialize());

  AnimationAPP::FrameCache cache;
  ASSERT_TRUE(cache.initialize(make_cache_config(16u, 7u)));

  AnimationAPP::RasterLayerRuntimeLookup lookup;
  lookup.bindings = &bindings;
  lookup.runtime_states = &runtime_states;
  AnimationAPP::CompositionRenderRequest request;
  request.document = &document;
  request.composition_id = composition->id;
  request.runtime_lookup = &lookup;
  request.quality_tier = 0u;

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *first_output =
      composition_renderer.currentOutput();
  ASSERT_NE(first_output, nullptr);
  const std::vector<unsigned char> first_center =
      readTexturePixel(first_output->getColorTexture()->getID(), 3, 3);
  const std::vector<unsigned char> first_neighbor =
      readTexturePixel(first_output->getColorTexture()->getID(), 4, 3);
  ASSERT_EQ(first_center.size(), 4u);
  ASSERT_EQ(first_neighbor.size(), 4u);
  const AnimationAPP::FrameCacheStats first_stats = cache.stats();
  EXPECT_EQ(first_stats.hits, 0u);
  EXPECT_GE(first_stats.misses, 1u);
  EXPECT_GE(first_stats.stores, 1u);

  ASSERT_TRUE(layer->effect_stack.set_params(
      blur_index,
      {
          {"radiusX", 3.0f},
          {"radiusY", 3.0f},
          {"repeatEdgePixels", true},
          {"blendOpacity", AnimationAPP::EffectPercentValue{1.0f}},
      }));
  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *second_output =
      composition_renderer.currentOutput();
  ASSERT_NE(second_output, nullptr);
  const std::vector<unsigned char> second_center =
      readTexturePixel(second_output->getColorTexture()->getID(), 3, 3);
  const std::vector<unsigned char> second_neighbor =
      readTexturePixel(second_output->getColorTexture()->getID(), 4, 3);
  ASSERT_EQ(second_center.size(), 4u);
  ASSERT_EQ(second_neighbor.size(), 4u);
  EXPECT_LT(second_center[0], first_center[0]);
  EXPECT_NE(second_neighbor, first_neighbor);
  const AnimationAPP::FrameCacheStats second_stats = cache.stats();
  EXPECT_GT(second_stats.misses, first_stats.misses);
  EXPECT_GT(second_stats.stores, first_stats.stores);

  cache.beginFrameTick();
  ASSERT_TRUE(composition_renderer.renderWithCache(&cache, request));
  const AnimationAPP::Framebuffer *third_output =
      composition_renderer.currentOutput();
  ASSERT_NE(third_output, nullptr);
  const std::vector<unsigned char> third_center =
      readTexturePixel(third_output->getColorTexture()->getID(), 3, 3);
  const std::vector<unsigned char> third_neighbor =
      readTexturePixel(third_output->getColorTexture()->getID(), 4, 3);
  EXPECT_EQ(third_center, second_center);
  EXPECT_EQ(third_neighbor, second_neighbor);
  const AnimationAPP::FrameCacheStats third_stats = cache.stats();
  EXPECT_GT(third_stats.hits, second_stats.hits);
  EXPECT_EQ(third_stats.stores, second_stats.stores);
}

#endif
