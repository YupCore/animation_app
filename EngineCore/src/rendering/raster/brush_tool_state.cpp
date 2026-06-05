#include "rendering/raster/brush_tool_state.h"

#include "brush_engine/brush_preset_store.h"
#include "brush_engine/stamp_packing.h"
#include "io/media_decoder.h"
#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/brush_program_set.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/gl/uniform_buffer.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <cstring>
#include <gtc/matrix_transform.hpp>
#include <gtc/type_ptr.hpp>
#include <queue>
#include <utility>

namespace AnimationAPP {

namespace {

void coverage_to_outline(
    const std::uint8_t* coverage,
    int width,
    int height,
    std::vector<std::uint8_t>& outline) {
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

void clear_brush_tip_outline_cache(BrushRuntimeResources& runtime) {
    runtime.brushTipOutlineTexture.reset();
    runtime.brushTipOutlineTextureArray.reset();
}

bool create_outline_texture(
    const char* name,
    int width,
    int height,
    const std::vector<std::uint8_t>& outline,
    std::shared_ptr<Texture>& out_texture) {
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
    std::shared_ptr<Texture>& out_texture_array) {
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
    const BrushRuntimeResources& runtime) {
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

} // namespace

BrushToolState::BrushToolState()
    : m_settings(make_default_brush_settings()) {}

bool BrushToolState::setBakeContext(
    BrushProgramSet* programs,
    UniformBuffer<BrushSettingsLayout>* brush_settings_ubo,
    Mesh* quad_mesh) {
    m_programs = programs;
    m_brushSettingsUbo = brush_settings_ubo;
    m_quadMesh = quad_mesh;
    if (!ensureDerivedGpuResources()) {
        ENGINE_LOG_ERROR(
            "BrushToolState::setBakeContext - failed to prepare derived GPU resources programs=%p ubo=%p quad=%p brushTipURI=%s maskURI=%s",
            static_cast<void*>(programs),
            static_cast<void*>(brush_settings_ubo),
            static_cast<void*>(quad_mesh),
            m_settings.brushTipURI.c_str(),
            m_settings.maskURI.c_str());
        return false;
    }
    return true;
}

int BrushToolState::applySettings(const BrushSettings& settings) {
    const std::string previous_brush_tip_uri = m_settings.brushTipURI;
    const std::string previous_mask_uri = m_settings.maskURI;
    BrushRuntimeResources next_runtime = m_resources;

    if (settings.brushTipURI.empty()) {
        clear_main_brush_runtime_resources(next_runtime);
    } else if (settings.brushTipURI == previous_brush_tip_uri &&
               (next_runtime.brushTexture || next_runtime.brushTextureArray)) {
        // Keep existing derived GPU resources.
    } else {
        BrushRuntimeResources candidate = next_runtime;
        if (!load_main_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        next_runtime = std::move(candidate);
    }

    if (settings.maskURI.empty()) {
        clear_mask_brush_runtime_resources(next_runtime);
    } else if (settings.maskURI == previous_mask_uri &&
               (next_runtime.maskTexture || next_runtime.maskTextureArray)) {
        next_runtime.maskLayerSelection = settings.maskingBrush.maskLayerSelection;
    } else {
        BrushRuntimeResources candidate = next_runtime;
        if (!load_mask_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        next_runtime = std::move(candidate);
    }

    m_settings = settings;
    m_resources = std::move(next_runtime);
    return ensureDerivedGpuResources() ? 0 : 2;
}

bool BrushToolState::reloadResources() {
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::reloadResources - begin brushTipURI=%s maskURI=%s",
            m_settings.brushTipURI.c_str(),
            m_settings.maskURI.c_str());
    }
    BrushRuntimeResources rebuilt;
    if (!load_main_brush_runtime_resources(m_settings, rebuilt)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::reloadResources - failed to load main brush resources uri=%s",
            m_settings.brushTipURI.c_str());
        return false;
    }
    if (!load_mask_brush_runtime_resources(m_settings, rebuilt)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::reloadResources - failed to load mask resources uri=%s",
            m_settings.maskURI.c_str());
        return false;
    }
    m_resources = std::move(rebuilt);
    if (!ensureDerivedGpuResources()) {
        ENGINE_LOG_ERROR("BrushToolState::reloadResources - failed to rebuild derived resources");
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG("BrushToolState::reloadResources - success");
    }
    return true;
}

void BrushToolState::releaseGpuResourcesForContextLoss() {
    clear_main_brush_runtime_resources(m_resources);
    clear_mask_brush_runtime_resources(m_resources);
    m_resources.noiseMap.reset();
}

bool BrushToolState::ensureDerivedGpuResources() {
    if (!loadNoiseMap()) {
        ENGINE_LOG_ERROR("BrushToolState::ensureDerivedGpuResources - noise map load failed");
        return false;
    }
    if (!rebuildBrushTipOutlineCache()) {
        ENGINE_LOG_ERROR("BrushToolState::ensureDerivedGpuResources - brush tip outline cache rebuild failed");
        return false;
    }
    return true;
}

bool BrushToolState::loadNoiseMap() {
    if (m_resources.noiseMap && m_resources.noiseMap->isValid()) {
        return true;
    }

    std::vector<std::uint8_t> file_data;
    if (!Utilities::LoadFile("assets/textures/noise.png", file_data)) {
        ENGINE_LOG_ERROR("BrushToolState::loadNoiseMap - failed to read assets/textures/noise.png");
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::loadNoiseMap - read assets/textures/noise.png bytes=%zu",
            file_data.size());
    }

