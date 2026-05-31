#include <cmath>
#include <utility>
#include <algorithm>
#include <limits>
#include <queue>
#include <gtc/matrix_transform.hpp>
#include <gtc/type_ptr.hpp>
#include <stb_image.h>
#include <cstdlib>
#include <cstring>

#include "platform/log.h"
#include "rendering/color_space.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"
#include "brush_engine/brush_runtime_resources.h"
#include "brush_engine/stamp_packing.h"
#include "brush_engine/stroke_pipeline.h"
#include "core/constants.h"

namespace AnimationAPP {

    namespace {
        std::uint64_t g_paintLayerGpuReadbackCount = 0u;

        std::vector<float> srgbBytesToLinearFloats(const unsigned char* pixels, int width, int height)
        {
            std::vector<float> linear(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            for (std::size_t i = 0; i < linear.size(); i += 4) {
                linear[i + 0] = color_space::srgb_byte_to_linear_float(pixels[i + 0]);
                linear[i + 1] = color_space::srgb_byte_to_linear_float(pixels[i + 1]);
                linear[i + 2] = color_space::srgb_byte_to_linear_float(pixels[i + 2]);
                linear[i + 3] = static_cast<float>(pixels[i + 3]) / 255.0f;
            }
            return linear;
        }

        std::vector<unsigned char> linearFloatsToSrgbBytes(const float* pixels, int width, int height)
        {
            std::vector<unsigned char> srgb(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            for (std::size_t i = 0; i < srgb.size(); i += 4) {
                srgb[i + 0] = color_space::linear_float_to_srgb_byte(pixels[i + 0]);
                srgb[i + 1] = color_space::linear_float_to_srgb_byte(pixels[i + 1]);
                srgb[i + 2] = color_space::linear_float_to_srgb_byte(pixels[i + 2]);
                srgb[i + 3] = color_space::unorm8_from_float(pixels[i + 3]);
            }
            return srgb;
        }

        std::vector<float> readLinearPaintLayerPixels(const Framebuffer* source, int width, int height)
        {
            std::vector<float> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            GlRenderDevice::bindFramebuffer(*source, false, GL_READ_FRAMEBUFFER);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            ++g_paintLayerGpuReadbackCount;
            glReadPixels(0, 0, width, height, GL_RGBA, GL_FLOAT, pixels.data());
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            GlRenderDevice::bindDefaultFramebuffer();

            if (glGetError() != GL_NO_ERROR) {
                pixels.clear();
            }
            return pixels;
        }

        std::vector<float> readLinearPaintLayerPixelsRect(
            const Framebuffer* source,
            int framebuffer_width,
            int framebuffer_height,
            RasterIntRect rect)
        {
            if (!source || framebuffer_width <= 0 || framebuffer_height <= 0 ||
                rect.width <= 0 || rect.height <= 0) {
                return {};
            }
            rect = raster_rect_intersection(
                rect,
                raster_layer_bounds(framebuffer_width, framebuffer_height));
            if (raster_rect_empty(rect)) {
                return {};
            }
            std::vector<float> pixels(
                static_cast<std::size_t>(rect.width) *
                static_cast<std::size_t>(rect.height) *
                4u);
            const GlRenderDevice::GlRect gl_rect = GlRenderDevice::topLeftRectToGlRect(
                framebuffer_height,
                rect.x,
                rect.y,
                rect.width,
                rect.height);
            GlRenderDevice::bindFramebuffer(*source, false, GL_READ_FRAMEBUFFER);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            ++g_paintLayerGpuReadbackCount;
            glReadPixels(
                gl_rect.x,
                gl_rect.y,
                gl_rect.width,
                gl_rect.height,
                GL_RGBA,
                GL_FLOAT,
                pixels.data());
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            GlRenderDevice::bindDefaultFramebuffer();

            if (glGetError() != GL_NO_ERROR) {
                pixels.clear();
            }
            return pixels;
        }

        std::vector<unsigned char> linearFloatsGlRectToSrgbTopToBottom(
            const float* pixels,
            int width,
            int height)
        {
            if (!pixels || width <= 0 || height <= 0) {
                return {};
            }
            std::vector<unsigned char> srgb(
                static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height) *
                4u);
            for (int y = 0; y < height; ++y) {
                const int gl_y = height - 1 - y;
                for (int x = 0; x < width; ++x) {
                    const std::size_t src =
                        static_cast<std::size_t>((gl_y * width + x) * 4);
                    const std::size_t dst =
                        static_cast<std::size_t>((y * width + x) * 4);
                    srgb[dst + 0u] = color_space::linear_float_to_srgb_byte(pixels[src + 0u]);
                    srgb[dst + 1u] = color_space::linear_float_to_srgb_byte(pixels[src + 1u]);
                    srgb[dst + 2u] = color_space::linear_float_to_srgb_byte(pixels[src + 2u]);
                    srgb[dst + 3u] = color_space::unorm8_from_float(pixels[src + 3u]);
                }
            }
            return srgb;
        }

        BrushSettingsLayout make_brush_settings_layout(const BrushSettings& brush_settings)
        {
            BrushSettingsLayout settings{};
            settings.bufferUniformColor = brush_settings.color;
            settings.bufferUniformStrokeOpacity = 1.0f;
            settings.bufferUniformSharpness = brush_settings.sharpness.baseValue;
            settings.bufferUniformHardness = brush_settings.hardness.baseValue;
            settings.bufferUniformMode = brush_settings.type == BrushType::Eraser
                ? -1
                : static_cast<int>(brush_settings.blendMode);
            settings.bufferUniformAccumulationMode =
                static_cast<int>(brush_settings.accumulationMode);
            settings.bufferUniformSoftness = brush_settings.softness.baseValue;
            settings.bufferUniformSharpnessThreshold = brush_settings.sharpnessThreshold;
            settings.bufferUniformAntiAliasing = brush_settings.precision.antiAliasing;
            settings.bufferUniformTipShape0 = glm::vec4(
                brush_settings.hfade,
                brush_settings.vfade,
                brush_settings.density,
                brush_settings.randomness);
            settings.bufferUniformTipShape1 = glm::vec4(
                brush_settings.superellipsePower,
                brush_settings.spikeCount,
                brush_settings.spikeDepth,
                static_cast<float>(brush_settings.dabShape));
            return settings;
        }

        void append_packed_brush_stamp_for_settings(
            std::vector<std::uint32_t>& buffer,
            const BrushSettings& settings,
            const BrushStamp& stamp,
            float size,
            float opacity)
        {
            if (settings.type == BrushType::Blur) {
                append_packed_blur_stamp(
                    buffer,
                    stamp.position,
                    size,
                    stamp.rotation,
                    stamp.maskRotation,
                    opacity,
                    stamp.flow,
                    stamp.aspect,
                    stamp.maskScale,
                    stamp.layerIndex,
                    stamp.maskLayerIndex,
                    stamp.flipH,
                    stamp.flipV,
                    stamp.smudgePickup,
                    stamp.smudgeRadius,
                    stamp.hardness,
                    stamp.softness,
                    stamp.sharpness,
                    stamp.maskOpacity,
                    stamp.maskFlow,
                    stamp.maskRatio,
                    stamp.maskScatter,
                    stamp.maskFlipH,
                    stamp.maskFlipV,
                    stamp.seed);
                return;
            }
            if (settings.type == BrushType::Liquify) {
                append_packed_smudge_stamp(
                    buffer,
                    stamp.position,
                    size,
                    stamp.rotation,
                    stamp.maskRotation,
                    opacity,
                    stamp.flow,
                    stamp.aspect,
                    stamp.maskScale,
                    stamp.layerIndex,
                    stamp.maskLayerIndex,
                    stamp.flipH,
                    stamp.flipV,
                    glm::vec4(0.0f),
                    stamp.smudgePickup,
                    0.0f,
                    stamp.smudgeRadius,
                    0.0f,
                    stamp.strokeDirection,
                    stamp.previousDabOffset,
                    stamp.hardness,
                    stamp.softness,
                    stamp.sharpness,
                    stamp.maskOpacity,
                    stamp.maskFlow,
                    stamp.maskRatio,
                    stamp.maskScatter,
                    stamp.maskFlipH,
                    stamp.maskFlipV,
                    stamp.seed);
                return;
            }
            if (settings.type == BrushType::Smudge) {
                append_packed_smudge_stamp(
                    buffer,
                    stamp.position,
                    size,
                    stamp.rotation,
                    stamp.maskRotation,
                    opacity,
                    stamp.flow,
                    stamp.aspect,
                    stamp.maskScale,
                    stamp.layerIndex,
                    stamp.maskLayerIndex,
                    stamp.flipH,
                    stamp.flipV,
                    stamp.paintColor,
                    stamp.smudgePickup,
                    stamp.smudgeLength,
                    stamp.smudgeRadius,
                    stamp.smudgeColorBlend,
                    stamp.strokeDirection,
                    stamp.previousDabOffset,
                    stamp.hardness,
                    stamp.softness,
                    stamp.sharpness,
                    stamp.maskOpacity,
                    stamp.maskFlow,
                    stamp.maskRatio,
                    stamp.maskScatter,
                    stamp.maskFlipH,
                    stamp.maskFlipV,
                    stamp.seed);
                return;
            }
            if (!settings.colorMix.isDefault()) {
                append_packed_color_mix_stamp(
                    buffer,
                    stamp.position,
                    size,
                    stamp.rotation,
                    stamp.maskRotation,
                    opacity,
                    stamp.flow,
                    stamp.aspect,
                    stamp.maskScale,
                    stamp.layerIndex,
                    stamp.maskLayerIndex,
                    stamp.flipH,
                    stamp.flipV,
                    stamp.paintColor,
                    stamp.mixAmount,
                    stamp.darkenAmount,
                    stamp.hardness,
                    stamp.softness,
                    stamp.sharpness,
                    stamp.maskOpacity,
                    stamp.maskFlow,
                    stamp.maskRatio,
                    stamp.maskScatter,
                    stamp.maskFlipH,
                    stamp.maskFlipV,
                    stamp.seed);
                return;
            }
            append_packed_color_stamp(
                buffer,
                stamp.position,
                size,
                stamp.rotation,
                stamp.maskRotation,
                opacity,
                stamp.flow,
                stamp.aspect,
                stamp.maskScale,
                stamp.layerIndex,
                stamp.maskLayerIndex,
                stamp.flipH,
                stamp.flipV,
                stamp.paintColor,
                stamp.hardness,
                stamp.softness,
                stamp.sharpness,
                stamp.maskOpacity,
                stamp.maskFlow,
                stamp.maskRatio,
                stamp.maskScatter,
                stamp.maskFlipH,
                stamp.maskFlipV,
                stamp.seed);
        }

        std::size_t packed_words_per_brush_stamp(
            const BrushSettings& settings,
            bool swept_soft_mask,
            bool scratch_stores_color)
        {
            if (swept_soft_mask) {
                return PACKED_SOFT_SEGMENT_SIZE;
            }
            if (!scratch_stores_color) {
                return PACKED_COVERAGE_STAMP_SIZE;
            }
            if (settings.type == BrushType::Blur) {
                return PACKED_BLUR_STAMP_SIZE;
            }
            if (settings.type == BrushType::Smudge) {
                return PACKED_SMUDGE_STAMP_SIZE;
            }
            if (settings.type == BrushType::Liquify) {
                return PACKED_SMUDGE_STAMP_SIZE;
            }
            if (!settings.colorMix.isDefault()) {
                return PACKED_COLOR_MIX_STAMP_SIZE;
            }
            return PACKED_COLOR_STAMP_SIZE;
        }

        void coverage_to_outline(
            const std::uint8_t* coverage,
            int width,
            int height,
            std::vector<std::uint8_t>& outline)
        {
            outline.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0u);
            if (!coverage || width <= 0 || height <= 0) {
                return;
            }

            const std::size_t pixel_count =
                static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
            std::vector<std::uint8_t> inside(pixel_count, 0u);
            std::vector<std::uint8_t> outside(pixel_count, 0u);
            std::queue<int> pending;

            for (std::size_t i = 0; i < pixel_count; ++i) {
                inside[i] = coverage[i] > 8u ? 1u : 0u;
            }

            const auto enqueue_outside = [&](int x, int y) {
                if (x < 0 || y < 0 || x >= width || y >= height) {
                    return;
                }
                const int index = y * width + x;
                if (inside[static_cast<std::size_t>(index)] ||
                    outside[static_cast<std::size_t>(index)]) {
                    return;
                }
                outside[static_cast<std::size_t>(index)] = 1u;
                pending.push(index);
            };

            for (int x = 0; x < width; ++x) {
                enqueue_outside(x, 0);
                enqueue_outside(x, height - 1);
            }
            for (int y = 0; y < height; ++y) {
                enqueue_outside(0, y);
                enqueue_outside(width - 1, y);
            }

            while (!pending.empty()) {
                const int index = pending.front();
                pending.pop();
                const int x = index % width;
                const int y = index / width;
                enqueue_outside(x - 1, y);
                enqueue_outside(x + 1, y);
                enqueue_outside(x, y - 1);
                enqueue_outside(x, y + 1);
            }

            const auto solid_at = [&](int x, int y) -> bool {
                if (x < 0 || y < 0 || x >= width || y >= height) {
                    return false;
                }
                return outside[static_cast<std::size_t>(y * width + x)] == 0u;
            };

            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    bool has_solid = false;
                    bool has_empty = false;
                    for (int oy = -1; oy <= 1; ++oy) {
                        for (int ox = -1; ox <= 1; ++ox) {
                            const bool solid = solid_at(x + ox, y + oy);
                            has_solid = has_solid || solid;
                            has_empty = has_empty || !solid;
                        }
                    }
                    if (has_solid && has_empty) {
                        outline[static_cast<std::size_t>(y * width + x)] = 255u;
                    }
                }
            }
        }

        void clear_brush_tip_outline_cache(BrushRuntimeResources& runtime)
        {
            runtime.brushTipOutlineTexture.reset();
            runtime.brushTipOutlineTextureArray.reset();
        }

        bool create_outline_texture(
            const char* name,
            int width,
            int height,
            const std::vector<std::uint8_t>& outline,
            std::shared_ptr<Texture>& out_texture)
        {
            auto texture = std::make_shared<Texture>();
            TextureDesc desc;
            desc.target = GL_TEXTURE_2D;
            desc.width = width;
            desc.height = height;
            desc.internal_format = GL_R8;
            desc.format = GL_RED;
            desc.type = GL_UNSIGNED_BYTE;
            desc.usage_intent = ResourceUsageIntent::SourceTexture;
            desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
            if (!texture->create(name, desc, outline.data())) {
                return false;
            }
            texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            out_texture = std::move(texture);
            return true;
        }

        bool create_outline_texture_array(
            const char* name,
            int width,
            int height,
            int layers,
            const std::vector<std::uint8_t>& outline,
            std::shared_ptr<Texture>& out_texture_array)
        {
            auto texture_array = std::make_shared<Texture>();
            TextureDesc desc;
            desc.target = GL_TEXTURE_2D_ARRAY;
            desc.width = width;
            desc.height = height;
            desc.layer_count = layers;
            desc.internal_format = GL_R8;
            desc.format = GL_RED;
            desc.type = GL_UNSIGNED_BYTE;
            desc.usage_intent = ResourceUsageIntent::SourceTexture;
            desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
            if (!texture_array->create(name, desc, outline.data())) {
                return false;
            }
            texture_array->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            out_texture_array = std::move(texture_array);
            return true;
        }

        bool is_analytic_brush_tip_preview(
            const BrushSettings& settings,
            const BrushRuntimeResources& runtime)
        {
            return settings.dabShape == DabShape::Ellipse &&
                   !runtime.brushTexture &&
                   !runtime.brushTextureArray &&
                   !runtime.maskTexture &&
                   !runtime.maskTextureArray &&
                   settings.density >= 0.999f &&
                   settings.randomness <= 0.001f &&
                   settings.hfade >= 0.999f &&
                   settings.vfade >= 0.999f;
        }

        void flip_rows_rgba8(std::vector<std::uint8_t>* pixels, int width, int height)
        {
            if (!pixels || width <= 0 || height <= 1) {
                return;
            }
            const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
            std::vector<std::uint8_t> temp(row_bytes);
            for (int y = 0; y < height / 2; ++y) {
                const std::size_t top = static_cast<std::size_t>(y) * row_bytes;
                const std::size_t bottom =
                    static_cast<std::size_t>(height - 1 - y) * row_bytes;
                std::memcpy(temp.data(), pixels->data() + top, row_bytes);
                std::memcpy(pixels->data() + top, pixels->data() + bottom, row_bytes);
                std::memcpy(pixels->data() + bottom, temp.data(), row_bytes);
            }
        }

        RasterIntRect rect_from_float_bounds(
            glm::vec2 min_point,
            glm::vec2 max_point,
            int width,
            int height) {
            const int x = std::max(0, static_cast<int>(std::floor(min_point.x)));
            const int y = std::max(0, static_cast<int>(std::floor(min_point.y)));
            const int max_x = std::min(width, static_cast<int>(std::ceil(max_point.x)));
            const int max_y = std::min(height, static_cast<int>(std::ceil(max_point.y)));
            return RasterIntRect{x, y, std::max(0, max_x - x), std::max(0, max_y - y)};
        }

        RasterIntRect inflate_rect(RasterIntRect rect, int amount) {
            if (raster_rect_empty(rect) || amount <= 0) {
                return rect;
            }
            return RasterIntRect{
                rect.x - amount,
                rect.y - amount,
                rect.width + amount * 2,
                rect.height + amount * 2,
            };
        }

        RasterIntRect align_rect_to_tiles(RasterIntRect rect, int layer_width, int layer_height) {
            rect = raster_rect_intersection(rect, raster_layer_bounds(layer_width, layer_height));
            if (raster_rect_empty(rect)) {
                return rect;
            }
            const int x0 = (rect.x / kRasterTileSize) * kRasterTileSize;
            const int y0 = (rect.y / kRasterTileSize) * kRasterTileSize;
            const int x1 =
                ((rect.x + rect.width + kRasterTileSize - 1) / kRasterTileSize) *
                kRasterTileSize;
            const int y1 =
                ((rect.y + rect.height + kRasterTileSize - 1) / kRasterTileSize) *
                kRasterTileSize;
            return raster_rect_intersection(
                RasterIntRect{x0, y0, x1 - x0, y1 - y0},
                raster_layer_bounds(layer_width, layer_height));
        }

        bool rect_contains(RasterIntRect outer, RasterIntRect inner) {
            if (raster_rect_empty(inner)) {
                return true;
            }
            return inner.x >= outer.x &&
                   inner.y >= outer.y &&
                   inner.x + inner.width <= outer.x + outer.width &&
                   inner.y + inner.height <= outer.y + outer.height;
        }

        glm::vec2 unpack_snorm_pair(std::uint32_t packed)
        {
            const auto unpack_one = [](std::uint32_t bits) {
                const auto signed_bits = static_cast<std::int16_t>(bits & 0xFFFFu);
                return std::clamp(
                    static_cast<float>(signed_bits) / 32767.0f,
                    -1.0f,
                    1.0f);
            };
            return glm::vec2(
                unpack_one((packed >> 16u) & 0xFFFFu),
                unpack_one(packed & 0xFFFFu));
        }

        glm::vec2 unpack_unorm_pair(std::uint32_t packed)
        {
            const float high = static_cast<float>((packed >> 16u) & 0xFFFFu) / 65535.0f;
            const float low = static_cast<float>(packed & 0xFFFFu) / 65535.0f;
            return glm::vec2(high, low);
        }

        float blur_radius_px(const std::uint32_t* instance, float size)
        {
            const float safe_size = std::max(1.0f, std::abs(size));
            if (!instance) {
                return 1.0f;
            }
            const glm::vec2 strength_radius =
                unpack_unorm_pair(instance[packed_stamp::kBlurStrengthRadiusWord]);
            return std::max(1.0f, strength_radius.y * safe_size * 0.5f);
        }

        float smudge_sample_extent_px(
            const BrushSettings& settings,
            const std::uint32_t* instance,
            float size)
        {
            const float safe_size = std::max(1.0f, std::abs(size));
            float length_factor = std::clamp(settings.smudge.length.baseValue, 0.0f, 1.0f);
            float radius_factor = std::clamp(settings.smudge.radius.baseValue, 0.0f, 1.0f);
            if (instance) {
                const glm::vec2 pickup_length =
                    unpack_unorm_pair(instance[packed_stamp::kSmudgePickupLengthWord]);
                const glm::vec2 radius_blend =
                    unpack_unorm_pair(instance[packed_stamp::kSmudgeRadiusBlendWord]);
                length_factor = pickup_length.y;
                radius_factor = radius_blend.x;
            }

            const float smear_back_px = length_factor * safe_size;
            const float smear_radius_px = radius_factor * safe_size * 0.5f;
            if (settings.smudge.mode == SmudgeMode::Blender) {
                const float trail_px = length_factor * safe_size * 0.65f;
                const float radius_px = radius_factor * safe_size * 0.65f;
                return 0.85f * trail_px + radius_px;
            }
            if (settings.smudge.mode == SmudgeMode::KritaDull) {
                const float base_shift_px = length_factor * safe_size * 0.25f;
                const float radius_px = radius_factor * safe_size * 0.5f;
                return base_shift_px + radius_px;
            }
            return smear_back_px + smear_radius_px;
        }

        float stamp_write_radius_px(
            const BrushSettings& settings,
            const std::uint32_t* instance,
            float size)
        {
            const float safe_size = std::max(1.0f, std::abs(size));
            const float base_radius = safe_size * 0.5f;
            if (settings.type == BrushType::Blur) {
                // Blur feedback can move alpha through sequential stamps inside
                // one update; a narrower rect clips the cache refresh too early.
                return base_radius + 10.0f;
            }
            if (settings.type == BrushType::Smudge) {
                const float influence = smudge_sample_extent_px(settings, instance, size);
                return base_radius + std::min(3.5f, influence * 0.08f) + 2.0f;
            }
            if (settings.type == BrushType::Liquify) {
                return base_radius + 2.0f;
            }
            return base_radius + 10.0f;
        }

        float stamp_source_padding_px(
            const BrushSettings& settings,
            const std::uint32_t* instance,
            float size)
        {
            const float safe_size = std::max(1.0f, std::abs(size));
            if (settings.type == BrushType::Blur) {
                return blur_radius_px(instance, size) + 2.0f;
            }
            if (settings.type == BrushType::Liquify) {
                const glm::vec2 pickup_length =
                    instance != nullptr
                        ? unpack_unorm_pair(instance[packed_stamp::kSmudgePickupLengthWord])
                        : glm::vec2(
                              std::clamp(settings.liquify.strength.baseValue, 0.0f, 1.0f),
                              0.0f);
                const glm::vec2 radius_blend =
                    instance != nullptr
                        ? unpack_unorm_pair(instance[packed_stamp::kSmudgeRadiusBlendWord])
                        : glm::vec2(
                              std::clamp(settings.liquify.radius.baseValue, 0.0f, 1.0f),
                              0.0f);
                const int mode =
                    instance != nullptr
                        ? static_cast<int>(std::round(std::clamp(pickup_length.y, 0.0f, 1.0f) * 4.0f))
                        : std::clamp(
                              static_cast<int>(settings.liquify.mode),
                              static_cast<int>(LiquifyMode::Push),
                              static_cast<int>(LiquifyMode::Bloat));
                float max_displacement = pickup_length.x * radius_blend.x * safe_size;
                if (mode == static_cast<int>(LiquifyMode::TwirlClockwise) ||
                    mode == static_cast<int>(LiquifyMode::TwirlCounterClockwise)) {
                    const float angle = std::clamp(pickup_length.x, 0.0f, 1.0f) * 3.14159265f;
                    max_displacement = safe_size * std::sin(angle * 0.5f);
                } else if (mode == static_cast<int>(LiquifyMode::Pucker) ||
                           mode == static_cast<int>(LiquifyMode::Bloat)) {
                    max_displacement = 0.5f * safe_size * pickup_length.x * radius_blend.x;
                }
                return max_displacement + 2.0f;
            }
            if (settings.type == BrushType::Smudge) {
                return smudge_sample_extent_px(settings, instance, size) + 2.0f;
            }
            if (!settings.colorMix.isDefault()) {
                return std::max(2.0f, safe_size * 0.03f + 1.0f);
            }
            return 0.0f;
        }

        RasterIntRect stamp_source_sampling_rect(
            const BrushSettings& settings,
            const std::uint32_t* instance,
            glm::vec2 position,
            float size,
            int width,
            int height)
        {
            const float stamp_radius = stamp_write_radius_px(settings, instance, size);
            RasterIntRect rect = rect_from_float_bounds(
                position - stamp_radius,
                position + stamp_radius,
                width,
                height);
            rect = inflate_rect(
                rect,
                static_cast<int>(std::ceil(stamp_source_padding_px(settings, instance, size))));
            if (settings.type == BrushType::Smudge &&
                settings.smudge.mode == SmudgeMode::KritaSmear &&
                instance != nullptr) {
                const glm::vec2 previous_offset =
                    unpack_snorm_pair(instance[packed_stamp::kPreviousDabOffsetWord]) *
                    std::max(1.0f, std::abs(size));
                const RasterIntRect previous_rect = rect_from_float_bounds(
                    position + previous_offset - stamp_radius,
                    position + previous_offset + stamp_radius,
                    width,
                    height);
                rect = raster_rect_union(rect, previous_rect);
            }
            return raster_rect_intersection(rect, raster_layer_bounds(width, height));
        }

        float packed_float_word(const std::uint32_t* words, std::size_t index) {
            float value = 0.0f;
            std::memcpy(&value, words + index, sizeof(float));
            return value;
        }

        RasterIntRect rect_from_packed_instances(
            const std::vector<std::uint32_t>& words,
            std::size_t words_per_instance,
            bool soft_segments,
            const BrushSettings& settings,
            int width,
            int height) {
            if (words.empty() || words_per_instance == 0u) {
                return RasterIntRect{};
            }
            glm::vec2 min_point(static_cast<float>(width), static_cast<float>(height));
            glm::vec2 max_point(0.0f);
            bool any = false;
            for (std::size_t i = 0; i + words_per_instance <= words.size(); i += words_per_instance) {
                const std::uint32_t* instance = words.data() + i;
                if (soft_segments) {
                    const glm::vec2 start =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentStartPositionWord]);
                    const glm::vec2 end =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentEndPositionWord]);
                    const float start_size =
                        packed_float_word(instance, packed_stamp::kSegmentStartSizeWord);
                    const float end_size =
                        packed_float_word(instance, packed_stamp::kSegmentEndSizeWord);
                    const float radius = std::max(start_size, end_size) * 0.5f + 10.0f;
                    min_point = glm::min(min_point, glm::min(start, end) - radius);
                    max_point = glm::max(max_point, glm::max(start, end) + radius);
                } else {
                    const glm::vec2 position =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kPositionWord]);
                    const float size = packed_float_word(instance, packed_stamp::kSizeWord);
                    const float radius = stamp_write_radius_px(
                        settings,
                        instance,
                        size);
                    min_point = glm::min(min_point, position - radius);
                    max_point = glm::max(max_point, position + radius);
                }
                any = true;
            }
            if (!any) {
                return RasterIntRect{};
            }
            return rect_from_float_bounds(min_point, max_point, width, height);
        }

        RasterIntRect source_sampling_rect_from_packed_instances(
            const std::vector<std::uint32_t>& words,
            std::size_t words_per_instance,
            bool soft_segments,
            const BrushSettings& settings,
            int width,
            int height) {
            if (words.empty() || words_per_instance == 0u) {
                return RasterIntRect{};
            }
            glm::vec2 min_point(static_cast<float>(width), static_cast<float>(height));
            glm::vec2 max_point(0.0f);
            bool any = false;
            for (std::size_t i = 0; i + words_per_instance <= words.size(); i += words_per_instance) {
                const std::uint32_t* instance = words.data() + i;
                if (soft_segments) {
                    const glm::vec2 start =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentStartPositionWord]);
                    const glm::vec2 end =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kSegmentEndPositionWord]);
                    const float start_size =
                        packed_float_word(instance, packed_stamp::kSegmentStartSizeWord);
                    const float end_size =
                        packed_float_word(instance, packed_stamp::kSegmentEndSizeWord);
                    const float size = std::max(start_size, end_size);
                    const float radius =
                        size * 0.5f + 10.0f +
                        stamp_source_padding_px(settings, nullptr, size);
                    min_point = glm::min(min_point, glm::min(start, end) - radius);
                    max_point = glm::max(max_point, glm::max(start, end) + radius);
                } else {
                    const glm::vec2 position =
                        Utilities::unpackFixed13_3s(instance[packed_stamp::kPositionWord]);
                    const float size = packed_float_word(instance, packed_stamp::kSizeWord);
                    const RasterIntRect stamp_rect = stamp_source_sampling_rect(
                        settings,
                        instance,
                        position,
                        size,
                        width,
                        height);
                    if (raster_rect_empty(stamp_rect)) {
                        continue;
                    }
                    min_point = glm::min(
                        min_point,
                        glm::vec2(
                            static_cast<float>(stamp_rect.x),
                            static_cast<float>(stamp_rect.y)));
                    max_point = glm::max(
                        max_point,
                        glm::vec2(
                            static_cast<float>(stamp_rect.x + stamp_rect.width),
                            static_cast<float>(stamp_rect.y + stamp_rect.height)));
                }
                any = true;
            }
            if (!any) {
                return RasterIntRect{};
            }
            return rect_from_float_bounds(min_point, max_point, width, height);
        }

        PaintStrokeTileChange* find_tile_change(
            std::vector<PaintStrokeTileChange>& changes,
            RasterTileCoord coord) {
            for (PaintStrokeTileChange& change : changes) {
                if (change.coord == coord) {
                    return &change;
                }
            }
            return nullptr;
        }
    }

    #pragma region Constructors Destructors
    PaintLayerRuntime::PaintLayerRuntime()
        : m_isDrawing(false)
        , m_width(0)
        , m_height(0)
    {
        m_ownedBrushToolState = std::make_unique<BrushToolState>();
        m_brushToolState = m_ownedBrushToolState.get();
        m_strokeState.runtimeResources = &brushRuntimeResources();
    }

    PaintLayerRuntime::PaintLayerRuntime(PaintLayerRuntime&& other) noexcept
        : m_paintTargets(std::move(other.m_paintTargets))
        , m_brushPrograms(std::move(other.m_brushPrograms))
        , m_brushDrawCache(other.m_brushDrawCache)
        , m_rasterPaintPass(std::move(other.m_rasterPaintPass))
        , m_brushSettingsUBO(std::exchange(other.m_brushSettingsUBO, nullptr))
        , m_noiseMap(std::move(other.m_noiseMap))
        , m_ownedBrushToolState(std::move(other.m_ownedBrushToolState))
        , m_brushToolState(other.m_brushToolState)
        , m_canvasSampleUnderlay(std::exchange(other.m_canvasSampleUnderlay, nullptr))
        , m_canvasSampleCacheValid(std::exchange(other.m_canvasSampleCacheValid, false))
        , m_backupPixels(std::move(other.m_backupPixels))
        , m_backupValid(std::exchange(other.m_backupValid, false))
        , m_strokeState(std::move(other.m_strokeState))
        , m_preStrokeVelocity(std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f)))
        , m_lastHoverPos(std::exchange(other.m_lastHoverPos, glm::vec2(0.0f)))
        , m_lastHoverTime(std::exchange(other.m_lastHoverTime, 0.0))
        , m_hasPreStrokeVelocity(std::exchange(other.m_hasPreStrokeVelocity, false))
        , m_sourceDrivenRealtimeQuality(
            std::exchange(other.m_sourceDrivenRealtimeQuality, 0.0f))
        , m_isDrawing(std::exchange(other.m_isDrawing, false))
        , m_width(std::exchange(other.m_width, 0))
        , m_height(std::exchange(other.m_height, 0))
        , m_layerWidth(std::exchange(other.m_layerWidth, 0))
        , m_layerHeight(std::exchange(other.m_layerHeight, 0))
        , m_usesBoundedWorkspace(std::exchange(other.m_usesBoundedWorkspace, false))
        , m_workspaceRect(std::exchange(other.m_workspaceRect, RasterIntRect{}))
        , m_projection(other.m_projection)
        , m_activeStrokeTileChanges(std::move(other.m_activeStrokeTileChanges))
        , m_committedStrokeTileChanges(std::move(other.m_committedStrokeTileChanges))
        , m_quadMesh(std::move(other.m_quadMesh))
        , m_colorQuadMesh(std::move(other.m_colorQuadMesh))
        , m_colorMixQuadMesh(std::move(other.m_colorMixQuadMesh))
        , m_blurQuadMesh(std::move(other.m_blurQuadMesh))
        , m_smudgeQuadMesh(std::move(other.m_smudgeQuadMesh))
        , m_softMaskSegmentMesh(std::move(other.m_softMaskSegmentMesh))
        , m_instanceData(std::move(other.m_instanceData))
    {
        if (!m_brushToolState) {
            m_ownedBrushToolState = std::make_unique<BrushToolState>();
            m_brushToolState = m_ownedBrushToolState.get();
        }
        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.setBrushRuntimeResources(&brushRuntimeResources());
        other.m_strokeState.runtimeResources = nullptr;
        other.m_brushToolState = nullptr;
        other.m_rasterPaintPass.shutdown();
        initializeRasterPaintPassResources();
    }

    PaintLayerRuntime& PaintLayerRuntime::operator=(PaintLayerRuntime&& other) noexcept
    {
        if (this != &other) {
            shutdown();

            m_paintTargets = std::move(other.m_paintTargets);
            m_brushPrograms = std::move(other.m_brushPrograms);
            m_brushDrawCache = other.m_brushDrawCache;
            m_rasterPaintPass = std::move(other.m_rasterPaintPass);
            m_brushSettingsUBO = std::exchange(other.m_brushSettingsUBO, nullptr);
            m_noiseMap = std::move(other.m_noiseMap);
            m_ownedBrushToolState = std::move(other.m_ownedBrushToolState);
            m_brushToolState = other.m_brushToolState;
            m_canvasSampleUnderlay = std::exchange(other.m_canvasSampleUnderlay, nullptr);
            m_canvasSampleCacheValid = std::exchange(other.m_canvasSampleCacheValid, false);
            m_backupPixels = std::move(other.m_backupPixels);
            m_backupValid = std::exchange(other.m_backupValid, false);
            m_strokeState = std::move(other.m_strokeState);
            m_preStrokeVelocity = std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f));
            m_lastHoverPos = std::exchange(other.m_lastHoverPos, glm::vec2(0.0f));
            m_lastHoverTime = std::exchange(other.m_lastHoverTime, 0.0);
            m_hasPreStrokeVelocity = std::exchange(other.m_hasPreStrokeVelocity, false);
            m_sourceDrivenRealtimeQuality =
                std::exchange(other.m_sourceDrivenRealtimeQuality, 0.0f);
            m_isDrawing = std::exchange(other.m_isDrawing, false);
            m_width = std::exchange(other.m_width, 0);
            m_height = std::exchange(other.m_height, 0);
            m_layerWidth = std::exchange(other.m_layerWidth, 0);
            m_layerHeight = std::exchange(other.m_layerHeight, 0);
            m_usesBoundedWorkspace = std::exchange(other.m_usesBoundedWorkspace, false);
            m_workspaceRect = std::exchange(other.m_workspaceRect, RasterIntRect{});
            m_projection = other.m_projection;
            m_activeStrokeTileChanges = std::move(other.m_activeStrokeTileChanges);
            m_committedStrokeTileChanges = std::move(other.m_committedStrokeTileChanges);
            m_quadMesh = std::move(other.m_quadMesh);
            m_colorQuadMesh = std::move(other.m_colorQuadMesh);
            m_colorMixQuadMesh = std::move(other.m_colorMixQuadMesh);
            m_blurQuadMesh = std::move(other.m_blurQuadMesh);
            m_smudgeQuadMesh = std::move(other.m_smudgeQuadMesh);
            m_softMaskSegmentMesh = std::move(other.m_softMaskSegmentMesh);
            m_instanceData = std::move(other.m_instanceData);

            if (!m_brushToolState) {
                m_ownedBrushToolState = std::make_unique<BrushToolState>();
                m_brushToolState = m_ownedBrushToolState.get();
            }
            m_strokeState.runtimeResources = &brushRuntimeResources();
            m_brushDrawCache.invalidate();
            m_rasterPaintPass.setBrushRuntimeResources(&brushRuntimeResources());
            other.m_strokeState.runtimeResources = nullptr;
            other.m_brushToolState = nullptr;
            other.m_rasterPaintPass.shutdown();
            initializeRasterPaintPassResources();
        }
        return *this;
    }

    PaintLayerRuntime::~PaintLayerRuntime()
    {
        shutdown();
    }

    #pragma region Initializers

    bool PaintLayerRuntime::initialize(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Invalid dimensions: %dx%d", width, height);
            return false;
        }
        shutdown();
        m_usesBoundedWorkspace = false;
        m_layerWidth = width;
        m_layerHeight = height;

        m_width = width;
        m_height = height;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        if (!m_paintTargets.initialize(width, height)) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to initialize raster paint targets");
            return false;
        }

        clear();

        if (!initializeSharedResources() || !initializeRasterPaintPassResources()) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to initialize raster paint pass");
            return false;
        }

        if (!refreshBrushToolState()) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to bind brush tool state");
            return false;
        }

        ENGINE_LOG("PaintLayerRuntime initialized: %dx%d (Instanced Rendering Enabled)", width, height);
        return true;
    }

    bool PaintLayerRuntime::initializeLayerWorkspace(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::initializeLayerWorkspace - Invalid dimensions: %dx%d", width, height);
            return false;
        }
        shutdown();
        m_usesBoundedWorkspace = true;
        m_layerWidth = width;
        m_layerHeight = height;
        m_width = 0;
        m_height = 0;
        m_workspaceRect = RasterIntRect{};
        if (!initializeSharedResources()) {
            return false;
        }
        reset_stroke_state(m_strokeState, m_layerWidth, m_layerHeight);
        m_strokeState.runtimeResources = &brushRuntimeResources();
        ENGINE_LOG("PaintLayerRuntime layer workspace initialized: %dx%d", width, height);
        return true;
    }

    bool PaintLayerRuntime::resize(int width, int height)
    {
        if (m_usesBoundedWorkspace) {
            return initializeLayerWorkspace(width, height);
        }
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::resize - Invalid dimensions: %dx%d", width, height);
            return false;
        }

        if (width == m_width && height == m_height) {
            return true;
        }

        if (!isValid()) {
            return initialize(width, height);
        }

        if (!m_paintTargets.resize(width, height)) {
            ENGINE_LOG("PaintLayerRuntime::resize - Failed to resize raster paint targets");
            return false;
        }
        m_width = width;
        m_height = height;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        m_isDrawing = false;
        m_strokeState.currentStroke.clear();
        m_strokeState.inputHistory.clear();
        m_instanceData.clear();
        reset_stroke_state(m_strokeState, m_width, m_height);
        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = false;
        m_backupValid = false;

        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        setupBrushBlendState();
        GlRenderDevice::bindDefaultFramebuffer();

        ENGINE_LOG("PaintLayerRuntime resized: %dx%d", width, height);
        return true;
    }

    void PaintLayerRuntime::shutdown()
    {
        m_quadMesh.reset();
        m_colorQuadMesh.reset();
        m_colorMixQuadMesh.reset();
        m_blurQuadMesh.reset();
        m_smudgeQuadMesh.reset();
        m_softMaskSegmentMesh.reset();
        m_brushSettingsUBO.reset();
        m_noiseMap.reset();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.shutdown();
        m_workspaceRect = RasterIntRect{};
        m_width = 0;
        m_height = 0;
        m_layerWidth = 0;
        m_layerHeight = 0;
        m_usesBoundedWorkspace = false;
        m_activeStrokeTileChanges.clear();
        m_committedStrokeTileChanges.clear();
    }

    bool PaintLayerRuntime::initializeSharedResources()
    {
        if (!m_brushPrograms.initialize()) {
            ENGINE_LOG("PaintLayerRuntime::initializeSharedResources - Failed to initialize brush programs");
            return false;
        }

        setupBrushBlendState();
        createMesh();
        createBrushUBO();

        checkGLError("PaintLayerRuntime::initializeSharedResources - After resource creation");

        if (!loadNoiseMap()) {
            ENGINE_LOG("PaintLayerRuntime initialization FAILED: could not load \"assets/textures/noise.png\"");
            return false;
        }

        if (!refreshBrushToolState()) {
            ENGINE_LOG("PaintLayerRuntime::initializeSharedResources - Failed to bind brush tool state");
            return false;
        }
        return true;
    }

    bool PaintLayerRuntime::loadNoiseMap()
    {
        std::vector<std::uint8_t> file_data;
        if (!Utilities::LoadFile("assets/textures/noise.png", file_data)) {
            return false;
        }

        int width = 0;
        int height = 0;
        int channels = 0;
        std::uint8_t* pixels = stbi_load_from_memory(
            file_data.data(),
            static_cast<int>(file_data.size()),
            &width,
            &height,
            &channels,
            3);
        if (!pixels) {
            return false;
        }

        auto noise_map = std::make_unique<Texture>();
        const bool created = noise_map->create(
            "NoiseMap",
            width,
            height,
            pixels,
            GL_RGB8,
            GL_RGB,
            GL_UNSIGNED_BYTE,
            GpuResourceRestorePolicy::Rebuildable);
        stbi_image_free(pixels);
        if (!created) {
            return false;
        }

        noise_map->setParameters(GL_NEAREST, GL_NEAREST, GL_REPEAT, GL_REPEAT);
        m_noiseMap = std::move(noise_map);
        return true;
    }

    bool PaintLayerRuntime::reloadBrushRuntimeResources()
    {
        if (m_brushToolState == m_ownedBrushToolState.get() &&
            !brushToolState().reloadResources()) {
            return false;
        }
        if (!rebuildBrushTipOutlineCache(brushRuntimeResources(), brushSettings())) {
            return false;
        }
        m_strokeState.runtimeResources = &brushRuntimeResources();
        return true;
    }

    bool PaintLayerRuntime::initializeRasterPaintPassResources()
    {
        if (m_width <= 0 || m_height <= 0 || !m_brushSettingsUBO || !m_quadMesh ||
            !m_colorQuadMesh || !m_colorMixQuadMesh || !m_blurQuadMesh ||
            !m_smudgeQuadMesh || !m_softMaskSegmentMesh || !m_noiseMap ||
            !m_paintTargets.scratch || !m_paintTargets.buffer_a ||
            !m_paintTargets.buffer_b || !m_brushPrograms.composite_shader.isValid() ||
            !m_brushPrograms.filter_apply_shader.isValid() ||
            !m_brushPrograms.source_over_shader.isValid()) {
            return false;
        }

        return m_rasterPaintPass.initialize(
            &m_brushPrograms,
            &m_paintTargets,
            &m_brushDrawCache,
            m_brushSettingsUBO.get(),
            &brushRuntimeResources(),
            m_noiseMap.get(),
            m_quadMesh.get(),
            m_colorQuadMesh.get(),
            m_colorMixQuadMesh.get(),
            m_blurQuadMesh.get(),
            m_smudgeQuadMesh.get(),
            m_softMaskSegmentMesh.get());
    }

    bool PaintLayerRuntime::importWorkspacePixels(
        const std::uint8_t* pixels,
        int width,
        int height)
    {
        if (!pixels || width <= 0 || height <= 0 ||
            !m_paintTargets.clean_source || !m_paintTargets.work_dest) {
            return false;
        }
        std::vector<std::uint8_t> pixel_copy(
            static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) *
            4u);
        std::memcpy(pixel_copy.data(), pixels, pixel_copy.size());
        flip_rows_rgba8(&pixel_copy, width, height);
        std::vector<float> linear_pixels =
            srgbBytesToLinearFloats(pixel_copy.data(), width, height);
        m_paintTargets.clean_source->getColorTexture()->update(
            linear_pixels.data(),
            0,
            0,
            width,
            height);
        m_paintTargets.work_dest->getColorTexture()->update(
            linear_pixels.data(),
            0,
            0,
            width,
            height);
        return true;
    }

    RasterIntRect PaintLayerRuntime::inflateForSourceSampling(RasterIntRect write_rect) const
    {
        if (!samplesPaintLayerColor()) {
            return write_rect;
        }
        return inflate_rect(
            write_rect,
            static_cast<int>(std::ceil(stamp_source_padding_px(
                brushSettings(),
                nullptr,
                brushSettings().size.baseValue))));
    }

    RasterIntRect PaintLayerRuntime::workspaceRectForWriteRect(RasterIntRect write_rect) const
    {
        const int layer_width = getLayerWidth();
        const int layer_height = getLayerHeight();
        RasterIntRect read_rect = inflateForSourceSampling(write_rect);
        return align_rect_to_tiles(read_rect, layer_width, layer_height);
    }

    bool PaintLayerRuntime::rebuildWorkspace(RasterIntRect workspace_rect)
    {
        if (!m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
            return false;
        }
        workspace_rect = raster_rect_intersection(
            workspace_rect,
            raster_layer_bounds(getLayerWidth(), getLayerHeight()));
        if (raster_rect_empty(workspace_rect)) {
            return false;
        }

        m_rasterPaintPass.shutdown();
        m_paintTargets.shutdown();
        m_canvasSampleCacheValid = false;
        if (!m_paintTargets.initialize(workspace_rect.width, workspace_rect.height)) {
            return false;
        }
        m_width = workspace_rect.width;
        m_height = workspace_rect.height;
        m_workspaceRect = workspace_rect;
        m_projection = glm::ortho(
            0.0f,
            static_cast<float>(m_width),
            static_cast<float>(m_height),
            0.0f,
            -1.0f,
            1.0f);
        if (!initializeRasterPaintPassResources()) {
            return false;
        }
        if (!copyCanonicalToWorkspace()) {
            return false;
        }
        if (!m_paintTargets.selectScratchFormat(usesColorScratch())) {
            return false;
        }
        if (samplesPaintLayerColor() && !m_paintTargets.ensureLiveSamplingTargets()) {
            return false;
        }
        return true;
    }

    bool PaintLayerRuntime::copyCanonicalToWorkspace()
    {
        if (!m_canonicalRuntime ||
            !m_canonicalRuntime->isInitialized() ||
            !m_paintTargets.clean_source ||
            !m_paintTargets.work_dest ||
            !m_paintTargets.clean_source->isValid() ||
            !m_paintTargets.work_dest->isValid() ||
            raster_rect_empty(m_workspaceRect)) {
            return false;
        }
        GlRenderDevice::clearFramebuffer(
            *m_paintTargets.clean_source, 0.0f, 0.0f, 0.0f, 0.0f);
        GlRenderDevice::clearFramebuffer(
            *m_paintTargets.work_dest, 0.0f, 0.0f, 0.0f, 0.0f);
        const RasterIntRect local_rect{0, 0, m_workspaceRect.width, m_workspaceRect.height};
        if (!m_canonicalRuntime->copyRectToFramebuffer(
                m_workspaceRect,
                *m_paintTargets.clean_source,
                local_rect)) {
            return false;
        }
        GlRenderDevice::bindFramebuffer(
            *m_paintTargets.clean_source, false, GL_READ_FRAMEBUFFER);
        GlRenderDevice::bindFramebuffer(
            *m_paintTargets.work_dest, false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            0,
            0,
            m_workspaceRect.width,
            m_workspaceRect.height,
            0,
            0,
            m_workspaceRect.width,
            m_workspaceRect.height,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
        GlRenderDevice::bindDefaultFramebuffer();
        return true;
    }

    bool PaintLayerRuntime::refreshWorkspaceFromCanonical()
    {
        if (!m_usesBoundedWorkspace) {
            return true;
        }
        if (!m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
            return false;
        }
        if (raster_rect_empty(m_workspaceRect)) {
            return true;
        }
        return rebuildWorkspace(m_workspaceRect);
    }

    bool PaintLayerRuntime::ensureWorkspaceForRect(RasterIntRect write_rect)
    {
        if (!m_usesBoundedWorkspace) {
            return true;
        }
        RasterIntRect workspace_rect = workspaceRectForWriteRect(write_rect);
        if (raster_rect_empty(workspace_rect)) {
            return false;
        }
        if (m_paintTargets.clean_source &&
            m_paintTargets.clean_source->isValid() &&
            rect_contains(m_workspaceRect, workspace_rect)) {
            return true;
        }
        return rebuildWorkspace(workspace_rect);
    }

    bool PaintLayerRuntime::flushWorkspaceDirtyRect(
        RasterIntRect dirty_rect,
        PaintLayerUpdateResult* result)
    {
        if (!m_usesBoundedWorkspace) {
            return true;
        }
        if (!m_canonicalRuntime || !m_paintTargets.work_dest || !m_paintTargets.work_dest->isValid()) {
            return false;
        }
        dirty_rect = raster_rect_intersection(
            dirty_rect,
            raster_layer_bounds(getLayerWidth(), getLayerHeight()));
        dirty_rect = raster_rect_intersection(dirty_rect, m_workspaceRect);
        if (raster_rect_empty(dirty_rect)) {
            return true;
        }

        const RasterIntRect local_dirty{
            dirty_rect.x - m_workspaceRect.x,
            dirty_rect.y - m_workspaceRect.y,
            dirty_rect.width,
            dirty_rect.height,
        };
        const std::vector<RasterTileCoord> changed_tiles =
            raster_tiles_for_rect(dirty_rect, getLayerWidth(), getLayerHeight());
        for (RasterTileCoord coord : changed_tiles) {
            if (!recordStrokeTileBefore(coord)) {
                return false;
            }
        }
        if (!m_canonicalRuntime->copyFramebufferRectToTiles(
                *m_paintTargets.work_dest,
                local_dirty,
                dirty_rect)) {
            return false;
        }
        if (result) {
            result->dirty_rect = dirty_rect;
            result->changed_tiles = changed_tiles;
        }
        return true;
    }

    bool PaintLayerRuntime::snapshotStrokeTile(RasterTileCoord coord, Framebuffer* target)
    {
        if (!target || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
            return false;
        }
        const RasterIntRect bounds =
            raster_tile_bounds(coord, getLayerWidth(), getLayerHeight());
        if (raster_rect_empty(bounds)) {
            return false;
        }
        if (!target->create(
                "BrushStrokeUndoTile",
                make_linear_canvas_desc(bounds.width, bounds.height))) {
            return false;
        }
        return m_canonicalRuntime->copyTileToFramebuffer(coord, *target);
    }

    bool PaintLayerRuntime::recordStrokeTileBefore(RasterTileCoord coord)
    {
        if (!m_isDrawing || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
            return true;
        }
        if (find_tile_change(m_activeStrokeTileChanges, coord)) {
            return true;
        }
        PaintStrokeTileChange change;
        change.coord = coord;
        change.bounds =
            raster_tile_bounds(coord, getLayerWidth(), getLayerHeight());
        if (raster_rect_empty(change.bounds)) {
            return true;
        }
        change.before_present = m_canonicalRuntime->findTile(coord) != nullptr;
        if (change.before_present &&
            !snapshotStrokeTile(coord, &change.before_framebuffer)) {
            return false;
        }
        m_activeStrokeTileChanges.push_back(std::move(change));
        return true;
    }

    bool PaintLayerRuntime::recordStrokeTileAfter(RasterTileCoord coord)
    {
        if (!m_isDrawing || !m_canonicalRuntime || !m_canonicalRuntime->isInitialized()) {
            return true;
        }
        PaintStrokeTileChange* change =
            find_tile_change(m_activeStrokeTileChanges, coord);
        if (!change) {
            if (!recordStrokeTileBefore(coord)) {
                return false;
            }
            change = find_tile_change(m_activeStrokeTileChanges, coord);
            if (!change) {
                return false;
            }
        }
        change->after_present = m_canonicalRuntime->findTile(coord) != nullptr;
        if (change->after_present &&
            !snapshotStrokeTile(coord, &change->after_framebuffer)) {
            return false;
        }
        return true;
    }

    bool PaintLayerRuntime::finalizeStrokeTileHistory()
    {
        m_committedStrokeTileChanges.clear();
        for (PaintStrokeTileChange& change : m_activeStrokeTileChanges) {
            if (!recordStrokeTileAfter(change.coord)) {
                m_committedStrokeTileChanges.clear();
                m_activeStrokeTileChanges.clear();
                return false;
            }
            if (!change.before_present && !change.after_present) {
                continue;
            }
            m_committedStrokeTileChanges.push_back(std::move(change));
        }
        m_activeStrokeTileChanges.clear();
        return true;
    }

    std::vector<PaintStrokeTileChange> PaintLayerRuntime::consumeCommittedStrokeTileChanges()
    {
        std::vector<PaintStrokeTileChange> changes =
            std::move(m_committedStrokeTileChanges);
        m_committedStrokeTileChanges.clear();
        return changes;
    }

    void PaintLayerRuntime::debugResetGpuReadbackCount()
    {
        g_paintLayerGpuReadbackCount = 0u;
    }

    std::uint64_t PaintLayerRuntime::debugGpuReadbackCount()
    {
        return g_paintLayerGpuReadbackCount;
    }

    bool PaintLayerRuntime::bakeBrushTipCoverageLayer(
        const BrushRuntimeResources& runtime,
        const BrushSettings& settings,
        int width,
        int height,
        float layer_index,
        std::vector<std::uint8_t>* out_coverage)
    {
        if (!out_coverage || width <= 0 || height <= 0 || !m_brushSettingsUBO ||
            !m_quadMesh || !m_quadMesh->isValid()) {
            return false;
        }

        BrushSettings bake_settings = settings;
        bake_settings.maskingBrush.enabled = false;
        bake_settings.colorMix = ColorMixSettings{};
        bake_settings.type =
            (runtime.brushTexture || runtime.brushTextureArray)
                ? BrushType::Texture
                : BrushType::Standard;

        m_brushSettingsUBO->update(make_brush_settings_layout(bake_settings));
        m_brushSettingsUBO->bindBase(0);

        Framebuffer coverage_target;
        if (!coverage_target.create(
                "BrushTipCoverageBake",
                width,
                height,
                false,
                GL_R8,
                GL_RED,
                GL_UNSIGNED_BYTE,
                GL_NEAREST,
                GL_CLAMP_TO_EDGE)) {
            return false;
        }
        GlRenderDevice::bindFramebuffer(coverage_target, true);
        GlRenderDevice::clearFramebuffer(coverage_target, 0.0f, 0.0f, 0.0f, 0.0f);
        GlRenderDevice::bindFramebuffer(coverage_target, true);

        const BrushProgramSelection program =
            m_brushPrograms.currentBrushProgram(bake_settings, false);
        Shader* shader = program.shader;
        const BrushShaderUniformLocations* uniforms = program.uniforms;
        if (!shader || !uniforms) {
            return false;
        }

        shader->use();
        const glm::mat4 projection =
            glm::ortho(0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, -1.0f, 1.0f);
        if (uniforms->u_projection >= 0) {
            glUniformMatrix4fv(uniforms->u_projection, 1, GL_FALSE, glm::value_ptr(projection));
        }
        if (uniforms->u_canvas_texel_size >= 0) {
            glUniform2f(
                uniforms->u_canvas_texel_size,
                width > 0 ? 1.0f / static_cast<float>(width) : 0.0f,
                height > 0 ? 1.0f / static_cast<float>(height) : 0.0f);
        }
        if (uniforms->u_instance_translation >= 0) {
            glUniform2f(uniforms->u_instance_translation, 0.0f, 0.0f);
        }
        const bool use_texture_array =
            runtime.brushTextureArray && runtime.brushTextureArray->isValid();
        const bool use_texture =
            !use_texture_array && runtime.brushTexture && runtime.brushTexture->isValid();
        if (uniforms->u_use_texture >= 0) {
            glUniform1i(uniforms->u_use_texture, use_texture ? 1 : 0);
        }
        if (uniforms->u_use_texture_array >= 0) {
            glUniform1i(uniforms->u_use_texture_array, use_texture_array ? 1 : 0);
        }
        if (uniforms->u_layer_count >= 0) {
            glUniform1i(
                uniforms->u_layer_count,
                use_texture_array ? runtime.brushTextureArray->getLayerCount() : 0);
        }
        const int brush_tip_channels =
            use_texture_array && runtime.brushTextureArray
                ? runtime.brushTextureArray->getChannelCount()
                : (use_texture && runtime.brushTexture
                    ? runtime.brushTexture->getChannelCount()
                    : 0);
        const bool bake_uses_alpha_coverage = brush_tip_channels >= 4;
        if (uniforms->u_tip_color_mode >= 0) {
            glUniform1i(
                uniforms->u_tip_color_mode,
                (bake_uses_alpha_coverage || uses_source_image_tip_color(bake_settings)) ? 1 : 0);
        }
        if (uniforms->u_brush_tip_channels >= 0) {
            glUniform1i(uniforms->u_brush_tip_channels, brush_tip_channels);
        }
        if (uniforms->u_masking_enabled >= 0) {
            glUniform1i(uniforms->u_masking_enabled, 0);
        }
        if (uniforms->u_mask_use_texture >= 0) {
            glUniform1i(uniforms->u_mask_use_texture, 0);
        }
        if (uniforms->u_mask_use_texture_array >= 0) {
            glUniform1i(uniforms->u_mask_use_texture_array, 0);
        }
        if (uniforms->u_mask_layer_count >= 0) {
            glUniform1i(uniforms->u_mask_layer_count, 0);
        }
        if (uniforms->u_mask_composite_op >= 0) {
            glUniform1i(uniforms->u_mask_composite_op, 0);
        }

        if (use_texture_array) {
            runtime.brushTextureArray->bind(GlRenderDevice::kScratchTextureUnit);
        } else if (use_texture) {
            runtime.brushTexture->bind(GlRenderDevice::kBrushTextureUnit);
        }

        GlRenderDevice::setOverwriteState(false);

        std::vector<std::uint32_t> stamp;
        stamp.reserve(packed_stamp::kCoverageStampWordCount);
        append_packed_coverage_stamp(
            stamp,
            glm::vec2(static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f),
            static_cast<float>(width),
            0.0f,
            0.0f,
            1.0f,
            1.0f,
            height > 0 ? static_cast<float>(height) / static_cast<float>(width) : 1.0f,
            1.0f,
            layer_index,
            0.0f,
            0.0f,
            0.0f,
            std::clamp(bake_settings.hardness.baseValue, 0.0f, 1.0f),
            std::clamp(bake_settings.softness.baseValue, 0.0f, 1.0f),
            std::clamp(bake_settings.sharpness.baseValue, 0.0f, 32.0f),
            1.0f,
            1.0f,
            1.0f,
            glm::vec2(0.0f),
            0.0f,
            0.0f,
            0u);

        m_quadMesh->updateInstanceData(stamp.data(), stamp.size() * sizeof(std::uint32_t));
        m_quadMesh->drawInstanced(GL_TRIANGLE_STRIP, 4, 1);

        Texture* coverage_texture = coverage_target.getColorTexture();
        *out_coverage = coverage_texture ? coverage_texture->read() : std::vector<std::uint8_t>{};
        GlRenderDevice::bindDefaultFramebuffer();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        return !out_coverage->empty();
    }

    bool PaintLayerRuntime::rebuildBrushTipOutlineCache(
        BrushRuntimeResources& runtime,
        const BrushSettings& settings)
    {
        clear_brush_tip_outline_cache(runtime);
        if (is_analytic_brush_tip_preview(settings, runtime)) {
            return true;
        }

        int width = 128;
        int height = 128;
        int layers = 1;
        if (runtime.brushTextureArray && runtime.brushTextureArray->isValid()) {
            width = runtime.brushTextureArray->getWidth();
            height = runtime.brushTextureArray->getHeight();
            layers = runtime.brushTextureArray->getLayerCount();
        } else if (runtime.brushTexture && runtime.brushTexture->isValid()) {
            width = runtime.brushTexture->getWidth();
            height = runtime.brushTexture->getHeight();
        }

        const std::size_t layer_pixels =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        if (width <= 0 || height <= 0 || layers <= 0 || layer_pixels == 0u) {
            return false;
        }

        if (layers > 1) {
            std::vector<std::uint8_t> all_outlines(layer_pixels * static_cast<std::size_t>(layers));
            std::vector<std::uint8_t> coverage;
            std::vector<std::uint8_t> outline;
            for (int layer = 0; layer < layers; ++layer) {
                if (!bakeBrushTipCoverageLayer(
                        runtime,
                        settings,
                        width,
                        height,
                        static_cast<float>(layer),
                        &coverage)) {
                    return false;
                }
                coverage_to_outline(coverage.data(), width, height, outline);
                std::copy(
                    outline.begin(),
                    outline.end(),
                    all_outlines.begin() + layer_pixels * static_cast<std::size_t>(layer));
            }
            return create_outline_texture_array(
                "BrushTipOutlineArray",
                width,
                height,
                layers,
                all_outlines,
                runtime.brushTipOutlineTextureArray);
        }

        std::vector<std::uint8_t> coverage;
        if (!bakeBrushTipCoverageLayer(runtime, settings, width, height, 0.0f, &coverage)) {
            return false;
        }
        std::vector<std::uint8_t> outline;
        coverage_to_outline(coverage.data(), width, height, outline);
        return create_outline_texture(
            runtime.brushTexture ? "BrushTipOutline" : "BrushTipProceduralOutline",
            width,
            height,
            outline,
            runtime.brushTipOutlineTexture);
    }

    void PaintLayerRuntime::setupBrushBlendState()
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glBlendEquation(GL_FUNC_ADD);
    }

    bool PaintLayerRuntime::usesColorScratch() const
    {
        return brushSettings().type == BrushType::Smudge ||
               brushSettings().type == BrushType::Blur ||
               brushSettings().type == BrushType::Liquify ||
               uses_source_image_tip_color(brushSettings()) ||
               !brushSettings().colorDynamics.isDefault() ||
               (!uses_source_image_tip_color(brushSettings()) &&
                !brushSettings().colorMix.isDefault());
    }

    bool PaintLayerRuntime::samplesPaintLayerColor() const
    {
        return brushSettings().type == BrushType::Smudge ||
               brushSettings().type == BrushType::Blur ||
               brushSettings().type == BrushType::Liquify ||
               (!uses_source_image_tip_color(brushSettings()) &&
                !brushSettings().colorMix.isDefault());
    }

    bool PaintLayerRuntime::usesSweptSoftMask() const
    {
        return brushSettings().accumulationMode == AccumulationMode::SweptSoftMask &&
               !m_paintTargets.scratch_stores_color &&
               brushSettings().type == BrushType::Standard &&
               brushSettings().dabShape == DabShape::Ellipse &&
               !brushSettings().maskingBrush.enabled &&
               !brushRuntimeResources().brushTexture &&
               !brushRuntimeResources().brushTextureArray &&
               brushSettings().colorDynamics.isDefault() &&
               brushSettings().colorMix.isDefault();
    }

    void PaintLayerRuntime::createMesh()
    {
        m_quadMesh = std::make_unique<Mesh>();
        m_quadMesh->setName("BrushMesh");
        m_colorQuadMesh = std::make_unique<Mesh>();
        m_colorQuadMesh->setName("BrushColorMesh");
        m_colorMixQuadMesh = std::make_unique<Mesh>();
        m_colorMixQuadMesh->setName("BrushColorMixMesh");
        m_blurQuadMesh = std::make_unique<Mesh>();
        m_blurQuadMesh->setName("BrushBlurMesh");
        m_smudgeQuadMesh = std::make_unique<Mesh>();
        m_smudgeQuadMesh->setName("BrushSmudgeMesh");
        m_softMaskSegmentMesh = std::make_unique<Mesh>();
        m_softMaskSegmentMesh->setName("SoftMaskSegmentMesh");
        
        // Packed stamp layouts use fixed13.3 position pairs plus variant-only
        // parameter words to keep hot instance uploads tight.

        constexpr std::size_t coverageStride =
            packed_stamp::kCoverageStampWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> coverageAttribs{
            {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverageStride, (void*)0, 1},
            {1,
             1,
             GL_FLOAT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageSizeWord * sizeof(uint32_t)),
             1},
            {2,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageRotationPackedWord * sizeof(uint32_t)),
             1},
            {3,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageOpacityFlowWord * sizeof(uint32_t)),
             1},
            {4,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageAspectMaskScaleWord * sizeof(uint32_t)),
             1},
            {5,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageFlagsWord * sizeof(uint32_t)),
             1},
            {6,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageMaterialHardnessSoftnessWord * sizeof(uint32_t)),
             1},
            {7,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageMaterialSharpnessMaskRatioWord * sizeof(uint32_t)),
             1},
            {8,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageMaskOpacityFlowWord * sizeof(uint32_t)),
             1},
            {9,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageMaskScatterWord * sizeof(uint32_t)),
             1},
            {10,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)coverageStride,
             (void*)(packed_stamp::kCoverageMaskMirrorFlagsWord * sizeof(uint32_t)),
             1}
        };

        constexpr std::size_t softSegmentStride =
            packed_stamp::kSoftSegmentWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> softSegmentAttribs{
            {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)softSegmentStride, (void*)0, 1},
            {1,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)softSegmentStride,
             (void*)(packed_stamp::kSegmentEndPositionWord * sizeof(uint32_t)),
             1},
            {2,
             1,
             GL_FLOAT,
             GL_FALSE,
             (GLsizei)softSegmentStride,
             (void*)(packed_stamp::kSegmentStartSizeWord * sizeof(uint32_t)),
             1},
            {3,
             1,
             GL_FLOAT,
             GL_FALSE,
             (GLsizei)softSegmentStride,
             (void*)(packed_stamp::kSegmentEndSizeWord * sizeof(uint32_t)),
             1},
            {4,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)softSegmentStride,
             (void*)(packed_stamp::kSegmentStartOpacityFlowWord * sizeof(uint32_t)),
             1},
            {5,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)softSegmentStride,
             (void*)(packed_stamp::kSegmentEndOpacityFlowWord * sizeof(uint32_t)),
             1}
        };

        auto makeCommonAttribs = [](std::size_t stride) {
            return std::vector<VertexAttribute>{
            {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)0, 1},
            {1,
             1,
             GL_FLOAT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kSizeWord * sizeof(uint32_t)),
             1},
            // RotationPacked (uint) - loc 2
            {2,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kRotationPackedWord * sizeof(uint32_t)),
             1},
            // OpacityFlow (uint) - loc 3
            {3,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kOpacityFlowWord * sizeof(uint32_t)),
             1},
            // AspectMaskScale (uint) - loc 4
            {4,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kAspectMaskScaleWord * sizeof(uint32_t)),
             1},
            // PackedFlags (uint) - loc 5
            {5,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kFlagsWord * sizeof(uint32_t)),
             1},
            {6,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kMaterialHardnessSoftnessWord * sizeof(uint32_t)),
             1},
            {7,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kMaterialSharpnessMaskRatioWord * sizeof(uint32_t)),
             1},
            {8,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kMaskOpacityFlowWord * sizeof(uint32_t)),
             1},
            {9,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kMaskScatterWord * sizeof(uint32_t)),
             1},
            {10,
             1,
             GL_UNSIGNED_INT,
             GL_FALSE,
             (GLsizei)stride,
             (void*)(packed_stamp::kMaskMirrorFlagsWord * sizeof(uint32_t)),
             1},
            };
        };

        const auto appendUintAttrib = [](std::vector<VertexAttribute>& attribs,
                                         std::size_t stride,
                                         GLuint location,
                                         std::size_t word) {
            attribs.push_back({
                location,
                1,
                GL_UNSIGNED_INT,
                GL_FALSE,
                (GLsizei)stride,
                (void*)(word * sizeof(uint32_t)),
                1});
        };

        constexpr std::size_t colorStride =
            packed_stamp::kColorStampWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> colorAttribs = makeCommonAttribs(colorStride);
        appendUintAttrib(colorAttribs, colorStride, 11, packed_stamp::kPaintColorWord);

        constexpr std::size_t colorMixStride =
            packed_stamp::kColorMixStampWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> colorMixAttribs = makeCommonAttribs(colorMixStride);
        appendUintAttrib(colorMixAttribs, colorMixStride, 11, packed_stamp::kPaintColorWord);
        appendUintAttrib(colorMixAttribs, colorMixStride, 12, packed_stamp::kMixDarkenWord);

        constexpr std::size_t blurStride =
            packed_stamp::kBlurStampWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> blurAttribs = makeCommonAttribs(blurStride);
        appendUintAttrib(blurAttribs, blurStride, 11, packed_stamp::kBlurStrengthRadiusWord);

        constexpr std::size_t smudgeStride =
            packed_stamp::kSmudgeStampWordCount * sizeof(uint32_t);
        std::vector<VertexAttribute> smudgeAttribs = makeCommonAttribs(smudgeStride);
        appendUintAttrib(smudgeAttribs, smudgeStride, 11, packed_stamp::kPaintColorWord);
        appendUintAttrib(smudgeAttribs, smudgeStride, 12, packed_stamp::kSmudgePickupLengthWord);
        appendUintAttrib(smudgeAttribs, smudgeStride, 13, packed_stamp::kSmudgeRadiusBlendWord);
        appendUintAttrib(smudgeAttribs, smudgeStride, 14, packed_stamp::kStrokeDirectionWord);
        appendUintAttrib(smudgeAttribs, smudgeStride, 15, packed_stamp::kPreviousDabOffsetWord);
        
        // Initialize with empty capacity
        m_quadMesh->setInstanceData(nullptr, 0, coverageAttribs, GL_STREAM_DRAW);
        m_colorQuadMesh->setInstanceData(nullptr, 0, colorAttribs, GL_STREAM_DRAW);
        m_colorMixQuadMesh->setInstanceData(nullptr, 0, colorMixAttribs, GL_STREAM_DRAW);
        m_blurQuadMesh->setInstanceData(nullptr, 0, blurAttribs, GL_STREAM_DRAW);
        m_smudgeQuadMesh->setInstanceData(nullptr, 0, smudgeAttribs, GL_STREAM_DRAW);
        m_softMaskSegmentMesh->setInstanceData(nullptr, 0, softSegmentAttribs, GL_STREAM_DRAW);
    }

    void PaintLayerRuntime::createBrushUBO()
    {
        m_brushSettingsUBO = std::make_unique<UniformBuffer<BrushSettingsLayout>>();
        m_brushSettingsUBO->setName("BrushSettingsUBO");
    }

    #pragma endregion

    void PaintLayerRuntime::updateUBO()
    {
        m_brushSettingsUBO->update(make_brush_settings_layout(brushSettings()));
    }

    #pragma region Math

    float PaintLayerRuntime::getInputValue(InputSource src, float pressure, float speed, float tiltMag) const
    {
        switch (src) {
        case InputSource::Pressure: return pressure;
        case InputSource::Speed: return speed;
        case InputSource::Tilt: return tiltMag / 90.0f;
        case InputSource::Random: return Utilities::randomFloat();
        case InputSource::Constant: return 1.0f;
        default: return 0.0f;
        }
    }

    bool PaintLayerRuntime::updateHoverPosition(glm::vec2 position, double timestamp)
    {
        const bool had_hover_position = m_lastHoverTime > 0.0;
        const glm::vec2 previous_position = m_lastHoverPos;

        // Calculate velocity from hover movement (for pre-stroke direction)
        if (had_hover_position) {
            double dt = timestamp - m_lastHoverTime;
            if (dt > 0.001 && dt < 0.5) { // Valid time delta (not too small, not stale)
                glm::vec2 delta = position - m_lastHoverPos;
                float distance = glm::length(delta);
                if (distance > 2.0f) { // Minimum movement threshold
                    m_preStrokeVelocity = delta / static_cast<float>(dt);
                    m_hasPreStrokeVelocity = true;
                }
            }
        }
        m_lastHoverPos = position;
        m_lastHoverTime = timestamp;
        if (!had_hover_position) {
            return true;
        }
        if (!std::isfinite(position.x) ||
            !std::isfinite(position.y) ||
            !std::isfinite(previous_position.x) ||
            !std::isfinite(previous_position.y)) {
            return true;
        }
        constexpr float kHoverPreviewPositionEpsilon = 0.001f;
        return glm::length(position - previous_position) > kHoverPreviewPositionEpsilon;
    }

    static float calculateSpeed(const StrokePoint& p1, const StrokePoint& p2) {
        float dist = glm::distance(p1.position, p2.position);
        double dt = p2.timestamp - p1.timestamp;
        if (dt <= 0.0001) return 0.0f;
        return dist / static_cast<float>(dt);
    }

    static float normalizeSpeed(float speed) {
        return speed / (speed + SPEED_NORMALIZE_FACTOR);
    }

    bool PaintLayerRuntime::buildBrushTipPreview(
        const EnginePointerEvent& event,
        const PaintEditSessionContext& context,
        BrushTipPreview* out_preview)
    {
        (void)context;
        if (!out_preview || getLayerWidth() <= 0 || getLayerHeight() <= 0) {
            return false;
        }
        if (event.phase == ENGINE_POINTER_CANCEL) {
            return false;
        }

        glm::vec2 position(event.x, event.y);
        float pressure = event.pressure > 0.0f ? event.pressure : 1.0f;
        glm::vec2 tilt(event.tilt_x, event.tilt_y);
        double timestamp = event.timestamp_seconds;
        float speed = 0.0f;
        float strokeAngle = m_strokeState.hasSmoothedStrokeAngle
            ? m_strokeState.smoothedStrokeAngle
            : 0.0f;

        if (m_isDrawing && !m_strokeState.currentStroke.empty()) {
            const StrokePoint& last = m_strokeState.currentStroke.back();
            position = last.position;
            pressure = last.pressure;
            tilt = last.tilt;
            timestamp = last.timestamp;
            if (m_strokeState.currentStroke.size() >= 2u) {
                const StrokePoint& previous =
                    m_strokeState.currentStroke[m_strokeState.currentStroke.size() - 2u];
                const glm::vec2 direction = last.position - previous.position;
                if (glm::length(direction) > 0.001f) {
                    strokeAngle = std::atan2(direction.y, direction.x);
                }
                speed = normalizeSpeed(calculateSpeed(previous, last));
            } else if (m_hasPreStrokeVelocity) {
                const float rawSpeed = glm::length(m_preStrokeVelocity);
                speed = normalizeSpeed(rawSpeed);
                if (rawSpeed > 0.001f) {
                    strokeAngle = std::atan2(m_preStrokeVelocity.y, m_preStrokeVelocity.x);
                }
            }
        } else if (m_hasPreStrokeVelocity) {
            const float rawSpeed = glm::length(m_preStrokeVelocity);
            speed = normalizeSpeed(rawSpeed);
            if (rawSpeed > 0.001f) {
                strokeAngle = std::atan2(m_preStrokeVelocity.y, m_preStrokeVelocity.x);
            }
        }

        StrokePoint source_point(
            position,
            pressure,
            tilt,
            event.orientation_radians,
            event.tilt_radians,
            event.input_flags,
            timestamp);

        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();

        const BrushStampShape shape = compute_brush_stamp_shape(
            brushSettings(),
            &m_strokeState,
            position,
            pressure,
            speed,
            glm::length(tilt),
            m_strokeState.strokeTotalDistance,
            strokeAngle,
            &source_point,
            false);

        BrushTipPreview preview;
        preview.visible = true;
        preview.layer_position = shape.position;
        preview.output_position = shape.position;
        preview.output_size = std::max(1.0f, shape.size);
        preview.aspect = std::max(0.05f, shape.aspect);
        preview.rotation = shape.rotation;
        preview.layer_index = shape.layerIndex;

        if (brushRuntimeResources().brushTipOutlineTextureArray &&
            brushRuntimeResources().brushTipOutlineTextureArray->isValid()) {
            preview.outline_texture_array =
                brushRuntimeResources().brushTipOutlineTextureArray->getID();
            preview.tip_width = brushRuntimeResources().brushTipOutlineTextureArray->getWidth();
            preview.tip_height = brushRuntimeResources().brushTipOutlineTextureArray->getHeight();
            preview.tip_layers =
                brushRuntimeResources().brushTipOutlineTextureArray->getLayerCount();
        } else if (brushRuntimeResources().brushTipOutlineTexture &&
                   brushRuntimeResources().brushTipOutlineTexture->isValid()) {
            preview.outline_texture = brushRuntimeResources().brushTipOutlineTexture->getID();
            preview.tip_width = brushRuntimeResources().brushTipOutlineTexture->getWidth();
            preview.tip_height = brushRuntimeResources().brushTipOutlineTexture->getHeight();
            preview.tip_layers = 1;
        }

        *out_preview = preview;
        return true;
    }

