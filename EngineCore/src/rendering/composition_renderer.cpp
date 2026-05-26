#include "rendering/composition_renderer.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/tiled_raster_runtime.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace AnimationAPP {

namespace {

enum class LayerRenderSourceKind : std::uint8_t {
    kPaintPayload = 0u,
    kComposition = 1u,
};

struct LayerRenderSourceIdentity {
    LayerRenderSourceKind kind = LayerRenderSourceKind::kPaintPayload;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t frame_index = 0;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t source_composition_id = 0u;
};

struct LayerRenderSourceResult {
    const Layer* layer = nullptr;
    const RasterLayerRuntimeState* runtime_state = nullptr;
    LayerRenderSourceIdentity identity;
    LayerCompositeState composite_state;
    const Framebuffer* source_framebuffer = nullptr;
    std::vector<DrawingId> previous_onion_drawings;
    std::vector<DrawingId> next_onion_drawings;
};

class RecursionStackScope {
public:
    RecursionStackScope(
        std::vector<std::uint32_t>& stack,
        std::uint32_t composition_id)
        : m_stack(stack) {
        if (std::find(m_stack.begin(), m_stack.end(), composition_id) != m_stack.end()) {
            return;
        }
        m_stack.push_back(composition_id);
        m_pushed = true;
    }

    ~RecursionStackScope() {
        if (m_pushed) {
            m_stack.pop_back();
        }
    }

    bool pushed() const {
        return m_pushed;
    }

private:
    std::vector<std::uint32_t>& m_stack;
    bool m_pushed = false;
};

std::uint32_t float_bits(float value) {
    std::uint32_t bits = 0u;
    static_assert(sizeof(bits) == sizeof(value), "float bit cast requires 32-bit float");
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint64_t hash_combine(std::uint64_t hash, std::uint64_t value) {
    return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
}

std::size_t count_raster_layers(const Composition& composition) {
    return static_cast<std::size_t>(std::count_if(
        composition.layers.begin(),
        composition.layers.end(),
        [](const Layer& layer) {
            return raster_content(layer) != nullptr;
        }));
}

std::uint64_t build_layer_stack_revision(
    const ProjectDocument& document,
    const Composition& composition,
    FrameTime frame,
    std::vector<std::uint32_t>& recursion_stack) {
    std::uint64_t hash = 1469598103934665603ull;
    if (std::find(
            recursion_stack.begin(),
            recursion_stack.end(),
            composition.id) != recursion_stack.end()) {
        return hash_combine(hash, 0xffffffffffffffffull);
    }
    recursion_stack.push_back(composition.id);

    hash = hash_combine(hash, static_cast<std::uint64_t>(composition.layers.size()));
    hash = hash_combine(hash, composition.structure_revision);
    for (const Layer& layer : composition.layers) {
        hash = hash_combine(hash, layer.id);
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.kind));
        hash = hash_combine(hash, layer.visible ? 1u : 0u);
        hash = hash_combine(hash, float_bits(layer.opacity));
        hash = hash_combine(hash, float_bits(layer.transform.position[0]));
        hash = hash_combine(hash, float_bits(layer.transform.position[1]));
        hash = hash_combine(hash, float_bits(layer.transform.scale[0]));
        hash = hash_combine(hash, float_bits(layer.transform.scale[1]));
        hash = hash_combine(hash, float_bits(layer.transform.rotation_radians));
        hash = hash_combine(hash, float_bits(layer.transform.anchor[0]));
        hash = hash_combine(hash, float_bits(layer.transform.anchor[1]));
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.frame_range.start_frame));
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.frame_range.end_frame_exclusive));
        hash = hash_combine(hash, layer.render_revision);
        hash = hash_combine(hash, layer.transform_revision);
        hash = hash_combine(hash, layer.content_revision);
        hash = hash_combine(hash, layer.mask_stack_revision);
        hash = hash_combine(hash, layer.effect_stack.revision);
        hash = hash_combine(hash, static_cast<std::uint64_t>(layer.effect_stack.effects.size()));
        if (const RasterLayer* raster = raster_content(layer)) {
            hash = hash_combine(hash, raster->width);
            hash = hash_combine(hash, raster->height);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->creation_mode));
            hash = hash_combine(hash, raster->fixed_exposure_length);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->pre_behavior));
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->post_behavior));
            hash = hash_combine(hash, raster->drawing_token);
            hash = hash_combine(hash, static_cast<std::uint64_t>(raster->exposures.size()));
            for (const ExposureSpan& exposure : raster->exposures) {
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.start));
                hash = hash_combine(hash, static_cast<std::uint64_t>(exposure.length));
                hash = hash_combine(hash, exposure.drawing_id);
            }
        }
        if (const CompositionLayerContent* content = composition_content(layer)) {
            hash = hash_combine(hash, content->source_composition_id);
            hash = hash_combine(hash, static_cast<std::uint64_t>(frame.frame_index));
            const Composition* source =
                find_composition_by_id(document, content->source_composition_id);
            if (source) {
                hash = hash_combine(hash, source->render_revision);
                hash = hash_combine(
                    hash,
                    build_layer_stack_revision(
                        document,
                        *source,
                        frame,
                        recursion_stack));
            }
        }
        for (const Effect& effect : layer.effect_stack.effects) {
            hash = hash_combine(hash, static_cast<std::uint64_t>(effect.type));
            hash = hash_combine(hash, effect.enabled ? 1u : 0u);
            hash = hash_combine(hash, float_bits(effect.param0));
            hash = hash_combine(hash, float_bits(effect.param1));
            hash = hash_combine(hash, float_bits(effect.param2));
            hash = hash_combine(hash, float_bits(effect.param3));
        }
    }
    recursion_stack.pop_back();
    return hash;
}