    ImageRgba8 decoded;
    if (!read_image_rgba8(
            file_data.data(),
            file_data.size(),
            "assets/textures/noise.png",
            &decoded)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - failed to decode assets/textures/noise.png bytes=%zu",
            file_data.size());
        return false;
    }
    if (decoded.width <= 0 || decoded.height <= 0 ||
        decoded.pixels.size() != static_cast<std::size_t>(decoded.width) *
                                     static_cast<std::size_t>(decoded.height) * 4u) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - invalid decoded layout size=%dx%d bytes=%zu",
            decoded.width,
            decoded.height,
            decoded.pixels.size());
        return false;
    }

    // The brush shader samples noise as (r + g + b) / 3.0 and ignores alpha,
    // so the GL format choice is purely a memory-layout decision. Upload as
    // RGBA8 directly from the MediaDecoder buffer — no repack needed.
    auto noise_map = std::make_shared<Texture>();
    const bool created = noise_map->create(
        "NoiseMap",
        decoded.width,
        decoded.height,
        decoded.pixels.data(),
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GpuResourceRestorePolicy::Rebuildable);
    if (!created) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - failed to create GL texture size=%dx%d",
            decoded.width,
            decoded.height);
        return false;
    }

    noise_map->setParameters(GL_NEAREST, GL_NEAREST, GL_REPEAT, GL_REPEAT);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::loadNoiseMap - created GL texture id=%u size=%dx%d",
            noise_map->getID(),
            decoded.width,
            decoded.height);
    }
    m_resources.noiseMap = std::move(noise_map);
    return true;
}