#pragma endregion

    void PaintLayerRuntime::clear(float r, float g, float b, float a)
    {
        if (m_usesBoundedWorkspace && (!m_paintTargets.buffer_a || !m_paintTargets.buffer_b)) {
            return;
        }
        glDisable(GL_FRAMEBUFFER_SRGB);
        if (m_paintTargets.coverage_scratch) {
            GlRenderDevice::clearFramebuffer(*m_paintTargets.coverage_scratch, 0, 0, 0, 0);
        }
        if (m_paintTargets.color_scratch) {
            GlRenderDevice::clearFramebuffer(*m_paintTargets.color_scratch, 0, 0, 0, 0);
        }
        GlRenderDevice::clearFramebuffer(m_paintTargets.filter_scratch_storage, 0, 0, 0, 0);
        GlRenderDevice::clearFramebuffer(*m_paintTargets.buffer_a, r, g, b, a);
        GlRenderDevice::clearFramebuffer(*m_paintTargets.buffer_b, r, g, b, a);
        glDisable(GL_FRAMEBUFFER_SRGB);
    }

    void PaintLayerRuntime::resetStroke()
    {
        m_canvasSampleCacheValid = false;
        m_sourceDrivenRealtimeQuality = 0.0f;
        m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
        reset_stroke_state(m_strokeState, getLayerWidth(), getLayerHeight());
        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();
        m_strokeState.currentStroke.clear();
        m_strokeState.inputHistory.clear();
        if (m_paintTargets.scratch) {
            GlRenderDevice::clearFramebuffer(*m_paintTargets.scratch, 0, 0, 0, 0);
        }
    }

    void PaintLayerRuntime::beginStroke(const StrokePoint& point)
    {
        resetStroke();
        std::uint32_t stroke_seed = 2166136261u;
        const auto mix_seed = [&stroke_seed](std::uint32_t value) {
            stroke_seed ^= value;
            stroke_seed *= 16777619u;
        };
        mix_seed(static_cast<std::uint32_t>(std::lround(point.position.x * 16.0f)));
        mix_seed(static_cast<std::uint32_t>(std::lround(point.position.y * 16.0f)));
        mix_seed(static_cast<std::uint32_t>(std::lround(point.timestamp * 1000000.0)));
        m_strokeState.rngState = stroke_seed == 0u ? 0x6D2B79F5u : stroke_seed;
        m_activeStrokeTileChanges.clear();
        m_committedStrokeTileChanges.clear();

        if (m_usesBoundedWorkspace) {
            const float radius = std::max(1.0f, brushSettings().size.baseValue) * 0.5f + 8.0f;
            const RasterIntRect initial_write = rect_from_float_bounds(
                point.position - glm::vec2(radius),
                point.position + glm::vec2(radius),
                getLayerWidth(),
                getLayerHeight());
            if (!ensureWorkspaceForRect(initial_write)) {
                ENGINE_LOG("PaintLayerRuntime::beginStroke - workspace setup failed");
                return;
            }
        }

        if (!m_paintTargets.selectScratchFormat(usesColorScratch())) {
            ENGINE_LOG("PaintLayerRuntime::beginStroke - Scratch framebuffer format setup failed");
            return;
        }
        const bool sourceDrivenFilterBrush =
            brushSettings().type == BrushType::Smudge ||
            brushSettings().type == BrushType::Blur ||
            brushSettings().type == BrushType::Liquify;
        const bool liveCanvasSampleBrush =
            brushSettings().type == BrushType::Smudge ||
            brushSettings().type == BrushType::Blur;
        m_sourceDrivenRealtimeQuality = 0.0f;
        m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
        if (sourceDrivenFilterBrush && !m_paintTargets.ensureLiveSamplingTargets()) {
            ENGINE_LOG("PaintLayerRuntime::beginStroke - Live sampling framebuffer setup failed");
            return;
        }
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();
        m_strokeState.hasPreviousSmudgeDab = false;
        m_strokeState.previousSmudgeDabPos = point.position;

        GlRenderDevice::bindFramebuffer(
            *m_paintTargets.clean_source, false, GL_READ_FRAMEBUFFER);
        GlRenderDevice::bindFramebuffer(
            *m_paintTargets.work_dest, false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(0, 0, m_width, m_height,
            0, 0, m_width, m_height,
            GL_COLOR_BUFFER_BIT, GL_NEAREST);
        if (liveCanvasSampleBrush) {
            const int workspaceOffsetX =
                m_usesBoundedWorkspace ? m_workspaceRect.x : 0;
            const int workspaceOffsetY =
                m_usesBoundedWorkspace ? m_workspaceRect.y : 0;
            m_rasterPaintPass.composeCanvasSampleRect(
                m_canvasSampleUnderlay,
                0,
                0,
                m_width,
                m_height,
                workspaceOffsetX,
                workspaceOffsetY);
            m_canvasSampleCacheValid = true;
        }
        GlRenderDevice::bindDefaultFramebuffer();

        m_strokeState.filteredPos = point.position;

        m_strokeState.currentStroke.push_back(point);
        m_strokeState.lastStrokePoint = point;
        m_isDrawing = true;
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] PaintLayerRuntime::beginStroke brush='%s' type=%d smudge_mode=%d pos=(%.2f,%.2f) "
                "scratch_color=%d clean_tex=%u work_tex=%u scratch_tex=%u canvas_sample_tex=%u underlay_fbo=%u underlay_tex=%u",
                brushSettings().name.c_str(),
                static_cast<int>(brushSettings().type),
                static_cast<int>(brushSettings().smudge.mode),
                point.position.x,
                point.position.y,
                m_paintTargets.scratch_stores_color ? 1 : 0,
                m_paintTargets.clean_source && m_paintTargets.clean_source->getColorTexture()
                    ? m_paintTargets.clean_source->getColorTexture()->getID()
                    : 0,
                m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                    ? m_paintTargets.work_dest->getColorTexture()->getID()
                    : 0,
                m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                    ? m_paintTargets.scratch->getColorTexture()->getID()
                    : 0,
                m_paintTargets.canvas_sample && m_paintTargets.canvas_sample->getColorTexture()
                    ? m_paintTargets.canvas_sample->getColorTexture()->getID()
                    : 0,
                m_canvasSampleUnderlay ? m_canvasSampleUnderlay->getID() : 0,
                m_canvasSampleUnderlay && m_canvasSampleUnderlay->getColorTexture()
                    ? m_canvasSampleUnderlay->getColorTexture()->getID()
                    : 0);
        }
        if (brushSettings().dabsPerSecond > 0.0f) {
            m_strokeState.nextTimedDabTime =
                point.timestamp + (1.0 / static_cast<double>(brushSettings().dabsPerSecond));
        }

        // Force-fade rerender works only when per-stamp color does not depend on
        // live PaintLayerRuntime sampling.
        const bool hasColorMixSampling =
            std::abs(brushSettings().colorMix.darken.baseValue) > 0.001f ||
            std::abs(brushSettings().colorMix.mix.baseValue) > 0.001f ||
            brushSettings().colorMix.pressureDarken ||
            brushSettings().colorMix.pressureMix;
        const bool hasLivePaintLayerSampling =
            brushSettings().type == BrushType::Smudge ||
            brushSettings().type == BrushType::Blur ||
            brushSettings().type == BrushType::Liquify;
        const bool allowsFadeRerender = !hasColorMixSampling && !hasLivePaintLayerSampling;

        // Cache fade-out need for Conditional Single Storage optimization.
        m_strokeState.needsFadeOut = allowsFadeRerender &&
                                     ((brushSettings().sizeFade.forceFadeOut &&
                                       std::abs(brushSettings().sizeFade.end - 1.0f) > 0.001f) ||
                                      (brushSettings().opacityFade.forceFadeOut &&
                                       std::abs(brushSettings().opacityFade.end - 1.0f) > 0.001f));
        
        // For direction-driven rotation modes: defer first stamp until a tangent exists.
        if (brushSettings().rotationMode == RotationMode::StrokeDirection ||
            brushSettings().rotationMode == RotationMode::DrawingAngle) {
            m_strokeState.firstStampDeferred = true;
            m_strokeState.deferredFirstPoint = point;
        } else {
            m_strokeState.firstStampDeferred = false;
        }
    }

    void PaintLayerRuntime::continueStroke(const StrokePoint& point, float dt)
    {
        if (!m_isDrawing) {
            return;
        }

        if (brushSettings().precision.useWeightedSmoothing) {
            // Weighted Moving Average (WMA) Stabilizer
            m_strokeState.inputHistory.push_back(point);
            if (m_strokeState.inputHistory.size() > 10) { // Keep last 10 points
                m_strokeState.inputHistory.pop_front();
            }

            glm::vec2 weightedPos(0.0f);
            float totalWeight = 0.0f;
            float currentWeight = 1.0f;
            float decay = 0.8f; // Tunable decay factor

            // Iterate backwards (most recent points have highest weight)
            for (auto it = m_strokeState.inputHistory.rbegin(); it != m_strokeState.inputHistory.rend(); ++it) {
                weightedPos += it->position * currentWeight;
                totalWeight += currentWeight;
                currentWeight *= decay;
            }

            m_strokeState.filteredPos = weightedPos / totalWeight;
        } 
        else {
            // Simple Exponential Smoothing (Legacy/Fast)
            float smoothFactor = glm::clamp(brushSettings().smoothing, 0.0f, 0.95f);
            float baseAlpha = 1.0f - smoothFactor;

            if (dt <= 0.0001f) dt = 1.0f / TARGET_SMOOTHING_FPS;

            float targetDt = 1.0f / TARGET_SMOOTHING_FPS;
            float adjustedAlpha = 1.0f - std::pow(1.0f - baseAlpha, dt / targetDt);
            const float brushSize = std::max(
                1.0f,
                brushSettings().size.compute(
                    getInputValue(brushSettings().size.source, point.pressure, 0.0f, glm::length(point.tilt))));
            const float sampleDistance = glm::distance(m_strokeState.filteredPos, point.position);
            const float denseDistance = std::max(1.0f, brushSize * 0.20f);
            const float sparseDistance = std::max(denseDistance + 1.0f, brushSize * 1.25f);
            const float sparseT = glm::clamp(
                (sampleDistance - denseDistance) / (sparseDistance - denseDistance),
                0.0f,
                1.0f);
            const float spacingAlphaLimit = glm::mix(1.0f, 0.42f, sparseT);
            adjustedAlpha = std::min(adjustedAlpha, spacingAlphaLimit);

            m_strokeState.filteredPos = glm::mix(m_strokeState.filteredPos, point.position, adjustedAlpha);
        }

        StrokePoint p = point;
        p.position = m_strokeState.filteredPos;

        // === Precision: Limit Pressure Delta ===
        if (brushSettings().precision.maxPressureDelta < 1.0f && !m_strokeState.currentStroke.empty()) {
            float lastPressure = m_strokeState.currentStroke.back().pressure;
            float delta = p.pressure - lastPressure;
            float maxDelta = brushSettings().precision.maxPressureDelta;
            
            // Allow larger jumps if maxDelta is high, smooth more if low
            // Here we clamp per-event change
            if (std::abs(delta) > maxDelta) {
                p.pressure = lastPressure + glm::clamp(delta, -maxDelta, maxDelta);
            }
        }

        if (!m_strokeState.currentStroke.empty()) {
            const float moveDistance = glm::distance(m_strokeState.currentStroke.back().position, p.position);
            if (moveDistance > 0.01f) {
                m_strokeState.hasMovementSinceTimedDab = true;
            }
        }
        m_strokeState.currentStroke.push_back(p);

        // Store for airbrush mode
        m_strokeState.lastStrokePoint = p;
    }

    PaintLayerUpdateResult PaintLayerRuntime::update()
    {
        PaintLayerUpdateResult result;
        result.stroke_active = m_isDrawing;

        if (!m_isDrawing || m_strokeState.currentStroke.empty() || !isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintLayerRuntime::update skipped drawing=%d stroke_points=%zu valid=%d",
                    m_isDrawing ? 1 : 0,
                    m_strokeState.currentStroke.size(),
                    isValid() ? 1 : 0);
            }
            return result;
        }

        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();

        // Reserve memory to prevent stuttering from reallocations
        // Packed coverage or color/smudge stamp words, typical stroke = 200 stamps.
        constexpr size_t TYPICAL_STROKE_STAMPS = 200;
        const std::size_t reserveWordsPerStamp = packed_words_per_brush_stamp(
            brushSettings(),
            m_strokeState.usesSweptSoftMask,
            m_paintTargets.scratch_stores_color);
        if (m_instanceData.capacity() < TYPICAL_STROKE_STAMPS * reserveWordsPerStamp) {
            m_instanceData.reserve(TYPICAL_STROKE_STAMPS * reserveWordsPerStamp);
        }

        if (m_strokeState.lastDrawnIndex >= m_strokeState.currentStroke.size()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintLayerRuntime::update skipped no-new-points last_drawn=%zu stroke_points=%zu",
                    m_strokeState.lastDrawnIndex,
                    m_strokeState.currentStroke.size());
            }
            return result;
        }

        m_instanceData.clear();

        // === Airbrush Mode: Emit extra stamps when stationary ===
        if ((brushSettings().airbrush.enabled || brushSettings().dabsPerSecond > 0.0f) &&
            m_strokeState.currentStroke.size() > 0) {
            emit_timed_dab_if_due(
                brushSettings(),
                m_strokeState,
                m_strokeState.lastStrokePoint.timestamp,
                m_instanceData);
        }

        // First point stamp handling
        if (m_strokeState.lastDrawnIndex == 0 && !m_strokeState.currentStroke.empty()) {
            if (m_strokeState.firstStampDeferred) {
                // Wait for 3+ points to get accurate direction using Catmull-Rom tangent
                // This matches how subsequent stamps calculate their direction
                if (m_strokeState.currentStroke.size() >= 3) {
                    // Use Catmull-Rom tangent at t=0 for consistency with rest of stroke
                    const auto& p0 = m_strokeState.currentStroke[0];
                    const auto& p2 = m_strokeState.currentStroke[1];
                    glm::vec2 tangent = 0.5f * (p2.position - p0.position);
                    
                    // If tangent is too small, use direction to next point as fallback
                    if (glm::length(tangent) < 0.5f) {
                        tangent = p2.position - p0.position;
                    }
                    
                    if (glm::length(tangent) > 0.5f) {
                        float strokeAngle = std::atan2(tangent.y, tangent.x);
                        
                        float currentSpeed = 0.0f;
                        if (m_strokeState.currentStroke.size() > 1) {
                            currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                        }

                        emit_brush_stamp(
                            brushSettings(),
                            m_strokeState,
                            m_instanceData,
                            m_strokeState.deferredFirstPoint.position,
                            m_strokeState.deferredFirstPoint.pressure,
                            currentSpeed,
                            glm::length(m_strokeState.deferredFirstPoint.tilt),
                            0.0f,
                            strokeAngle,
                            &m_strokeState.deferredFirstPoint);
                        m_strokeState.firstStampDeferred = false;
                    }
                }
                else if (m_strokeState.currentStroke.size() >= 2) {
                    // Fallback for 2 points: check if we have enough distance
                    glm::vec2 direction = m_strokeState.currentStroke[1].position - m_strokeState.currentStroke[0].position;
                    float dist = glm::length(direction);
                    // Require more distance for accuracy when we only have 2 points
                    if (dist > 5.0f) {
                        float strokeAngle = std::atan2(direction.y, direction.x);
                        
                        float currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));

                        emit_brush_stamp(
                            brushSettings(),
                            m_strokeState,
                            m_instanceData,
                            m_strokeState.deferredFirstPoint.position,
                            m_strokeState.deferredFirstPoint.pressure,
                            currentSpeed,
                            glm::length(m_strokeState.deferredFirstPoint.tilt),
                            0.0f,
                            strokeAngle,
                            &m_strokeState.deferredFirstPoint);
                        m_strokeState.firstStampDeferred = false;
                    }
                }
                if (m_strokeState.firstStampDeferred && m_strokeState.finishingStroke) {
                    glm::vec2 direction(1.0f, 0.0f);
                    float currentSpeed = 0.0f;
                    if (m_strokeState.currentStroke.size() >= 2) {
                        direction = m_strokeState.currentStroke[1].position - m_strokeState.currentStroke[0].position;
                        currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                    }
                    if (glm::length(direction) < 0.5f) {
                        direction = glm::vec2(1.0f, 0.0f);
                    }
                    float strokeAngle = std::atan2(direction.y, direction.x);
                    emit_brush_stamp(
                        brushSettings(),
                        m_strokeState,
                        m_instanceData,
                        m_strokeState.deferredFirstPoint.position,
                        m_strokeState.deferredFirstPoint.pressure,
                        currentSpeed,
                        glm::length(m_strokeState.deferredFirstPoint.tilt),
                        0.0f,
                        strokeAngle,
                        &m_strokeState.deferredFirstPoint);
                    m_strokeState.firstStampDeferred = false;
                }
            } else {
                // Not deferred - render immediately (non-StrokeDirection modes)
                const auto& p = m_strokeState.currentStroke[0];
                float currentSpeed = 0.0f;
                if (m_strokeState.currentStroke.size() > 1) {
                    currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                }
                emit_brush_stamp(
                    brushSettings(),
                    m_strokeState,
                    m_instanceData,
                    p.position,
                    p.pressure,
                    currentSpeed,
                    glm::length(p.tilt),
                    0.0f,
                    0.0f,
                    &p);
            }
        }

        size_t strokeSize = m_strokeState.currentStroke.size();
        size_t startIndex = (m_strokeState.lastDrawnIndex == 0) ? 0 : m_strokeState.lastDrawnIndex - 1;

        size_t limit = strokeSize - 1;
        if (m_isDrawing && !m_strokeState.finishingStroke && strokeSize > 2) {
            limit = strokeSize - 2;
        }

        bool skipSegments = false;
        if (limit <= startIndex) {
            const bool hasPendingStampData =
                !m_instanceData.empty() ||
                (m_strokeState.needsFadeOut &&
                 m_strokeState.lastRenderedStamp < m_strokeState.strokeStamps.size());
            if (!hasPendingStampData) {
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] PaintLayerRuntime::update skipped no-pending-stamps start=%zu limit=%zu stroke_points=%zu first_deferred=%d finishing=%d",
                        startIndex,
                        limit,
                        m_strokeState.currentStroke.size(),
                        m_strokeState.firstStampDeferred ? 1 : 0,
                        m_strokeState.finishingStroke ? 1 : 0);
                }
                return result;
            }
            skipSegments = true;
        }

        if (!skipSegments) {
            for (size_t i = startIndex; i < limit; ++i) {

            size_t i0 = (i > 0) ? i - 1 : 0;
            size_t i1 = i;
            size_t i2 = i + 1;
            size_t i3 = (i + 2 < strokeSize) ? i + 2 : strokeSize - 1;

            const auto& p0 = m_strokeState.currentStroke[i0];
            const auto& p1 = m_strokeState.currentStroke[i1];
            const auto& p2 = m_strokeState.currentStroke[i2];
            const auto& p3 = m_strokeState.currentStroke[i3];
            sample_stroke_segment_catmull_rom(
                brushSettings(),
                m_strokeState,
                p0,
                p1,
                p2,
                p3,
                m_instanceData);
            }
        }
        // === Fade-out mode: Generate packed instance data from strokeStamps ===
        if (m_strokeState.needsFadeOut &&
            m_strokeState.lastRenderedStamp < m_strokeState.strokeStamps.size()) {
            for (size_t i = m_strokeState.lastRenderedStamp;
                 i < m_strokeState.strokeStamps.size();
                 ++i) {
                const auto& s = m_strokeState.strokeStamps[i];
                if (m_strokeState.usesSweptSoftMask) {
                    const auto& start = (i > 0) ? m_strokeState.strokeStamps[i - 1] : s;
                    append_packed_soft_segment(
                        m_instanceData,
                        start.position,
                        s.position,
                        start.size,
                        s.size,
                        start.opacity,
                        start.flow,
                        s.opacity,
                        s.flow);
                } else if (m_paintTargets.scratch_stores_color) {
                    append_packed_brush_stamp_for_settings(
                        m_instanceData,
                        brushSettings(),
                        s,
                        s.size,
                        s.opacity);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        s.position, s.size,
                        s.rotation, s.maskRotation,
                        s.opacity, s.flow,
                        s.aspect, s.maskScale,
                        s.layerIndex, s.maskLayerIndex,
                        s.flipH, s.flipV,
                        s.hardness, s.softness, s.sharpness,
                        s.maskOpacity, s.maskFlow, s.maskRatio,
                        s.maskScatter, s.maskFlipH, s.maskFlipV,
                        s.seed);
                }
            }
            m_strokeState.lastRenderedStamp = m_strokeState.strokeStamps.size();
        }

        const bool sweptSoftMask = m_strokeState.usesSweptSoftMask;
        const std::size_t wordsPerStamp = packed_words_per_brush_stamp(
            brushSettings(),
            sweptSoftMask,
            m_paintTargets.scratch_stores_color);
        int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] PaintLayerRuntime::update stamps instances=%d words=%zu words_per_stamp=%zu stroke_points=%zu "
                "last_drawn=%zu start=%zu limit=%zu dirty=(%.1f,%.1f)-(%.1f,%.1f) scratch_color=%d swept=%d brush='%s'",
                totalInstances,
                m_instanceData.size(),
                wordsPerStamp,
                m_strokeState.currentStroke.size(),
                m_strokeState.lastDrawnIndex,
                startIndex,
                limit,
                m_strokeState.dirtyMin.x,
                m_strokeState.dirtyMin.y,
                m_strokeState.dirtyMax.x,
                m_strokeState.dirtyMax.y,
                m_paintTargets.scratch_stores_color ? 1 : 0,
                sweptSoftMask ? 1 : 0,
                brushSettings().name.c_str());
        }

        if (totalInstances > 0) {
            // Use incremental dirty rect (calculated in emitStamp) instead of post-render loop
            RasterIntRect layer_dirty = rect_from_packed_instances(
                m_instanceData,
                wordsPerStamp,
                sweptSoftMask,
                brushSettings(),
                getLayerWidth(),
                getLayerHeight());
            if (raster_rect_empty(layer_dirty)) {
                layer_dirty = rect_from_float_bounds(
                    m_strokeState.dirtyMin,
                    m_strokeState.dirtyMax,
                    getLayerWidth(),
                    getLayerHeight());
            }
            if (m_usesBoundedWorkspace) {
                RasterIntRect workspace_rect = workspaceRectForWriteRect(layer_dirty);
                if (samplesPaintLayerColor()) {
                    const RasterIntRect source_sampling_rect =
                        source_sampling_rect_from_packed_instances(
                            m_instanceData,
                            wordsPerStamp,
                            sweptSoftMask,
                            brushSettings(),
                            getLayerWidth(),
                            getLayerHeight());
                    if (!raster_rect_empty(source_sampling_rect)) {
                        workspace_rect = align_rect_to_tiles(
                            source_sampling_rect,
                            getLayerWidth(),
                            getLayerHeight());
                    }
                }
                if (raster_rect_empty(workspace_rect) ||
                    ((!m_paintTargets.clean_source ||
                      !m_paintTargets.clean_source->isValid() ||
                      !rect_contains(m_workspaceRect, workspace_rect)) &&
                     !rebuildWorkspace(workspace_rect))) {
                    ENGINE_LOG("PaintLayerRuntime::update - failed to prepare bounded workspace");
                    return result;
                }
            }
            if (!m_paintTargets.scratch) {
                ENGINE_LOG("PaintLayerRuntime::update - missing scratch target");
                return result;
            }
            GlRenderDevice::bindFramebuffer(*m_paintTargets.scratch);
            const glm::vec2 instance_translation = m_usesBoundedWorkspace
                ? glm::vec2(
                    static_cast<float>(m_workspaceRect.x),
                    static_cast<float>(m_workspaceRect.y))
                : glm::vec2(0.0f);
            m_rasterPaintPass.setInstanceTranslation(instance_translation);
            int scX = layer_dirty.x - (m_usesBoundedWorkspace ? m_workspaceRect.x : 0);
            int scY = layer_dirty.y - (m_usesBoundedWorkspace ? m_workspaceRect.y : 0);
            int scW = layer_dirty.width;
            int scH = layer_dirty.height;
            result.dirty_rect = layer_dirty;
            result.changed_tiles =
                raster_tiles_for_rect(result.dirty_rect, getLayerWidth(), getLayerHeight());
            const std::uint32_t* draw_words = m_instanceData.data();

            if (samplesPaintLayerColor()) {
                const bool sourceDrivenFilterBrush =
                    brushSettings().type == BrushType::Smudge ||
                    brushSettings().type == BrushType::Blur ||
                    brushSettings().type == BrushType::Liquify;
                const bool liveCanvasSampleBrush =
                    brushSettings().type == BrushType::Smudge ||
                    brushSettings().type == BrushType::Blur;
                const RasterIntRect workspace_bounds{0, 0, m_width, m_height};
                if (sourceDrivenFilterBrush) {
                    // Shader uniform is a fast-preview flag: 0 = HQ, 1 = cheap realtime kernel.
                    float previewQuality = 0.0f;
                    if (!m_strokeState.finishingStroke &&
                        m_strokeState.currentStroke.size() >= 2u) {
                        const StrokePoint& previous =
                            m_strokeState.currentStroke[m_strokeState.currentStroke.size() - 2u];
                        const StrokePoint& last = m_strokeState.currentStroke.back();
                        const float normalizedSpeed =
                            normalizeSpeed(calculateSpeed(previous, last));
                        constexpr float kFastPreviewEnterSpeed = 0.53f;
                        constexpr float kFastPreviewExitSpeed = 0.40f;
                        const bool wasFastPreview = m_sourceDrivenRealtimeQuality > 0.5f;
                        const bool useFastPreview = wasFastPreview
                            ? normalizedSpeed > kFastPreviewExitSpeed
                            : normalizedSpeed > kFastPreviewEnterSpeed;
                        previewQuality = useFastPreview ? 1.0f : 0.0f;
                    }
                    m_sourceDrivenRealtimeQuality = previewQuality;
                    m_rasterPaintPass.setSourceDrivenRealtimeQuality(previewQuality);
                    if (liveCanvasSampleBrush && !m_canvasSampleCacheValid) {
                        const int workspaceOffsetX =
                            m_usesBoundedWorkspace ? m_workspaceRect.x : 0;
                        const int workspaceOffsetY =
                            m_usesBoundedWorkspace ? m_workspaceRect.y : 0;
                        m_rasterPaintPass.composeCanvasSampleRect(
                            m_canvasSampleUnderlay,
                            0,
                            0,
                            m_width,
                            m_height,
                            workspaceOffsetX,
                            workspaceOffsetY);
                        m_canvasSampleCacheValid = true;
                    }
                    updateUBO();
                } else {
                    m_sourceDrivenRealtimeQuality = 0.0f;
                    m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
                }
                for (int i = 0; i < totalInstances; ++i) {
                    const uint32_t* stampData =
                        draw_words + static_cast<std::size_t>(i) * wordsPerStamp;
                    float stampX = 0.0f;
                    float stampY = 0.0f;
                    float stampSize = 0.0f;
                    const glm::vec2 stampPos = Utilities::unpackFixed13_3s(stampData[0]);
                    stampX = stampPos.x - instance_translation.x;
                    stampY = stampPos.y - instance_translation.y;
                    std::memcpy(&stampSize, stampData + packed_stamp::kSizeWord, sizeof(float));

                    const float stampRadius = stamp_write_radius_px(
                        brushSettings(),
                        stampData,
                        stampSize);
                    const int stampScX = std::max(0, static_cast<int>(std::floor(stampX - stampRadius)));
                    const int stampScY = std::max(0, static_cast<int>(std::floor(stampY - stampRadius)));
                    const int stampScMaxX = std::min(m_width, static_cast<int>(std::ceil(stampX + stampRadius)));
                    const int stampScMaxY = std::min(m_height, static_cast<int>(std::ceil(stampY + stampRadius)));
                    const int stampScW = stampScMaxX - stampScX;
                    const int stampScH = stampScMaxY - stampScY;
                    if (stampScW <= 0 || stampScH <= 0) {
                        continue;
                    }

                    if (!sourceDrivenFilterBrush) {
                        m_rasterPaintPass.clearScratchRect(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH);
                    }
                    if (sourceDrivenFilterBrush) {
                        m_rasterPaintPass.clearFilterScratchRect(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH);
                        GlRenderDevice::bindFramebuffer(
                            m_paintTargets.filter_scratch_storage);
                    }
                    if (!sourceDrivenFilterBrush) {
                        updateUBO();
                    }
                    m_rasterPaintPass.renderBrushInstances(
                        stampData,
                        wordsPerStamp,
                        1,
                        m_projection,
                        brushSettings());
                    render_debug_log_texture_summary(
                        "scratch after stamp",
                        m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                            ? m_paintTargets.scratch->getColorTexture()->getID()
                            : 0,
                        m_width,
                        m_height);
                    if (sourceDrivenFilterBrush) {
                        m_rasterPaintPass.applyFilterScratchToWorkViaTemp(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH,
                            brushSettings());
                        render_debug_log_texture_summary(
                            "live_next after source-driven composite",
                            m_paintTargets.live_next && m_paintTargets.live_next->getColorTexture()
                                ? m_paintTargets.live_next->getColorTexture()->getID()
                                : 0,
                            m_width,
                            m_height);
                        if (liveCanvasSampleBrush) {
                            const int workspaceOffsetX =
                                m_usesBoundedWorkspace ? m_workspaceRect.x : 0;
                            const int workspaceOffsetY =
                                m_usesBoundedWorkspace ? m_workspaceRect.y : 0;
                            RasterIntRect refreshLocal = raster_rect_intersection(
                                RasterIntRect{stampScX, stampScY, stampScW, stampScH},
                                workspace_bounds);
                            if (!raster_rect_empty(refreshLocal)) {
                                m_rasterPaintPass.composeCanvasSampleRect(
                                    m_canvasSampleUnderlay,
                                    refreshLocal.x,
                                    refreshLocal.y,
                                    refreshLocal.width,
                                    refreshLocal.height,
                                    refreshLocal.x + workspaceOffsetX,
                                    refreshLocal.y + workspaceOffsetY);
                            }
                        }
                    } else {
                        m_rasterPaintPass.compositeToCanvas(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH,
                            brushSettings());
                        render_debug_log_texture_summary(
                            "work_dest after color-mix composite",
                            m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                                ? m_paintTargets.work_dest->getColorTexture()->getID()
                                : 0,
                            m_width,
                            m_height);
                    }
                }
            } else {
                if (sweptSoftMask) {
                    updateUBO();
                    m_rasterPaintPass.renderSoftMaskSegments(
                        draw_words,
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        brushSettings());
                } else {
                    updateUBO();
                    m_rasterPaintPass.renderBrushInstances(
                        draw_words,
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        brushSettings());
                }
                render_debug_log_texture_summary(
                    "scratch after batched stamp",
                    m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                        ? m_paintTargets.scratch->getColorTexture()->getID()
                        : 0,
                    m_width,
                    m_height);
                m_rasterPaintPass.compositeToCanvas(scX, scY, scW, scH, brushSettings());
                render_debug_log_texture_summary(
                    "work_dest after batched composite",
                    m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                        ? m_paintTargets.work_dest->getColorTexture()->getID()
                        : 0,
                    m_width,
                    m_height);
            }

            GlRenderDevice::bindDefaultFramebuffer();
            render_debug_log_gl_errors("PaintLayerRuntime::update paint/composite");
            if (m_usesBoundedWorkspace &&
                !flushWorkspaceDirtyRect(layer_dirty, &result)) {
                ENGINE_LOG("PaintLayerRuntime::update - failed to flush bounded workspace");
                return result;
            }
            result.painted = true;
        }

        m_strokeState.lastDrawnIndex = limit + 1;
        return result;
    }

    void PaintLayerRuntime::endStroke()
    {
        if (!m_isDrawing) return;

        m_strokeState.finishingStroke = true;
        update(); // Process any remaining points
        m_strokeState.finishingStroke = false;

        // Apply retroactive end fade if Force Fade Out is enabled
        bool needsSizeFade = brushSettings().sizeFade.forceFadeOut &&
                              std::abs(brushSettings().sizeFade.end - 1.0f) > 0.001f;
        bool needsOpacityFade = brushSettings().opacityFade.forceFadeOut &&
                                 std::abs(brushSettings().opacityFade.end - 1.0f) > 0.001f;

        if (m_strokeState.needsFadeOut &&
            (needsSizeFade || needsOpacityFade) &&
            !m_strokeState.strokeStamps.empty()) {
            float totalDistance = m_strokeState.strokeTotalDistance;
            RasterIntRect fade_dirty = rect_from_float_bounds(
                m_strokeState.dirtyMin,
                m_strokeState.dirtyMax,
                getLayerWidth(),
                getLayerHeight());
            if (m_usesBoundedWorkspace && !ensureWorkspaceForRect(fade_dirty)) {
                ENGINE_LOG("PaintLayerRuntime::endStroke - failed to prepare fade workspace");
                m_isDrawing = false;
                resetStroke();
                return;
            }

            GlRenderDevice::clearFramebuffer(*m_paintTargets.scratch, 0, 0, 0, 0);
            GlRenderDevice::bindFramebuffer(*m_paintTargets.scratch);

            // Rebuild packed instance data with end fade applied
            m_instanceData.clear();
            const bool sweptSoftMask = usesSweptSoftMask();
            const std::size_t reserveWordsPerStamp = packed_words_per_brush_stamp(
                brushSettings(),
                sweptSoftMask,
                m_paintTargets.scratch_stores_color);
            m_instanceData.reserve(m_strokeState.strokeStamps.size() * reserveWordsPerStamp);

            // Use base brush size for proportional fade zone calculation
            float brushBaseSize = brushSettings().size.baseValue;
            bool hasPreviousSoftSegment = false;
            glm::vec2 previousSoftPos(0.0f);
            float previousSoftSize = 1.0f;
            float previousSoftOpacity = 1.0f;
            float previousSoftFlow = 1.0f;
            
            for (const auto& stamp : m_strokeState.strokeStamps) {
                // Compute end fade multipliers
                float sizeFadeMult = needsSizeFade
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, brushSettings().sizeFade, brushBaseSize)
                    : 1.0f;
                float opacityFadeMult = needsOpacityFade
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, brushSettings().opacityFade, brushBaseSize)
                    : 1.0f;
                const float fadedSize = stamp.size * sizeFadeMult;
                const float fadedOpacity = stamp.opacity * opacityFadeMult;

                if (sweptSoftMask) {
                    append_packed_soft_segment(
                        m_instanceData,
                        hasPreviousSoftSegment ? previousSoftPos : stamp.position,
                        stamp.position,
                        hasPreviousSoftSegment ? previousSoftSize : fadedSize,
                        fadedSize,
                        hasPreviousSoftSegment ? previousSoftOpacity : fadedOpacity,
                        hasPreviousSoftSegment ? previousSoftFlow : stamp.flow,
                        fadedOpacity,
                        stamp.flow);
                    previousSoftPos = stamp.position;
                    previousSoftSize = fadedSize;
                    previousSoftOpacity = fadedOpacity;
                    previousSoftFlow = stamp.flow;
                    hasPreviousSoftSegment = true;
                } else if (m_paintTargets.scratch_stores_color) {
                    append_packed_brush_stamp_for_settings(
                        m_instanceData,
                        brushSettings(),
                        stamp,
                        fadedSize,
                        fadedOpacity);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        stamp.position, fadedSize,
                        stamp.rotation, stamp.maskRotation,
                        fadedOpacity, stamp.flow,
                        stamp.aspect, stamp.maskScale,
                        stamp.layerIndex, stamp.maskLayerIndex,
                        stamp.flipH, stamp.flipV,
                        stamp.hardness, stamp.softness, stamp.sharpness,
                        stamp.maskOpacity, stamp.maskFlow, stamp.maskRatio,
                        stamp.maskScatter, stamp.maskFlipH, stamp.maskFlipV,
                        stamp.seed);
                }
            }

            const std::size_t wordsPerStamp = packed_words_per_brush_stamp(
                brushSettings(),
                sweptSoftMask,
                m_paintTargets.scratch_stores_color);
            int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

            if (totalInstances > 0) {
                const glm::vec2 instance_translation = m_usesBoundedWorkspace
                    ? glm::vec2(
                        static_cast<float>(m_workspaceRect.x),
                        static_cast<float>(m_workspaceRect.y))
                    : glm::vec2(0.0f);
                m_rasterPaintPass.setInstanceTranslation(instance_translation);
                if (sweptSoftMask) {
                    updateUBO();
                    m_rasterPaintPass.renderSoftMaskSegments(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        brushSettings());
                } else {
                    updateUBO();
                    m_rasterPaintPass.renderBrushInstances(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        brushSettings());
                }

                const int sc_x = fade_dirty.x - (m_usesBoundedWorkspace ? m_workspaceRect.x : 0);
                const int sc_y = fade_dirty.y - (m_usesBoundedWorkspace ? m_workspaceRect.y : 0);
                m_rasterPaintPass.compositeToCanvas(
                    sc_x,
                    sc_y,
                    fade_dirty.width,
                    fade_dirty.height,
                    brushSettings());
                if (m_usesBoundedWorkspace) {
                    PaintLayerUpdateResult ignored;
                    (void)flushWorkspaceDirtyRect(fade_dirty, &ignored);
                }
            }
        }

        m_paintTargets.swapCanvasPingPong();
        if (!finalizeStrokeTileHistory()) {
            ENGINE_LOG("PaintLayerRuntime::endStroke - failed to finalize tile undo history");
        }

        m_isDrawing = false;

        resetStroke();

        GlRenderDevice::bindDefaultFramebuffer();