std::uint64_t build_onion_skin_revision(const OnionSkinSettings& settings) {
    std::uint64_t hash = 1469598103934665603ull;
    hash = hash_combine(hash, settings.enabled ? 1u : 0u);
    hash = hash_combine(hash, settings.previous_count);
    hash = hash_combine(hash, settings.next_count);
    hash = hash_combine(hash, static_cast<std::uint64_t>(settings.color_mode));
    hash = hash_combine(hash, settings.opacity_levels_enabled ? 1u : 0u);
    hash = hash_combine(hash, float_bits(settings.opacity_start));
    hash = hash_combine(hash, float_bits(settings.opacity_step));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[0]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[1]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[2]));
    hash = hash_combine(hash, float_bits(settings.previous_tint_rgba[3]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[0]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[1]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[2]));
    hash = hash_combine(hash, float_bits(settings.next_tint_rgba[3]));
    hash = hash_combine(hash, static_cast<std::uint64_t>(settings.sampling));
    return hash;
}

int onion_tint_mode_for(OnionSkinColorMode mode) {
    switch (mode) {
        case OnionSkinColorMode::Color:
            return 0;
        case OnionSkinColorMode::HalfColor:
            return 1;
        case OnionSkinColorMode::Monochrome:
            return 2;
    }
    return 2;
}

float onion_opacity_for_depth(const OnionSkinSettings& settings, std::size_t depth) {
    const float start = std::clamp(settings.opacity_start, 0.0f, 1.0f);
    if (!settings.opacity_levels_enabled) {
        return start;
    }
    const float step = std::clamp(settings.opacity_step, 0.0f, 1.0f);
    return std::clamp(start - (step * static_cast<float>(depth)), 0.0f, 1.0f);
}

std::uint64_t build_composition_settings_revision(const Composition& composition) {
    std::uint64_t hash = 1469598103934665603ull;
    hash = hash_combine(hash, composition.width);
    hash = hash_combine(hash, composition.height);
    hash = hash_combine(hash, composition.fps_num);
    hash = hash_combine(hash, composition.fps_den);
    hash = hash_combine(hash, composition.duration_frames);
    hash = hash_combine(hash, float_bits(composition.bg_rgba[0]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[1]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[2]));
    hash = hash_combine(hash, float_bits(composition.bg_rgba[3]));
    return hash;
}

void collect_onion_drawings(
    const Composition& composition,
    const Layer& layer,
    const OnionSkinSettings& settings,
    FrameTime frame,
    std::vector<DrawingId>* out_previous_drawings,
    std::vector<DrawingId>* out_next_drawings) {
    if (!out_previous_drawings || !out_next_drawings) {
        return;
    }
    out_previous_drawings->clear();
    out_next_drawings->clear();

    if (!settings.enabled) {
        return;
    }
    if (layer.id != composition.active_layer_id) {
        return;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return;
    }
    collect_raster_drawings_for_onion_skin(
        *raster,
        frame,
        static_cast<std::int64_t>(composition.duration_frames),
        settings,
        out_previous_drawings,
        out_next_drawings);
}

bool resolve_layer_render_source(
    const Composition& composition,
    const Layer& layer,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    LayerRenderSourceResult* out_source) {
    if (!out_source) {
        return false;
    }

    const RasterLayer* canonical = raster_content(layer);
    if (!canonical) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        *out_source = LayerRenderSourceResult{};
        return true;
    }
    if (canonical->width == 0u || canonical->height == 0u) {
        return false;
    }

    LayerCompositeState state;
    if (!buildLayerCompositeStateForPayload(
            layer,
            composition,
            &state)) {
        return false;
    }

    LayerRenderSourceResult result;
    result.layer = &layer;
    result.identity.kind = LayerRenderSourceKind::kPaintPayload;
    result.identity.composition_id = composition.id;
    result.identity.layer_id = layer.id;
    result.identity.frame_index = frame.frame_index;
    result.composite_state = state;
    collect_onion_drawings(
        composition,
        layer,
        composition.onion_skin,
        frame,
        &result.previous_onion_drawings,
        &result.next_onion_drawings);

    DrawingId current_drawing_id = kInvalidDrawingId;
    if (!resolve_raster_drawing_for_frame(
            *canonical,
            frame,
            &current_drawing_id) ||
        current_drawing_id == kInvalidDrawingId) {
        *out_source = std::move(result);
        return true;
    }

    const RasterLayerRuntimeState* runtime =
        runtime_lookup.find(composition.id, layer.id, current_drawing_id);
    if (!runtime) {
        return false;
    }
    const bool has_tiled_source =
        runtime->tiled_runtime &&
        runtime->tiled_runtime->isInitialized() &&
        runtime->tiled_runtime->tileCount() > 0u;
    const bool has_paint_source =
        runtime->paint_workspace && runtime->paint_workspace->isValid();
    if (!has_tiled_source && !has_paint_source) {
        *out_source = std::move(result);
        return true;
    }
    if (runtime->width != state.source_width || runtime->height != state.source_height) {
        return false;
    }

    result.runtime_state = runtime;
    result.identity.drawing_id = current_drawing_id;
    if (runtime->paint_workspace &&
        runtime->paint_workspace->isDrawing() &&
        !runtime->paint_workspace->usesBoundedWorkspace()) {
        const Framebuffer* source_framebuffer = runtime->paint_workspace->getDisplayFramebuffer();
        if (!source_framebuffer || !source_framebuffer->isValid()) {
            return false;
        }
        result.source_framebuffer = source_framebuffer;
    } else if (!has_tiled_source &&
               runtime->paint_workspace &&
               !runtime->paint_workspace->usesBoundedWorkspace()) {
        const Framebuffer* source_framebuffer = runtime->paint_workspace->getDisplayFramebuffer();
        if (!source_framebuffer || !source_framebuffer->isValid()) {
            return false;
        }
        result.source_framebuffer = source_framebuffer;
    }

    *out_source = std::move(result);
    return true;
}

