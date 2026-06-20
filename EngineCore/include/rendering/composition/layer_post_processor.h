#pragma once

#include "rendering/composition/effect_result_store.h"
#include "rendering/composition/layer_mask_pass.h"
#include "project/effect_package_index.h"
#include "project/layer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/effects/effect_executor.h"
#include "gpu/framebuffer.h"
#include "rendering/layer_render_output.h"
#include "rendering/raster/raster_layer_source_resolver.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace AnimationAPP {

struct LayerMaskSourceInput {
    LayerMaskSlot slot;
    const Framebuffer* source_framebuffer = nullptr;
    LayerRenderTransform render_transform;
};

struct LayerPostProcessRequest {
    const Layer* layer = nullptr;
    FrameTime frame;
    const RasterLayerSourceResult* raster_source = nullptr;
    const Framebuffer* source_framebuffer = nullptr;
    const Framebuffer* backdrop_framebuffer = nullptr;
    FrameCache* cache = nullptr;
    const FrameCacheKey* cache_key = nullptr;
    const std::vector<LayerMaskSourceInput>* mask_sources = nullptr;
    const LayerRenderTransform* render_transform = nullptr;
    std::uint32_t composition_width = 0u;
    std::uint32_t composition_height = 0u;
    std::uint32_t composition_fps_num = 0u;
    std::uint32_t composition_fps_den = 0u;
};

struct LayerPostProcessStageResult {
    LayerStepKind kind = LayerStepKind::RenderLayer;
    const Framebuffer* input_framebuffer = nullptr;
    const Framebuffer* output_framebuffer = nullptr;
    bool from_cache = false;
    bool executed = false;
};

// MASK SYSTEM SEAM — render owner for the mask-apply stage.
// Phase 6 adds a focused mask-apply pass adjacent to this class (or as a
// private helper) that consumes the post-process output framebuffer and the
// resolved raster mask source coverage, then yields the masked layer
// framebuffer for `m_compositor.compositeTexture`. Phase 9 lifts to an
// ordered raster mask stack. The mask apply happens at the layer boundary
// before the parent composition composite — it must NOT be encoded as a
// parent-composite blend mode. See docs/mask_system_phase1_seams.md.
class LayerPostProcessor {
public:
    LayerPostProcessor(
        EffectExecutor* effect_executor = nullptr,
        const EffectPackageIndex* effect_package_index = nullptr,
        EvaluatedEffectsCache* evaluated_effects_cache = nullptr);
    ~LayerPostProcessor();

    bool buildLayerContent(
        const LayerPostProcessRequest& request,
        const LayerRenderTransform& render_transform,
        std::vector<LayerStepResult>* out_steps);
    bool process(
        const LayerPostProcessRequest& request,
        const Framebuffer** out_result_framebuffer,
        std::vector<LayerStepResult>* out_steps);
    void shutdown();
    void invalidateEffectRuntimes();

private:
    struct PreparedMaskCoverage;
    struct EffectChainInstanceState;
    struct TrackedEffectRuntimeSignature;
    struct LayerEffectRuntimeState;

    bool executeBackdropCaptureStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        LayerPostProcessStageResult* out_stage,
        const Framebuffer** out_backdrop_framebuffer);
    bool buildMaskCoverage(
        const LayerPostProcessRequest& request,
        int width,
        int height,
        PreparedMaskCoverage* out_coverage);
    bool tryLoadEffectResultFromStoreOrLocal(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        Framebuffer* cache_write_target,
        LayerPostProcessStageResult* out_stage);
    bool executeEffectStage(
        const LayerPostProcessRequest& request,
        const Framebuffer* input_framebuffer,
        const Framebuffer* backdrop_framebuffer,
        const Framebuffer* mask_framebuffer,
        bool disable_cache,
        LayerPostProcessStageResult* out_stage);
    bool executeMaskStage(
        const Framebuffer* input_framebuffer,
        const PreparedMaskCoverage& coverage,
        LayerPostProcessStageResult* out_stage);
    bool ensureMaskTarget(int width, int height);
    bool executeEffectChain(
        const Layer& layer,
        FrameTime frame,
        const LayerRenderTransform* render_transform,
        std::uint32_t composition_width,
        std::uint32_t composition_height,
        std::uint32_t composition_fps_num,
        std::uint32_t composition_fps_den,
        const Framebuffer& layer_source,
        const Framebuffer* backdrop_framebuffer,
        const Framebuffer* mask_framebuffer,
        bool* out_applied_effect,
        const Framebuffer** out_effect_result);
    [[nodiscard]] EffectPackageRuntime* findOrCreateRuntime(
        const EffectPackage& package);
    [[nodiscard]] EffectChainInstanceState& findOrResetEffectInstance(
        std::uint32_t layer_id,
        std::uint64_t effect_instance_id,
        const EffectPackage& package);
    [[nodiscard]] bool ensureScratchBuffers(
        EffectChainInstanceState& instance,
        const EffectPackage& package,
        const Framebuffer& source_framebuffer);
    [[nodiscard]] Framebuffer* resolveOperationOutputTarget(
        EffectChainInstanceState& instance,
        const EffectOperation& operation,
        Framebuffer** io_current_output_target);
    [[nodiscard]] bool updatePreviousFrameHistory(
        EffectChainInstanceState& instance,
        bool samples_previous,
        FrameTime frame,
        const Framebuffer& effect_output);
    void pruneLayerEffectInstances(const Layer& layer);

public:
    void setEffectResultSessionIdentity(const std::string& session_identity);
    EffectResultStore& effectResultStore() { return m_effect_result_store; }
    const EffectResultStore& effectResultStore() const { return m_effect_result_store; }

private:
    EffectExecutor* m_effect_executor = nullptr;
    const EffectPackageIndex* m_effect_package_index = nullptr;
    EffectResultStore m_effect_result_store;
    LayerMaskPass m_mask_pass;
    Framebuffer m_backdrop_capture;
    Framebuffer m_mask_output;
    Framebuffer m_mask_scratch;
    Framebuffer m_effect_result_readback;
    // Non-owning. When set, evaluate_layer_effects() lookups inside
    // executeEffectChain() are routed through this cache instead of
    // allocating a fresh vector per layer per frame.
    EvaluatedEffectsCache* m_evaluated_effects_cache = nullptr;
    std::unordered_map<std::string, std::unique_ptr<EffectPackageRuntime>>
        m_runtimes;
    std::unordered_map<std::uint64_t, std::unique_ptr<EffectChainInstanceState>>
        m_effect_instances;
    std::unordered_map<std::uint32_t, LayerEffectRuntimeState>
        m_layer_effect_runtime_states;
};

} // namespace AnimationAPP