#ifdef PLATFORM_ANDROID
        // Proactive backup: On Android, context loss can happen at any time
        // (not just when going to background). Keep a fresh backup after each stroke
        // so we can restore if context is lost unexpectedly.
        backup();
#endif
    }

    void PaintLayerRuntime::onResourcesRecreated()
    {
        ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Restoring PaintLayerRuntime state after context loss...");

        if (m_usesBoundedWorkspace) {
            TiledRasterRuntime* canonical = m_canonicalRuntime;
            const int layer_width = m_layerWidth;
            const int layer_height = m_layerHeight;
            if (!initializeLayerWorkspace(layer_width, layer_height)) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate bounded workspace resources");
            }
            m_canonicalRuntime = canonical;
            return;
        }

        if (!m_paintTargets.recreate(m_width, m_height)) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate raster paint targets");
            return;
        }
        if (!m_brushPrograms.recreate()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate brush program set");
            return;
        }
        createMesh();
        createBrushUBO();
        if (!loadNoiseMap()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to reload noise map");
            return;
        }
        if (!reloadBrushRuntimeResources()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to reload brush runtime resources");
            return;
        }
        if (!initializeRasterPaintPassResources()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to rewire raster paint pass resources");
            return;
        }

        updateUBO();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();

        // Restore PaintLayerRuntime content from backup
        if (m_backupValid && !m_backupPixels.empty()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Restoring content from backup (%zu floats)...", m_backupPixels.size());
            
            if (m_paintTargets.clean_source && m_paintTargets.clean_source->getColorTexture()) {
                m_paintTargets.clean_source->getColorTexture()->update(m_backupPixels.data(), 0, 0, m_width, m_height);
            }
            
            glFinish();
            
            GLenum error = glGetError();
            if (error != GL_NO_ERROR) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - WARNING: Error during content restore: 0x%x", error);
                clear();
            } else {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Content restored successfully");
            }
        } else {
            if (!m_backupPixels.empty()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Backup exists but marked invalid, clearing PaintLayerRuntime");
            } else {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - No backup available, clearing PaintLayerRuntime");
            }
            clear();
        }

        // Reset GL State for brush rendering
        setupBrushBlendState();

        ENGINE_LOG("PaintLayerRuntime restoration complete");
    }

    void PaintLayerRuntime::releaseGpuResourcesForContextLoss()
    {
        m_rasterPaintPass.shutdown();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_quadMesh.reset();
        m_colorQuadMesh.reset();
        m_colorMixQuadMesh.reset();
        m_blurQuadMesh.reset();
        m_smudgeQuadMesh.reset();
        m_softMaskSegmentMesh.reset();
        m_brushSettingsUBO.reset();
        m_noiseMap.reset();
        if (m_brushToolState == m_ownedBrushToolState.get()) {
            brushToolState().releaseGpuResourcesForContextLoss();
        }
        m_brushDrawCache.invalidate();
    }

    bool PaintLayerRuntime::exportSrgbRgba8(std::vector<std::uint8_t>* out_pixels) const
    {
        if (!out_pixels) {
            return false;
        }
        out_pixels->clear();
        if (m_usesBoundedWorkspace && m_canonicalRuntime) {
            return m_canonicalRuntime->exportSrgbRgba8(out_pixels);
        }
        if (!isValid()) {
            return false;
        }
        if (m_width <= 0 || m_height <= 0) {
            return false;
        }

        std::vector<float> linear_pixels =
            readLinearPaintLayerPixels(m_paintTargets.clean_source, m_width, m_height);
        if (linear_pixels.empty()) {
            return false;
        }

        *out_pixels = linearFloatsToSrgbBytes(linear_pixels.data(), m_width, m_height);
        if (out_pixels->empty()) {
            return false;
        }
        flip_rows_rgba8(out_pixels, m_width, m_height);
        return true;
    }

    bool PaintLayerRuntime::importSrgbRgba8(
        const std::uint8_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom)
    {
        if (!pixels || width <= 0 || height <= 0) {
            return false;
        }

        const std::size_t width_size = static_cast<std::size_t>(width);
        const std::size_t height_size = static_cast<std::size_t>(height);
        if (width_size > (std::numeric_limits<std::size_t>::max() / 4u)) {
            return false;
        }
        const std::size_t total_size = width_size * height_size * 4u;
        std::vector<std::uint8_t> pixel_copy(total_size);
        std::memcpy(pixel_copy.data(), pixels, total_size);
        if (pixels_top_to_bottom) {
            flip_rows_rgba8(&pixel_copy, width, height);
        }

        if (!initialize(width, height)) {
            return false;
        }
        std::vector<float> linear_pixels =
            srgbBytesToLinearFloats(pixel_copy.data(), width, height);
        m_paintTargets.clean_source->getColorTexture()->update(
            linear_pixels.data(),
            0,
            0,
            width,
            height);
        return true;
    }

    int PaintLayerRuntime::applyBrushSettings(const BrushSettings& settings)
    {
        const int status = brushToolState().applySettings(settings);
        if (status != 0) {
            return status;
        }
        return refreshBrushToolState() ? 0 : 2;
    }

    bool PaintLayerRuntime::setBrushToolState(BrushToolState* brush_tool_state)
    {
        if (!brush_tool_state) {
            if (!m_ownedBrushToolState) {
                m_ownedBrushToolState = std::make_unique<BrushToolState>();
            }
            brush_tool_state = m_ownedBrushToolState.get();
        }
        m_brushToolState = brush_tool_state;
        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_rasterPaintPass.setBrushRuntimeResources(&brushRuntimeResources());
        return refreshBrushToolState();
    }

    bool PaintLayerRuntime::refreshBrushToolState()
    {
        if (!m_brushToolState) {
            return setBrushToolState(nullptr);
        }
        m_strokeState.runtimeResources = &brushRuntimeResources();
        m_rasterPaintPass.setBrushRuntimeResources(&brushRuntimeResources());
        if (m_brushSettingsUBO) {
            updateUBO();
        }
        if (m_brushSettingsUBO && m_quadMesh && m_quadMesh->isValid() &&
            !rebuildBrushTipOutlineCache(brushRuntimeResources(), brushSettings())) {
            return false;
        }
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        return true;
    }

    BrushToolState& PaintLayerRuntime::brushToolState()
    {
        if (!m_brushToolState) {
            if (!m_ownedBrushToolState) {
                m_ownedBrushToolState = std::make_unique<BrushToolState>();
            }
            m_brushToolState = m_ownedBrushToolState.get();
        }
        return *m_brushToolState;
    }

    const BrushToolState& PaintLayerRuntime::brushToolState() const
    {
        return const_cast<PaintLayerRuntime*>(this)->brushToolState();
    }

    const BrushSettings& PaintLayerRuntime::brushSettings() const
    {
        return brushToolState().settings();
    }

    BrushRuntimeResources& PaintLayerRuntime::brushRuntimeResources()
    {
        return brushToolState().resources();
    }

    const BrushRuntimeResources& PaintLayerRuntime::brushRuntimeResources() const
    {
        return brushToolState().resources();
    }

    void PaintLayerRuntime::setCanvasSampleUnderlay(const Framebuffer* underlay)
    {
        m_canvasSampleUnderlay = underlay;
        m_canvasSampleCacheValid = false;
    }

    void PaintLayerRuntime::clearCanvasSampleUnderlay()
    {
        m_canvasSampleUnderlay = nullptr;
        m_canvasSampleCacheValid = false;
    }

    void PaintLayerRuntime::backup()
    {
        if (!m_paintTargets.clean_source || !m_paintTargets.clean_source->isValid()) {
            ENGINE_LOG("PaintLayerRuntime::backup - No valid source to backup from");
            return;
        }

        const Texture* texture = m_paintTargets.clean_source->getColorTexture();
        if (!texture || !texture->isValid()) {
            ENGINE_LOG("PaintLayerRuntime::backup - No valid PaintLayerRuntime texture to read");
            return;
        }

        m_backupPixels = readLinearPaintLayerPixels(m_paintTargets.clean_source, m_width, m_height);
        if (m_backupPixels.empty()) {
            ENGINE_LOG("PaintLayerRuntime::backup - Texture readback failed, backup may be invalid");
            return;
        }

        m_backupValid = true;
        ENGINE_LOG("PaintLayerRuntime backed up to RAM (%zu floats)", m_backupPixels.size());
    }
} // namespace AnimationAPP