bool ensure_effect_chain_targets(
    Framebuffer* effect_output,
    Framebuffer* effect_scratch,
    int width,
    int height) {
    if (!effect_output || !effect_scratch) {
        return false;
    }
    if (width <= 0 || height <= 0) {
        return false;
    }

    const FramebufferDesc desc = make_composition_output_desc(width, height);
    return ensure_framebuffer_target(*effect_output, "LayerEffectOutput", desc) &&
           ensure_framebuffer_target(*effect_scratch, "LayerEffectScratch", desc);
}

Framebuffer* ensure_depth_framebuffer(
    std::vector<Framebuffer>& targets,
    std::size_t depth,
    const char* label,
    const FramebufferDesc& desc) {
    if (depth >= targets.size()) {
        targets.resize(depth + 1u);
    }
    Framebuffer& target = targets[depth];
    if (!ensure_framebuffer_target(target, label, desc)) {
        return nullptr;
    }
    return &target;
}

TiledLayerSourceCache* ensure_tiled_layer_source_cache(
    std::vector<TiledLayerSourceCache>& caches,
    std::size_t depth,
    const RasterLayerRuntimeState& runtime) {
    if (runtime.width == 0u || runtime.height == 0u) {
        return nullptr;
    }
    if (depth >= caches.size()) {
        caches.resize(depth + 1u);
    }
    TiledLayerSourceCache& cache = caches[depth];
    const bool size_changed =
        !cache.framebuffer.isValid() ||
        cache.framebuffer.getWidth() != static_cast<int>(runtime.width) ||
        cache.framebuffer.getHeight() != static_cast<int>(runtime.height);
    if (!ensure_framebuffer_target(
            cache.framebuffer,
            "TiledLayerSource",
            make_linear_canvas_desc(
                static_cast<int>(runtime.width),
                static_cast<int>(runtime.height)))) {
        return nullptr;
    }
    if (size_changed) {
        cache.layer_id = 0u;
        cache.drawing_id = kInvalidDrawingId;
        cache.revision = 0u;
        cache.tile_count = 0u;
        cache.tile_coord_hash = 0u;
        cache.valid = false;
    }
    return &cache;
}

bool execute_layer_effect_chain(
    EffectPass* effect_pass,
    const Layer& layer,
    const Framebuffer& layer_source,
    Framebuffer* effect_output,
    Framebuffer* effect_scratch,
    const Framebuffer** out_effect_result) {
    if (!out_effect_result) {
        return false;
    }
    if (!layer_source.isValid()) {
        return false;
    }
    if (!layer.effect_stack.has_enabled_effects()) {
        *out_effect_result = &layer_source;
        return true;
    }
    if (!effect_pass) {
        return false;
    }

    const int width = layer_source.getWidth();
    const int height = layer_source.getHeight();
    if (!ensure_effect_chain_targets(effect_output, effect_scratch, width, height)) {
        return false;
    }

    const glm::mat4 uv_transform(1.0f);
    const Framebuffer* current_src = &layer_source;
    Framebuffer* current_dst = effect_output;
    bool applied_effect = false;

    for (const Effect& effect : layer.effect_stack.effects) {
        if (!effect.enabled) {
            continue;
        }
        if (effect.type != EffectType::kColorMultiply) {
            return false;
        }
        if (!effect_pass->applyColorMultiply(
                *current_src,
                *current_dst,
                effect,
                uv_transform)) {
            return false;
        }
        applied_effect = true;
        current_src = current_dst;
        current_dst = (current_dst == effect_output) ? effect_scratch : effect_output;
    }

    if (!applied_effect) {
        *out_effect_result = &layer_source;
        return true;
    }

    *out_effect_result = current_src;
    return true;
}