bool BrushToolState::bakeBrushTipCoverageLayer(
    int width,
    int height,
    float layer_index,
    std::vector<std::uint8_t>* out_coverage) {
    if (!out_coverage || width <= 0 || height <= 0 || !m_brushSettingsUbo ||
        !m_quadMesh || !m_quadMesh->isValid() || !m_programs) {
        return false;
    }

    BrushSettings bake_settings = m_settings;
    bake_settings.maskingBrush.enabled = false;
    bake_settings.colorMix = ColorMixSettings{};
    bake_settings.type =
        (m_resources.brushTexture || m_resources.brushTextureArray)
            ? BrushType::Texture
            : BrushType::Standard;

    m_brushSettingsUbo->update(make_brush_settings_layout(bake_settings));
    m_brushSettingsUbo->bindBase(0);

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
    GlHelpers::bindFramebuffer(coverage_target, true);
    GlHelpers::clearFramebuffer(coverage_target, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::bindFramebuffer(coverage_target, true);

    const BrushProgramSelection program =
        m_programs->currentBrushProgram(bake_settings, false);
    Shader* shader = program.shader;
    const BrushShaderUniformLocations* uniforms = program.uniforms;
    if (!shader || !uniforms) {
        return false;
    }

    shader->use();
    const glm::mat4 projection = glm::ortho(
        0.0f,
        static_cast<float>(width),
        static_cast<float>(height),
        0.0f,
        -1.0f,
        1.0f);
    shader->setMat4(uniforms->u_projection, glm::value_ptr(projection));
    shader->setVec2(
        uniforms->u_canvas_texel_size,
        width > 0 ? 1.0f / static_cast<float>(width) : 0.0f,
        height > 0 ? 1.0f / static_cast<float>(height) : 0.0f);
    shader->setVec2(uniforms->u_instance_translation, 0.0f, 0.0f);

    const bool use_texture_array =
        m_resources.brushTextureArray && m_resources.brushTextureArray->isValid();
    const bool use_texture =
        !use_texture_array && m_resources.brushTexture && m_resources.brushTexture->isValid();
    shader->setInt(uniforms->u_use_texture, use_texture ? 1 : 0);
    shader->setInt(uniforms->u_use_texture_array, use_texture_array ? 1 : 0);
    shader->setInt(
        uniforms->u_layer_count,
        use_texture_array ? m_resources.brushTextureArray->getLayerCount() : 0);

    const int brush_tip_channels =
        use_texture_array && m_resources.brushTextureArray
            ? m_resources.brushTextureArray->getChannelCount()
            : (use_texture && m_resources.brushTexture
                ? m_resources.brushTexture->getChannelCount()
                : 0);
    const bool bake_uses_alpha_coverage = brush_tip_channels >= 4;
    shader->setInt(
        uniforms->u_tip_color_mode,
        (bake_uses_alpha_coverage || uses_source_image_tip_color(bake_settings)) ? 1 : 0);
    shader->setInt(uniforms->u_brush_tip_channels, brush_tip_channels);
    shader->setInt(uniforms->u_masking_enabled, 0);
    shader->setInt(uniforms->u_mask_use_texture, 0);
    shader->setInt(uniforms->u_mask_use_texture_array, 0);
    shader->setInt(uniforms->u_mask_layer_count, 0);
    shader->setInt(uniforms->u_mask_composite_op, 0);

    if (use_texture_array) {
        m_resources.brushTextureArray->bind(GlHelpers::kScratchTextureUnit);
    } else if (use_texture) {
        m_resources.brushTexture->bind(GlHelpers::kBrushTextureUnit);
    }

    const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);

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
    *out_coverage =
        coverage_texture ? coverage_texture->read() : std::vector<std::uint8_t>{};
    GlHelpers::bindDefaultFramebuffer();
    return !out_coverage->empty();
}

bool BrushToolState::rebuildBrushTipOutlineCache() {
    clear_brush_tip_outline_cache(m_resources);
    if (is_analytic_brush_tip_preview(m_settings, m_resources)) {
        return true;
    }
    if (!m_programs || !m_brushSettingsUbo || !m_quadMesh || !m_quadMesh->isValid()) {
        return true;
    }

    int width = 128;
    int height = 128;
    int layers = 1;
    if (m_resources.brushTextureArray && m_resources.brushTextureArray->isValid()) {
        width = m_resources.brushTextureArray->getWidth();
        height = m_resources.brushTextureArray->getHeight();
        layers = m_resources.brushTextureArray->getLayerCount();
    } else if (m_resources.brushTexture && m_resources.brushTexture->isValid()) {
        width = m_resources.brushTexture->getWidth();
        height = m_resources.brushTexture->getHeight();
    }

    const std::size_t layer_pixels =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (width <= 0 || height <= 0 || layers <= 0 || layer_pixels == 0u) {
        return false;
    }

    if (layers > 1) {
        std::vector<std::uint8_t> all_outlines(
            layer_pixels * static_cast<std::size_t>(layers));
        std::vector<std::uint8_t> coverage;
        std::vector<std::uint8_t> outline;
        for (int layer = 0; layer < layers; ++layer) {
            if (!bakeBrushTipCoverageLayer(width, height, static_cast<float>(layer), &coverage)) {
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
            m_resources.brushTipOutlineTextureArray);
    }

    std::vector<std::uint8_t> coverage;
    if (!bakeBrushTipCoverageLayer(width, height, 0.0f, &coverage)) {
        return false;
    }
    std::vector<std::uint8_t> outline;
    coverage_to_outline(coverage.data(), width, height, outline);
    return create_outline_texture(
        m_resources.brushTexture ? "BrushTipOutline" : "BrushTipProceduralOutline",
        width,
        height,
        outline,
        m_resources.brushTipOutlineTexture);
}

} // namespace AnimationAPP
