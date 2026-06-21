#pragma once

#include "project/project_document.h"
#include "rendering/composition/composition_compositor.h"
#include "rendering/composition/composition_layer_renderer.h"
#include "rendering/composition/composition_layer_source_resolver.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_post_processor.h"
#include "rendering/composition/layer_composite_pass.h"
#include "gpu/framebuffer.h"
#include "rendering/media/media_layer_renderer.h"
#include "rendering/media/media_source_resolver.h"
#include "rendering/overlays/overlay_planner.h"
#include "rendering/raster/raster_layer_renderer.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <string>
#include <vector>

namespace AnimationAPP {

class EffectPackageIndex;
namespace media { struct HardwareCapabilities; }

struct LastCompositionRenderInfo {
    std::uint32_t composition_id = 0u;
    std::int64_t frame_index = 0;
    std::uint32_t output_width = 0u;
    std::uint32_t output_height = 0u;
};

struct CompositionRenderRequest {
    const ProjectDocument* document = nullptr;
    std::uint32_t composition_id = 0u;
    FrameTime frame;
    const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
    std::uint32_t quality_tier = 0u;
    FrameCacheTier cache_tier = FrameCacheTier::CompositionPreview;
    FrameCacheAdmission cache_admission = {};
    std::uint64_t frame_budget_us = 0u;
    bool include_onion_skin = true;
    bool responsive_preview = false;
    std::uint32_t preview_target_width = 0u;
    std::uint32_t preview_target_height = 0u;
};

class CompositionRenderer {
public:
    struct NestedCompositionRenderRequest {
        const ProjectDocument* document = nullptr;
        const Composition* composition = nullptr;
        const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
        FrameTime frame;
        std::size_t layer_end_exclusive = 0u;
        bool include_onion_skin = false;
        bool preserve_output_target = true;
        std::vector<std::uint32_t>* recursion_stack = nullptr;
    };

    CompositionRenderer(
        LayerCompositePass* layer_composite_pass,
        EffectExecutor* effect_executor = nullptr,
        const EffectPackageIndex* effect_package_index = nullptr);

    bool initialize();
    void shutdown();
    void discardMediaSource(const MediaLayerContent& content);

    bool ensureOutputSize(int width, int height);
    bool renderComposition(
        const ProjectDocument& document,
        std::uint32_t composition_id,
        FrameTime frame,
        const RasterLayerRuntimeLookup& runtime_lookup);
    bool renderWithCache(
        FrameCache* cache,
        const CompositionRenderRequest& request);
    bool renderCompositionPrefixToTarget(
        const ProjectDocument& document,
        std::uint32_t composition_id,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameTime frame,
        std::size_t layer_end_exclusive,
        Framebuffer& output_target);
    bool renderChildComposition(
        const NestedCompositionRenderRequest& request,
        Framebuffer& output_target,
        const Framebuffer** out_final_output);

    const Framebuffer* currentOutput() const;
    const LastCompositionRenderInfo& lastRenderInfo() const;
    MediaSourceResolver& mediaSourceResolver() { return m_media_source_resolver; }
    void reloadMediaShaders();
    void invalidateEffectRuntimes();
    void setEffectResultSessionIdentity(const std::string& session_identity);
    void setPreviewFrameDropPolicy(bool allow_frame_drop);
    void setPreviewPlaybackActive(bool active);
    void setHardwareCapabilities(const media::HardwareCapabilities* hardware_caps);
    void setPreferredDecodeBackend(MediaDecodeBackend backend);
    bool hasPendingMediaDecodeWork() const;
    const EffectResultStore& effectResultStore() const {
        return m_layer_post_processor.effectResultStore();
    }

private:
    bool renderDirect(const CompositionRenderRequest& request);
    bool renderSolidLayer(
        const Layer& layer,
        const Composition& composition,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameTime frame,
        FrameCache* cache,
        std::uint32_t quality_tier,
        std::size_t render_depth,
        CompositionCompositor::Session& composite_session);
    bool renderCompositionToTarget(
        const ProjectDocument& document,
        const Composition& composition,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameCache* layer_cache,
        std::uint32_t layer_cache_quality_tier,
        FrameTime frame,
        Framebuffer& output_target,
        std::size_t layer_end_exclusive,
        bool include_onion_skin,
        bool preserve_output_target,
        const glm::mat3& target_to_composition,
        const Framebuffer** out_final_output,
        std::vector<std::uint32_t>& recursion_stack);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    // Cache of evaluate_layer_effects() results, keyed on
    // (layer_id, frame_index, effect_stack_revision). Cleared once per
    // top-level render to bound memory while still covering all per-layer
    // callers inside a single frame. Declared before the renderers that
    // use it so the reference can be wired up at construction time.
    EvaluatedEffectsCache m_evaluated_effects_cache;
    RasterLayerSourceResolver m_raster_source_resolver;
    CompositionLayerSourceResolver m_composition_source_resolver;
    MediaSourceResolver m_media_source_resolver;
    CompositionCompositor m_compositor;
    LayerPostProcessor m_layer_post_processor;
    OverlayPlanner m_overlay_planner;
    RasterLayerRenderer m_raster_layer_renderer;
    CompositionLayerRenderer m_composition_layer_renderer;
    MediaLayerRenderer m_media_layer_renderer;
    // Per-renderer scratch framebuffer used to render Solid layers as
    // a flat color at the active composition's size. Recreated when the
    // composition size changes. Solid layers composite this FBO through
    // the regular layer composite pass with their own blend mode and
    // opacity, so they share the same compositor contract as the other
    // kinds.
    Framebuffer m_solid_output;
    LastCompositionRenderInfo m_last_render_info;
    const EffectPackageIndex* m_effect_package_index = nullptr;
    // Reusable scratch storage for layer-stack-revision and composition
    // recursion tracking. Hoisted from per-frame locals so the underlying
    // vector capacity survives across frames.
    std::vector<std::uint32_t> m_revision_stack;
    std::vector<std::uint32_t> m_recursion_stack;
};

} // namespace AnimationAPP