bool apply_mask_hook(
    const LayerRenderSourceResult& source,
    const Framebuffer** in_out_framebuffer) {
    if (!in_out_framebuffer || !*in_out_framebuffer || !(*in_out_framebuffer)->isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Real mask pass wiring deferred.
    return true;
}

bool apply_adjustment_hook(
    const LayerRenderSourceResult& source,
    const Framebuffer& source_framebuffer) {
    if (!source_framebuffer.isValid()) {
        return false;
    }
    (void)source;
    // Phase 04 seam only. Adjustment layer behavior deferred.
    return true;
}

LayerCompositeState state_for_source_framebuffer(
    LayerCompositeState state,
    const Framebuffer& source_framebuffer) {
    state.source_origin = glm::vec2(0.0f);
    state.source_texture_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    state.source_texture_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    return state;
}

LayerCompositeState state_for_source_tile(
    LayerCompositeState state,
    RasterTileCoord coord,
    int layer_width,
    int layer_height) {
    const RasterIntRect bounds = raster_tile_bounds(coord, layer_width, layer_height);
    state.source_origin =
        glm::vec2(static_cast<float>(bounds.x), static_cast<float>(bounds.y));
    state.source_texture_width = static_cast<std::uint32_t>(bounds.width);
    state.source_texture_height = static_cast<std::uint32_t>(bounds.height);
    return state;
}

bool assemble_tiled_layer_source(
    LayerCompositePass& composite_pass,
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    TiledLayerSourceCache& cache) {
    if (!runtime.tiled_runtime ||
        !runtime.tiled_runtime->isInitialized() ||
        runtime.width == 0u ||
        runtime.height == 0u ||
        !cache.framebuffer.isValid()) {
        return false;
    }

    const bool full_rebuild =
        !cache.valid ||
        cache.layer_id != layer_id ||
        cache.drawing_id != drawing_id ||
        cache.tile_count != runtime.tiled_runtime->tileCount() ||
        cache.tile_coord_hash != runtime.tiled_runtime->tileCoordHash() ||
        cache.revision > runtime.tiled_runtime->revision();
    if (full_rebuild) {
        composite_pass.beginCompositionTarget(cache.framebuffer, glm::vec4(0.0f));
    } else if (cache.revision == runtime.tiled_runtime->revision()) {
        return true;
    }

    LayerCompositeState tile_state;
    tile_state.layer_id = layer_id;
    tile_state.opacity = 1.0f;
    tile_state.source_width = runtime.width;
    tile_state.source_height = runtime.height;
    tile_state.composition_to_layer = glm::mat3(1.0f);

    for (const RasterTileRuntime& tile : runtime.tiled_runtime->tiles()) {
        if (!full_rebuild && tile.revision <= cache.revision) {
            continue;
        }
        RasterIntRect dirty_rect;
        if (!full_rebuild &&
            (!runtime.tiled_runtime->dirtyRectSince(tile, cache.revision, &dirty_rect) ||
             raster_rect_empty(dirty_rect))) {
            continue;
        }
        if (!tile.framebuffer.isValid()) {
            continue;
        }
        const Texture2D* tile_texture = tile.framebuffer.getColorTexture();
        const GLuint tile_texture_id = tile_texture ? tile_texture->getID() : 0u;
        if (tile_texture_id == 0u) {
            continue;
        }
        LayerCompositeState draw_state = state_for_source_tile(
            tile_state,
            tile.coord,
            static_cast<int>(runtime.width),
            static_cast<int>(runtime.height));
        if (!full_rebuild) {
            draw_state.source_clip_rect = dirty_rect;
        }
        if (!composite_pass.compositeRasterLayerOverColor(
                draw_state,
                tile_texture_id,
                glm::vec4(0.0f),
                cache.framebuffer)) {
            return false;
        }
    }

    cache.revision = runtime.tiled_runtime->revision();
    cache.tile_count = runtime.tiled_runtime->tileCount();
    cache.tile_coord_hash = runtime.tiled_runtime->tileCoordHash();
    cache.layer_id = layer_id;
    cache.drawing_id = drawing_id;
    cache.valid = true;
    return true;
}

bool composite_layer_texture(
    LayerCompositePass& composite_pass,
    const LayerCompositeState& state,
    GLuint texture_id,
    const glm::vec4& background,
    Framebuffer*& current_target,
    Framebuffer*& next_target,
    bool* has_composited_layer) {
    if (!has_composited_layer || texture_id == 0u || !current_target || !next_target) {
        return false;
    }
    if (!*has_composited_layer) {
        if (!composite_pass.compositeRasterLayerOverColor(
                state,
                texture_id,
                background,
                *current_target)) {
            return false;
        }
        *has_composited_layer = true;
        return true;
    }
    if (!composite_pass.compositeRasterLayerStraight(
            state,
            texture_id,
            *current_target,
            *next_target)) {
        return false;
    }
    std::swap(current_target, next_target);
    return true;
}

bool composite_onion_texture(
    LayerCompositePass& composite_pass,
    const LayerCompositeState& state,
    GLuint texture_id,
    const glm::vec4& tint,
    int tint_mode,
    const glm::vec4& background,
    Framebuffer*& current_target,
    Framebuffer*& next_target,
    bool* has_composited_layer) {
    if (!has_composited_layer || texture_id == 0u || !current_target || !next_target) {
        return false;
    }
    if (!*has_composited_layer) {
        if (!composite_pass.compositeOnionRasterLayerOverColor(
                state,
                texture_id,
                tint,
                tint_mode,
                background,
                *current_target)) {
            return false;
        }
        *has_composited_layer = true;
        return true;
    }
    if (!composite_pass.compositeOnionRasterLayerStraight(
            state,
            texture_id,
            tint,
            tint_mode,
            *current_target,
            *next_target)) {
        return false;
    }
    std::swap(current_target, next_target);
    return true;
}

bool build_composition_layer_composite_state(
    const Layer& layer,
    const Composition& parent,
    const Composition& source,
    LayerCompositeState* out_state) {
    if (!out_state || layer.kind != LayerKind::Composition) {
        return false;
    }
    if (source.width == 0u || source.height == 0u) {
        return false;
    }

    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    out_state->source_width = source.width;
    out_state->source_height = source.height;
    out_state->source_origin = glm::vec2(0.0f);
    out_state->source_texture_width = source.width;
    out_state->source_texture_height = source.height;

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = layer.transform.position[0];
    translation_to_position[2][1] = layer.transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(parent.width) - static_cast<float>(source.width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(parent.height) - static_cast<float>(source.height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = layer.transform.anchor[0];
    translation_to_anchor[2][1] = layer.transform.anchor[1];

    const float c = std::cos(layer.transform.rotation_radians);
    const float s = std::sin(layer.transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = layer.transform.scale[0];
    scale[1][1] = layer.transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -layer.transform.anchor[0];
    translation_from_anchor[2][1] = -layer.transform.anchor[1];

    const glm::mat3 layer_to_composition =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;
    const float determinant = glm::determinant(layer_to_composition);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }
    out_state->composition_to_layer = glm::inverse(layer_to_composition);
    return true;
}

} // namespace

CompositionRenderer::CompositionRenderer(
    LayerCompositePass* layer_composite_pass,
    OnionSkinPass* onion_skin_pass,
    EffectPass* effect_pass)
    : m_layer_composite_pass(layer_composite_pass),
      m_onion_skin_pass(onion_skin_pass),
      m_effect_pass(effect_pass) {}

bool CompositionRenderer::initialize() {
    if (!m_layer_composite_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - layer composite pass missing");
        return false;
    }
    if (!m_onion_skin_pass) {
        ENGINE_LOG_ERROR("CompositionRenderer::initialize - onion skin pass missing");
        return false;
    }
    m_current_output = nullptr;
    return true;
}

void CompositionRenderer::shutdown() {
    m_output.destroy();
    for (Framebuffer& target : m_composite_scratch_by_depth) {
        target.destroy();
    }
    m_composite_scratch_by_depth.clear();
    m_effect_output.destroy();
    m_effect_scratch.destroy();
    for (TiledLayerSourceCache& cache : m_tiled_layer_source_by_depth) {
        cache.framebuffer.destroy();
        cache.layer_id = 0u;
        cache.drawing_id = kInvalidDrawingId;
        cache.revision = 0u;
        cache.tile_count = 0u;
        cache.tile_coord_hash = 0u;
        cache.valid = false;
    }
    m_tiled_layer_source_by_depth.clear();
    for (Framebuffer& target : m_composition_layer_output_by_depth) {
        target.destroy();
    }
    m_composition_layer_output_by_depth.clear();
    m_current_output = nullptr;
}

bool CompositionRenderer::ensureOutputSize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }

    if (m_output.isValid() &&
        m_output.getWidth() == width &&
        m_output.getHeight() == height) {
        return true;
    }

    return ensure_framebuffer_target(
        m_output,
        "CompositionOutput",
        make_composition_output_desc(width, height));
}

bool CompositionRenderer::renderComposition(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    FrameTime frame,
    const RasterLayerRuntimeLookup& runtime_lookup) {
    const Composition* composition = find_composition_by_id(document, composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - composition %u not found",
            composition_id);
        return false;
    }
    if (!ensureOutputSize(
            static_cast<int>(composition->width),
            static_cast<int>(composition->height))) {
        ENGINE_LOG_ERROR("CompositionRenderer::renderComposition - failed to ensure output size");
        return false;
    }
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_composite_scratch_by_depth.reserve(scratch_depth_count);
    m_composition_layer_output_by_depth.reserve(scratch_depth_count);
    std::vector<std::uint32_t> recursion_stack;
    if (!renderCompositionToTarget(
            document,
            *composition,
            runtime_lookup,
            frame,
            m_output,
            composition->layers.size(),
            true,
            false,
            &m_current_output,
            recursion_stack)) {
        return false;
    }
    return true;
}

bool CompositionRenderer::renderWithCache(
    FrameCache* cache,
    const CompositionRenderRequest& request) {
    if (!request.document || !request.runtime_lookup) {
        return false;
    }
    if (!cache) {
        return renderComposition(
            *request.document,
            request.composition_id,
            request.frame,
            *request.runtime_lookup);
    }

    const Composition* composition =
        find_composition_by_id(*request.document, request.composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderWithCache - composition %u not found",
            request.composition_id);
        return false;
    }
    if (composition->width == 0u || composition->height == 0u) {
        return false;
    }

    FrameCacheKey key;
    key.tier = FrameCacheTier::CompositionPreview;
    key.composition_id = composition->id;
    key.frame_index = request.frame.frame_index;
    key.output_width = composition->width;
    key.output_height = composition->height;
    key.quality_tier = request.quality_tier;
    key.composition_revision = composition->render_revision;
    key.settings_revision = build_composition_settings_revision(*composition);
    std::vector<std::uint32_t> revision_stack;
    key.layer_stack_revision = build_layer_stack_revision(
        *request.document,
        *composition,
        request.frame,
        revision_stack);
    key.onion_skin_revision = build_onion_skin_revision(composition->onion_skin);

    Framebuffer* cached = cache->find(key);
    if (cached) {
        if (render_debug_enabled()) {
            const FrameCacheStats& stats = cache->stats();
            ENGINE_LOG(
                "[render.debug] CompositionRenderer::renderWithCache hit comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu",
                key.composition_id,
                static_cast<long long>(key.frame_index),
                static_cast<unsigned long long>(stats.hits),
                static_cast<unsigned long long>(stats.misses),
                static_cast<unsigned long long>(stats.stores),
                static_cast<unsigned long long>(stats.invalidations));
        }
        m_current_output = cached;
        return true;
    }

    if (render_debug_enabled()) {
        const FrameCacheStats& stats = cache->stats();
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::renderWithCache miss comp=%u frame=%lld hits=%llu misses=%llu stores=%llu invalidations=%llu",
            key.composition_id,
            static_cast<long long>(key.frame_index),
            static_cast<unsigned long long>(stats.hits),
            static_cast<unsigned long long>(stats.misses),
            static_cast<unsigned long long>(stats.stores),
            static_cast<unsigned long long>(stats.invalidations));
    }

    Framebuffer* write_target = cache->acquireWriteTarget(
        key,
        static_cast<int>(composition->width),
        static_cast<int>(composition->height));
    if (!write_target) {
        return renderComposition(
            *request.document,
            request.composition_id,
            request.frame,
            *request.runtime_lookup);
    }

    const std::size_t scratch_depth_count = request.document->compositions.size() + 1u;
    m_composite_scratch_by_depth.reserve(scratch_depth_count);
    m_tiled_layer_source_by_depth.reserve(scratch_depth_count);
    m_composition_layer_output_by_depth.reserve(scratch_depth_count);
    std::vector<std::uint32_t> recursion_stack;
    if (!renderCompositionToTarget(
            *request.document,
            *composition,
            *request.runtime_lookup,
            request.frame,
            *write_target,
            composition->layers.size(),
            true,
            true,
            &m_current_output,
            recursion_stack)) {
        return false;
    }
    cache->markFilled(key);
    return true;
}

bool CompositionRenderer::renderCompositionPrefixToTarget(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    std::size_t layer_end_exclusive,
    Framebuffer& output_target) {
    const Composition* composition = find_composition_by_id(document, composition_id);
    if (!composition) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderCompositionPrefixToTarget - composition %u not found",
            composition_id);
        return false;
    }
    std::vector<std::uint32_t> recursion_stack;
    const std::size_t scratch_depth_count = document.compositions.size() + 1u;
    m_composite_scratch_by_depth.reserve(scratch_depth_count);
    m_tiled_layer_source_by_depth.reserve(scratch_depth_count);
    m_composition_layer_output_by_depth.reserve(scratch_depth_count);
    return renderCompositionToTarget(
        document,
        *composition,
        runtime_lookup,
        frame,
        output_target,
        std::min(layer_end_exclusive, composition->layers.size()),
        false,
        true,
        nullptr,
        recursion_stack);
}

bool CompositionRenderer::renderCompositionToTarget(
    const ProjectDocument& document,
    const Composition& composition,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    Framebuffer& output_target,
    std::size_t layer_end_exclusive,
    bool include_onion_skin,
    bool preserve_output_target,
    const Framebuffer** out_final_output,
    std::vector<std::uint32_t>& recursion_stack) {
    if (!m_layer_composite_pass || !m_onion_skin_pass) {
        return false;
    }
    if (!output_target.isValid()) {
        return false;
    }
    if (composition.duration_frames == 0u ||
        frame.frame_index < 0 ||
        frame.frame_index >= static_cast<std::int64_t>(composition.duration_frames)) {
        return false;
    }
    RecursionStackScope recursion_scope(recursion_stack, composition.id);
    if (!recursion_scope.pushed()) {
        ENGINE_LOG_ERROR(
            "CompositionRenderer::renderComposition - recursive composition reference at %u",
            composition.id);
        return false;
    }
    const std::size_t render_depth = recursion_stack.size() - 1u;

    const auto& bg = composition.bg_rgba;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] CompositionRenderer::render composition=%u size=%ux%u layers=%zu raster_payloads=%zu output_fbo=%u output_size=%dx%d bg=(%.3f,%.3f,%.3f,%.3f)",
            composition.id,
            composition.width,
            composition.height,
            std::min(layer_end_exclusive, composition.layers.size()),
            count_raster_layers(composition),
            output_target.getID(),
            output_target.getWidth(),
            output_target.getHeight(),
            bg[0],
            bg[1],
            bg[2],
            bg[3]);
    }
    m_layer_composite_pass->beginCompositionTarget(
        output_target,
        glm::vec4(bg[0], bg[1], bg[2], bg[3]));
    Framebuffer* composite_scratch = ensure_depth_framebuffer(
            m_composite_scratch_by_depth,
            render_depth,
            "CompositionStraightScratch",
            make_linear_canvas_desc(output_target.getWidth(), output_target.getHeight()));
    if (!composite_scratch) {
        return false;
    }
    Framebuffer* current_target = &output_target;
    Framebuffer* next_target = composite_scratch;
    bool has_composited_layer = false;
    TiledLayerSourceCache* tiled_layer_source = nullptr;

    const std::size_t layer_count =
        std::min(layer_end_exclusive, composition.layers.size());
    for (std::size_t layer_index = 0; layer_index < layer_count; ++layer_index) {
        const Layer& layer = composition.layers[layer_index];
        if (!layer.visible ||
            layer.opacity <= 0.0f ||
            (layer.kind != LayerKind::Raster &&
             layer.kind != LayerKind::Composition)) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] CompositionRenderer::render skip layer=%u visible=%d opacity=%.3f kind=%u",
                    layer.id,
                    layer.visible ? 1 : 0,
                    layer.opacity,
                    static_cast<unsigned>(layer.kind));
            }
            continue;
        }

        if (layer.kind == LayerKind::Composition) {
            const CompositionLayerContent* content = composition_content(layer);
            if (!content) {
                return false;
            }
            const Composition* source_composition =
                find_composition_by_id(document, content->source_composition_id);
            if (!source_composition) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - source composition %u not found for layer %u",
                    content->source_composition_id,
                    layer.id);
                return false;
            }
            if (!layer.frame_range.contains(frame)) {
                continue;
            }
            Framebuffer* composition_layer_output = ensure_depth_framebuffer(
                    m_composition_layer_output_by_depth,
                    recursion_stack.size(),
                    "CompositionLayerOutput",
                    make_composition_output_desc(
                        static_cast<int>(source_composition->width),
                        static_cast<int>(source_composition->height)));
            if (!composition_layer_output) {
                return false;
            }
            const Framebuffer* child_output = nullptr;
            if (!renderCompositionToTarget(
                    document,
                    *source_composition,
                    runtime_lookup,
                    frame,
                    *composition_layer_output,
                    source_composition->layers.size(),
                    false,
                    true,
                    &child_output,
                    recursion_stack)) {
                return false;
            }
            if (!child_output || !child_output->isValid()) {
                return false;
            }

            LayerCompositeState child_state;
            if (!build_composition_layer_composite_state(
                    layer,
                    composition,
                    *source_composition,
                    &child_state)) {
                return false;
            }

            const Framebuffer* effect_source = nullptr;
            if (!execute_layer_effect_chain(
                    m_effect_pass,
                    layer,
                    *child_output,
                    &m_effect_output,
                    &m_effect_scratch,
                    &effect_source)) {
                return false;
            }
            if (!effect_source || !effect_source->isValid()) {
                return false;
            }
            const Texture2D* source_texture = effect_source->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                return false;
            }
            if (!has_composited_layer) {
                if (!m_layer_composite_pass->compositeRasterLayerOverColor(
                        child_state,
                        layer_texture,
                        glm::vec4(bg[0], bg[1], bg[2], bg[3]),
                        *current_target)) {
                    return false;
                }
                has_composited_layer = true;
            } else {
                if (!m_layer_composite_pass->compositeRasterLayerStraight(
                        child_state,
                        layer_texture,
                        *current_target,
                        *next_target)) {
                    return false;
                }
                std::swap(current_target, next_target);
            }
            continue;
        }

        LayerRenderSourceResult source;
        if (!resolve_layer_render_source(composition, layer, runtime_lookup, frame, &source)) {
            ENGINE_LOG_ERROR(
                "CompositionRenderer::renderComposition - failed to resolve render source for layer %u frame=%lld",
                layer.id,
                static_cast<long long>(frame.frame_index));
            return false;
        }
        if (!source.layer) {
            continue;
        }

        const glm::vec4 previous_tint(
            composition.onion_skin.previous_tint_rgba[0],
            composition.onion_skin.previous_tint_rgba[1],
            composition.onion_skin.previous_tint_rgba[2],
            composition.onion_skin.previous_tint_rgba[3]);
        const glm::vec4 next_tint(
            composition.onion_skin.next_tint_rgba[0],
            composition.onion_skin.next_tint_rgba[1],
            composition.onion_skin.next_tint_rgba[2],
            composition.onion_skin.next_tint_rgba[3]);
        const int onion_tint_mode =
            onion_tint_mode_for(composition.onion_skin.color_mode);

        auto composite_onion_drawing = [&](DrawingId drawing_id,
                                           const glm::vec4& tint,
                                           float onion_opacity) -> bool {
            const RasterLayerRuntimeState* overlay_runtime =
                runtime_lookup.find(
                    source.identity.composition_id,
                    source.identity.layer_id,
                    drawing_id);
            if (!overlay_runtime) {
                return true;
            }

            LayerCompositeState onion_state = source.composite_state;
            onion_state.opacity =
                std::clamp(onion_state.opacity * onion_opacity, 0.0f, 1.0f);

            if (overlay_runtime->paint_workspace &&
                overlay_runtime->paint_workspace->isDrawing() &&
                !overlay_runtime->paint_workspace->usesBoundedWorkspace()) {
                const Framebuffer* overlay_source =
                    overlay_runtime->paint_workspace->getDisplayFramebuffer();
                if (!overlay_source || !overlay_source->isValid()) {
                    return true;
                }
                const Texture2D* overlay_texture = overlay_source->getColorTexture();
                const GLuint overlay_texture_id =
                    overlay_texture ? overlay_texture->getID() : 0u;
                if (overlay_texture_id == 0u) {
                    return true;
                }
                return composite_onion_texture(
                    *m_layer_composite_pass,
                    state_for_source_framebuffer(onion_state, *overlay_source),
                    overlay_texture_id,
                    tint,
                    onion_tint_mode,
                    glm::vec4(bg[0], bg[1], bg[2], bg[3]),
                    current_target,
                    next_target,
                    &has_composited_layer);
            }

            if (overlay_runtime->tiled_runtime &&
                overlay_runtime->tiled_runtime->isInitialized() &&
                overlay_runtime->tiled_runtime->tileCount() > 0u) {
                tiled_layer_source = ensure_tiled_layer_source_cache(
                    m_tiled_layer_source_by_depth,
                    render_depth,
                    *overlay_runtime);
                if (!tiled_layer_source ||
                    !assemble_tiled_layer_source(
                        *m_layer_composite_pass,
                        *overlay_runtime,
                        onion_state.layer_id,
                        drawing_id,
                        *tiled_layer_source)) {
                    return false;
                }
                const Texture2D* source_texture =
                    tiled_layer_source->framebuffer.getColorTexture();
                const GLuint source_texture_id =
                    source_texture ? source_texture->getID() : 0u;
                if (source_texture_id == 0u) {
                    return false;
                }
                return composite_onion_texture(
                    *m_layer_composite_pass,
                    state_for_source_framebuffer(
                        onion_state,
                        tiled_layer_source->framebuffer),
                    source_texture_id,
                    tint,
                    onion_tint_mode,
                    glm::vec4(bg[0], bg[1], bg[2], bg[3]),
                    current_target,
                    next_target,
                    &has_composited_layer);
            }

            if (overlay_runtime->paint_workspace &&
                overlay_runtime->paint_workspace->isValid() &&
                !overlay_runtime->paint_workspace->usesBoundedWorkspace()) {
                const Framebuffer* overlay_source =
                    overlay_runtime->paint_workspace->getDisplayFramebuffer();
                if (!overlay_source || !overlay_source->isValid()) {
                    return true;
                }
                const Texture2D* overlay_texture = overlay_source->getColorTexture();
                const GLuint overlay_texture_id =
                    overlay_texture ? overlay_texture->getID() : 0u;
                if (overlay_texture_id == 0u) {
                    return true;
                }
                return composite_onion_texture(
                    *m_layer_composite_pass,
                    state_for_source_framebuffer(onion_state, *overlay_source),
                    overlay_texture_id,
                    tint,
                    onion_tint_mode,
                    glm::vec4(bg[0], bg[1], bg[2], bg[3]),
                    current_target,
                    next_target,
                    &has_composited_layer);
            }
            return true;
        };

        if (include_onion_skin) {
            for (auto it = source.previous_onion_drawings.rbegin();
                 it != source.previous_onion_drawings.rend();
                 ++it) {
                const std::size_t depth =
                    static_cast<std::size_t>(
                        std::distance(source.previous_onion_drawings.begin(), it.base())) -
                    1u;
                if (!composite_onion_drawing(
                        *it,
                        previous_tint,
                        onion_opacity_for_depth(composition.onion_skin, depth))) {
                    ENGINE_LOG_ERROR(
                        "CompositionRenderer::renderComposition - previous onion composite failed for layer %u drawing=%llu",
                        source.identity.layer_id,
                        static_cast<unsigned long long>(*it));
                    return false;
                }
            }
            for (auto it = source.next_onion_drawings.rbegin();
                 it != source.next_onion_drawings.rend();
                 ++it) {
                const std::size_t depth =
                    static_cast<std::size_t>(
                        std::distance(source.next_onion_drawings.begin(), it.base())) -
                    1u;
                if (!composite_onion_drawing(
                        *it,
                        next_tint,
                        onion_opacity_for_depth(composition.onion_skin, depth))) {
                    ENGINE_LOG_ERROR(
                        "CompositionRenderer::renderComposition - next onion composite failed for layer %u drawing=%llu",
                        source.identity.layer_id,
                        static_cast<unsigned long long>(*it));
                    return false;
                }
            }
        }

        auto composite_source_framebuffer =
            [&](const Framebuffer& source_framebuffer,
                LayerCompositeState composite_state) -> bool {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] CompositionRenderer::resolve layer=%u drawing=%llu frame=%lld runtime=%p runtime_canvas=%p runtime_size=%ux%u source_size=%ux%u source_origin=(%.1f,%.1f) texture_size=%ux%u",
                    source.identity.layer_id,
                    static_cast<unsigned long long>(source.identity.drawing_id),
                    static_cast<long long>(source.identity.frame_index),
                    static_cast<const void*>(source.runtime_state),
                    source.runtime_state && source.runtime_state->paint_workspace
                        ? static_cast<const void*>(source.runtime_state->paint_workspace.get())
                        : nullptr,
                    source.runtime_state ? source.runtime_state->width : 0u,
                    source.runtime_state ? source.runtime_state->height : 0u,
                    composite_state.source_width,
                    composite_state.source_height,
                    composite_state.source_origin.x,
                    composite_state.source_origin.y,
                    composite_state.source_texture_width,
                    composite_state.source_texture_height);
            }

            const Framebuffer* mask_source = &source_framebuffer;
            if (!apply_mask_hook(source, &mask_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - mask hook failed for layer %u",
                    source.identity.layer_id);
                return false;
            }

            const Framebuffer* effect_source = nullptr;
            if (!execute_layer_effect_chain(
                    m_effect_pass,
                    *source.layer,
                    *mask_source,
                    &m_effect_output,
                    &m_effect_scratch,
                    &effect_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - effect chain failed for layer %u",
                    source.identity.layer_id);
                return false;
            }
            if (!effect_source || !effect_source->isValid()) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing effect source for layer %u",
                    source.identity.layer_id);
                return false;
            }

            if (!apply_adjustment_hook(source, *effect_source)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - adjustment hook failed for layer %u",
                    source.identity.layer_id);
                return false;
            }

            composite_state.source_texture_width =
                static_cast<std::uint32_t>(effect_source->getWidth());
            composite_state.source_texture_height =
                static_cast<std::uint32_t>(effect_source->getHeight());
            const Texture2D* source_texture = effect_source->getColorTexture();
            const GLuint layer_texture = source_texture ? source_texture->getID() : 0u;
            if (layer_texture == 0u) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - missing source texture for layer %u",
                    source.identity.layer_id);
                return false;
            }
            if (render_debug_enabled()) {
                char label[128];
                std::snprintf(
                    label,
                    sizeof(label),
                    "composition=%u layer=%u source",
                    composition.id,
                    source.identity.layer_id);
                render_debug_log_texture_summary(
                    label,
                    layer_texture,
                    effect_source->getWidth(),
                    effect_source->getHeight());
            }
            if (!composite_layer_texture(
                    *m_layer_composite_pass,
                    composite_state,
                    layer_texture,
                    glm::vec4(bg[0], bg[1], bg[2], bg[3]),
                    current_target,
                    next_target,
                    &has_composited_layer)) {
                ENGINE_LOG_ERROR(
                    "CompositionRenderer::renderComposition - composite failed for layer %u",
                    source.identity.layer_id);
                return false;
            }
            return true;
        };

        if (source.source_framebuffer) {
            if (!composite_source_framebuffer(
                    *source.source_framebuffer,
                    state_for_source_framebuffer(
                        source.composite_state,
                        *source.source_framebuffer))) {
                return false;
            }
        } else if (source.runtime_state &&
                   source.runtime_state->tiled_runtime &&
                   source.runtime_state->tiled_runtime->tileCount() > 0u) {
            tiled_layer_source = ensure_tiled_layer_source_cache(
                m_tiled_layer_source_by_depth,
                render_depth,
                *source.runtime_state);
            if (!tiled_layer_source ||
                !assemble_tiled_layer_source(
                    *m_layer_composite_pass,
                    *source.runtime_state,
                    source.identity.layer_id,
                    source.identity.drawing_id,
                    *tiled_layer_source)) {
                return false;
            }
            if (!composite_source_framebuffer(
                    tiled_layer_source->framebuffer,
                    state_for_source_framebuffer(
                        source.composite_state,
                        tiled_layer_source->framebuffer))) {
                return false;
            }
        } else {
            continue;
        }

        if (render_debug_enabled()) {
            char label[128];
            std::snprintf(
                label,
                sizeof(label),
                "composition=%u after-layer=%u output",
                composition.id,
                source.identity.layer_id);
            const Texture2D* output_texture = current_target->getColorTexture();
            render_debug_log_texture_summary(
                label,
                output_texture ? output_texture->getID() : 0u,
                current_target->getWidth(),
                current_target->getHeight());
        }
    }

    if (preserve_output_target && current_target != &output_target) {
        gl_pass::setOverwriteState(false);
        current_target->bind(false, GL_READ_FRAMEBUFFER);
        output_target.bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            0,
            0,
            current_target->getWidth(),
            current_target->getHeight(),
            0,
            0,
            output_target.getWidth(),
            output_target.getHeight(),
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
        current_target = &output_target;
    }

    if (out_final_output) {
        *out_final_output = current_target;
    }

    render_debug_log_gl_errors("CompositionRenderer::renderComposition");
    return true;
}

const Framebuffer* CompositionRenderer::currentOutput() const {
    if (!m_current_output || !m_current_output->isValid()) {
        return nullptr;
    }
    return m_current_output;
}

} // namespace AnimationAPP
