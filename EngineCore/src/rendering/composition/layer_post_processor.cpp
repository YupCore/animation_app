#include "rendering/composition/layer_post_processor.h"

#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <glm.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace AnimationAPP {

struct LayerPostProcessor::EffectChainInstanceState {
  Framebuffer output_a;
  Framebuffer output_b;
  std::unordered_map<std::string, Framebuffer> scratch_buffers;
  Framebuffer previous_output;
  std::string package_hash;
  bool history_valid = false;
  std::int64_t last_frame_units = std::numeric_limits<std::int64_t>::min();
};

struct LayerPostProcessor::PreparedMaskCoverage {
  const Framebuffer* coverage_framebuffer = nullptr;
  Framebuffer* apply_output_framebuffer = nullptr;
  bool applied_any = false;
};

namespace {

void append_stage_step(
    std::vector<LayerStepResult>* steps,
    const LayerPostProcessStageResult& stage) {
  if (!steps || !stage.executed) {
    return;
  }
  steps->push_back(LayerStepResult{
      stage.kind,
      LayerRenderOutputPlacement::LayerContent,
      stage.input_framebuffer,
      stage.output_framebuffer,
      stage.from_cache,
      LayerRenderTransform{},
      BlendMode::Normal,
  });
}

bool has_effect_stage(const LayerPostProcessRequest& request) {
  return request.layer &&
         request.layer->effect_stack.has_enabled_effects();
}

bool has_mask_stage(const LayerPostProcessRequest& request) {
  if (!request.mask_sources) {
    return false;
  }
  for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
    if (mask_source.slot.source_layer_id != 0u &&
        mask_source.slot.enabled &&
        mask_source.slot.mode != LayerMaskMode::None) {
      return true;
    }
  }
  return false;
}

bool raster_source_is_being_drawn(const LayerPostProcessRequest& request) {
  if (!request.raster_source) {
    return false;
  }
  const RasterLayerRuntimeState* runtime = request.raster_source->runtime_state;
  if (!runtime || !runtime->paint_workspace) {
    return false;
  }
  return runtime->paint_workspace->isDrawing();
}

[[nodiscard]] std::uint64_t make_instance_key(
    std::uint32_t layer_id,
    std::uint32_t effect_index) {
  return (static_cast<std::uint64_t>(layer_id) << 32u) |
         static_cast<std::uint64_t>(effect_index);
}

[[nodiscard]] bool effect_chain_has_temporal_dependency(const Layer& layer) {
  for (const Effect& effect : layer.effect_stack.effects) {
    if (effect.enabled &&
        (effect.time_dependent || effect.samples_previous)) {
      return true;
    }
  }
  return false;
}

void clear_scratch_buffer(Framebuffer& framebuffer, std::string_view clear_mode) {
  if (clear_mode == "white") {
    GlHelpers::clearFramebuffer(framebuffer, 1.0f, 1.0f, 1.0f, 1.0f);
    return;
  }
  if (clear_mode == "black") {
    GlHelpers::clearFramebuffer(framebuffer, 0.0f, 0.0f, 0.0f, 1.0f);
    return;
  }
  if (clear_mode == "transparent") {
    GlHelpers::clearFramebuffer(framebuffer, 0.0f, 0.0f, 0.0f, 0.0f);
  }
}

[[nodiscard]] bool ensure_effect_output_target(
    Framebuffer& framebuffer,
    const char* label,
    int width,
    int height) {
  return ensure_framebuffer_target(
      framebuffer,
      label,
      make_composition_output_desc(width, height));
}

}  // namespace

LayerPostProcessor::LayerPostProcessor(
    EffectExecutor* effect_executor,
    const EffectPackageIndex* effect_package_index,
    EvaluatedEffectsCache* evaluated_effects_cache)
    : m_effect_executor(effect_executor),
      m_effect_package_index(effect_package_index),
      m_disk_cache(),
      m_evaluated_effects_cache(evaluated_effects_cache) {}

LayerPostProcessor::~LayerPostProcessor() = default;

bool LayerPostProcessor::buildLayerContent(
    const LayerPostProcessRequest& request,
    const LayerRenderTransform& render_transform,
    std::vector<LayerStepResult>* out_steps) {
  if (!out_steps ||
      !request.source_framebuffer ||
      !request.source_framebuffer->isValid()) {
    return false;
  }

  out_steps->push_back(LayerStepResult{
      LayerStepKind::RenderLayer,
      LayerRenderOutputPlacement::LayerContent,
      nullptr,
      request.source_framebuffer,
      false,
      LayerRenderTransform{},
      BlendMode::Normal,
  });

  LayerPostProcessRequest process_request = request;
  process_request.render_transform = &render_transform;
  const Framebuffer* processed_source = nullptr;
  if (!process(process_request, &processed_source, out_steps)) {
    return false;
  }
  if (!processed_source || !processed_source->isValid()) {
    return false;
  }

  out_steps->push_back(LayerStepResult{
      LayerStepKind::CompositeItem,
      LayerRenderOutputPlacement::LayerContent,
      nullptr,
      processed_source,
      false,
      render_transform_for_source_framebuffer(
          render_transform,
          *processed_source),
      request.layer->blend_mode,
  });
  return true;
}

bool LayerPostProcessor::process(
    const LayerPostProcessRequest& request,
    const Framebuffer** out_result_framebuffer,
    std::vector<LayerStepResult>* out_steps) {
  if (!out_result_framebuffer) {
    return false;
  }
  *out_result_framebuffer = nullptr;

  if (!request.layer ||
      !request.source_framebuffer ||
      !request.source_framebuffer->isValid()) {
    return false;
  }

  const bool adjustment_layer =
      request.layer && is_adjustment_layer(*request.layer);
  const bool has_effects = has_effect_stage(request);
  const Framebuffer* current_source = request.source_framebuffer;
  const Framebuffer* effect_backdrop = nullptr;
  PreparedMaskCoverage prepared_mask;
  LayerPostProcessStageResult stage;

  if (adjustment_layer && has_effects) {
    if (!executeBackdropCaptureStage(
            request,
            current_source,
            &stage,
            &effect_backdrop)) {
      return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed && stage.output_framebuffer) {
      current_source = stage.output_framebuffer;
    } else {
      effect_backdrop = current_source;
    }
  }

  if (has_mask_stage(request) &&
      !buildMaskCoverage(
          request,
          current_source->getWidth(),
          current_source->getHeight(),
          &prepared_mask)) {
    return false;
  }

  if (adjustment_layer && prepared_mask.applied_any && has_effects) {
    if (!executeMaskStage(current_source, prepared_mask, &stage)) {
      return false;
    }
    append_stage_step(out_steps, stage);
    if (stage.executed && stage.output_framebuffer) {
      current_source = stage.output_framebuffer;
    }
  }

  if (!executeEffectStage(
          request,
          current_source,
          adjustment_layer ? effect_backdrop : nullptr,
          prepared_mask.coverage_framebuffer,
          adjustment_layer || prepared_mask.applied_any,
          &stage)) {
    return false;
  }
  append_stage_step(out_steps, stage);
  if (stage.executed && stage.output_framebuffer) {
    current_source = stage.output_framebuffer;
  }

  if (!adjustment_layer &&
      prepared_mask.applied_any &&
      !executeMaskStage(current_source, prepared_mask, &stage)) {
    return false;
  }
  if (!adjustment_layer && prepared_mask.applied_any) {
    append_stage_step(out_steps, stage);
    if (stage.executed && stage.output_framebuffer) {
      current_source = stage.output_framebuffer;
    }
  }

  *out_result_framebuffer = current_source;
  return true;
}

void LayerPostProcessor::shutdown() {
  invalidateEffectRuntimes();
  m_disk_cache.shutdown();
  m_backdrop_capture.destroy();
  m_mask_output.destroy();
  m_mask_scratch.destroy();
  m_disk_cache_readback.destroy();
  m_mask_pass.shutdown();
}

void LayerPostProcessor::invalidateEffectRuntimes() {
  for (auto& entry : m_runtimes) {
    if (entry.second) {
      entry.second->shutdown();
    }
  }
  m_runtimes.clear();
  m_effect_instances.clear();
  m_layer_effect_revisions.clear();
}

bool LayerPostProcessor::executeBackdropCaptureStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    LayerPostProcessStageResult* out_stage,
    const Framebuffer** out_backdrop_framebuffer) {
  if (!out_stage || !out_backdrop_framebuffer || !input_framebuffer ||
      !input_framebuffer->isValid()) {
    return false;
  }
  *out_stage = {};
  *out_backdrop_framebuffer = nullptr;
  if (!request.layer || !is_adjustment_layer(*request.layer)) {
    return true;
  }

  const Framebuffer* backdrop_source =
      request.backdrop_framebuffer && request.backdrop_framebuffer->isValid()
          ? request.backdrop_framebuffer
          : input_framebuffer;
  if (!ensure_effect_output_target(
          m_backdrop_capture,
          "AdjustmentBackdropCapture",
          backdrop_source->getWidth(),
          backdrop_source->getHeight())) {
    return false;
  }
  if (!GlHelpers::copyFramebufferColor(*backdrop_source, m_backdrop_capture)) {
    return false;
  }

  out_stage->kind = LayerStepKind::RenderLayer;
  out_stage->input_framebuffer = backdrop_source;
  out_stage->output_framebuffer = &m_backdrop_capture;
  out_stage->executed = true;
  *out_backdrop_framebuffer = &m_backdrop_capture;
  return true;
}

bool LayerPostProcessor::buildMaskCoverage(
    const LayerPostProcessRequest& request,
    int width,
    int height,
    PreparedMaskCoverage* out_coverage) {
  if (!out_coverage) {
    return false;
  }
  *out_coverage = {};
  if (!has_mask_stage(request)) {
    return true;
  }
  if (!request.render_transform || !request.mask_sources ||
      !ensureMaskTarget(width, height)) {
    return false;
  }

  const LayerMaskSourceInput* first_active_mask = nullptr;
  for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
    if (mask_source.slot.source_layer_id != 0u &&
        mask_source.slot.enabled &&
        mask_source.slot.mode != LayerMaskMode::None) {
      first_active_mask = &mask_source;
      break;
    }
  }
  if (!first_active_mask) {
    return true;
  }

  const float initial_coverage =
      first_active_mask->slot.mode == LayerMaskMode::Subtract ||
              first_active_mask->slot.mode == LayerMaskMode::Intersect ||
              first_active_mask->slot.mode == LayerMaskMode::Darken
          ? 1.0f
          : 0.0f;
  GlHelpers::clearFramebuffer(
      m_mask_output,
      initial_coverage,
      initial_coverage,
      initial_coverage,
      initial_coverage);

  const Framebuffer* current_coverage = &m_mask_output;
  Framebuffer* current_output = &m_mask_scratch;
  bool applied_any = false;
  for (const LayerMaskSourceInput& mask_source : *request.mask_sources) {
    if (mask_source.slot.source_layer_id == 0u ||
        !mask_source.slot.enabled ||
        mask_source.slot.mode == LayerMaskMode::None) {
      continue;
    }
    if (!m_mask_pass.combineCoverage(LayerMaskPassRequest{
            request.render_transform,
            current_coverage,
            &mask_source.slot,
            mask_source.source_framebuffer ? &mask_source.render_transform
                                           : nullptr,
            mask_source.source_framebuffer,
            current_output,
        })) {
      return false;
    }
    applied_any = true;
    current_coverage = current_output;
    current_output =
        current_output == &m_mask_output ? &m_mask_scratch : &m_mask_output;
  }

  out_coverage->coverage_framebuffer = current_coverage;
  out_coverage->apply_output_framebuffer = current_output;
  out_coverage->applied_any = applied_any;
  return true;
}

bool LayerPostProcessor::tryLoadEffectResultFromDiskCacheOrLocal(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    Framebuffer* cache_write_target,
    LayerPostProcessStageResult* out_stage) {
  if (!request.cache_key ||
      !out_stage ||
      !input_framebuffer ||
      !input_framebuffer->isValid()) {
    return false;
  }

  Framebuffer* disk_target = cache_write_target;
  if (!disk_target) {
    if (!ensure_effect_output_target(
            m_disk_cache_readback,
            "LayerEffectDiskCacheReadback",
            input_framebuffer->getWidth(),
            input_framebuffer->getHeight())) {
      return false;
    }
    disk_target = &m_disk_cache_readback;
  }

  if (!m_disk_cache.loadInto(*request.cache_key, *disk_target)) {
    return false;
  }
  if (request.cache) {
    request.cache->markFilled(*request.cache_key);
  }
  out_stage->output_framebuffer = disk_target;
  out_stage->from_cache = true;
  return true;
}

bool LayerPostProcessor::executeEffectStage(
    const LayerPostProcessRequest& request,
    const Framebuffer* input_framebuffer,
    const Framebuffer* backdrop_framebuffer,
    const Framebuffer* mask_framebuffer,
    bool disable_cache,
    LayerPostProcessStageResult* out_stage) {
  if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
    return false;
  }
  *out_stage = {};
  if (!has_effect_stage(request)) {
    return true;
  }

  out_stage->kind = LayerStepKind::ApplyEffects;
  out_stage->input_framebuffer = input_framebuffer;
  out_stage->executed = true;

  const bool temporal_chain =
      request.layer != nullptr &&
      effect_chain_has_temporal_dependency(*request.layer);
  const bool force_full_render =
      disable_cache || debug_force_render_enabled() || temporal_chain;
  Framebuffer* cache_write_target = nullptr;
  if (!force_full_render && request.cache && request.cache_key) {
    if (Framebuffer* cached = request.cache->find(*request.cache_key)) {
      out_stage->output_framebuffer = cached;
      out_stage->from_cache = true;
      return true;
    }
    cache_write_target = request.cache->acquireWriteTarget(
        *request.cache_key,
        input_framebuffer->getWidth(),
        input_framebuffer->getHeight());
  }
  if (!force_full_render &&
      request.cache_key &&
      tryLoadEffectResultFromDiskCacheOrLocal(
          request,
          input_framebuffer,
          cache_write_target,
          out_stage)) {
    return true;
  }

  const Framebuffer* effect_result = nullptr;
  bool applied_effect = false;
  if (!executeEffectChain(
          *request.layer,
          request.frame,
          *input_framebuffer,
          backdrop_framebuffer,
          mask_framebuffer,
          &applied_effect,
          &effect_result)) {
    return false;
  }
  if (!effect_result || !effect_result->isValid()) {
    return false;
  }

  const Framebuffer* stage_output = effect_result;
  if (!force_full_render && request.cache_key && cache_write_target) {
    if (GlHelpers::copyFramebufferColor(*effect_result, *cache_write_target)) {
      request.cache->markFilled(*request.cache_key);
      stage_output = cache_write_target;
      out_stage->from_cache = true;
    }
  }
  if (!force_full_render &&
      applied_effect &&
      request.cache &&
      request.cache_key &&
      !raster_source_is_being_drawn(request)) {
    m_disk_cache.store(*request.cache_key, *stage_output);
  }

  out_stage->output_framebuffer = stage_output;
  return true;
}

bool LayerPostProcessor::executeMaskStage(
    const Framebuffer* input_framebuffer,
    const PreparedMaskCoverage& coverage,
    LayerPostProcessStageResult* out_stage) {
  if (!out_stage || !input_framebuffer || !input_framebuffer->isValid()) {
    return false;
  }
  *out_stage = {};
  if (!coverage.applied_any) {
    return true;
  }
  if (!coverage.coverage_framebuffer || !coverage.apply_output_framebuffer) {
    return false;
  }

  out_stage->kind = LayerStepKind::ApplyMask;
  out_stage->input_framebuffer = input_framebuffer;
  if (!m_mask_pass.applyCoverage(LayerMaskCoverageApplyRequest{
          input_framebuffer,
          coverage.coverage_framebuffer,
          coverage.apply_output_framebuffer,
      })) {
    return false;
  }
  out_stage->executed = true;
  out_stage->output_framebuffer = coverage.apply_output_framebuffer;
  return true;
}

bool LayerPostProcessor::ensureMaskTarget(int width, int height) {
  if (width <= 0 || height <= 0) {
    return false;
  }
  if (!m_mask_pass.isInitialized() && !m_mask_pass.initialize()) {
    return false;
  }

  const FramebufferDesc desc = make_composition_output_desc(width, height);
  return ensure_framebuffer_target(m_mask_output, "LayerMaskOutput", desc) &&
         ensure_framebuffer_target(m_mask_scratch, "LayerMaskScratch", desc);
}

void LayerPostProcessor::pruneLayerEffectInstances(const Layer& layer) {
  const auto revision_it = m_layer_effect_revisions.find(layer.id);
  if (revision_it != m_layer_effect_revisions.end() &&
      revision_it->second == layer.effect_stack.revision) {
    return;
  }

  for (auto it = m_effect_instances.begin(); it != m_effect_instances.end();) {
    const std::uint32_t instance_layer_id =
        static_cast<std::uint32_t>(it->first >> 32u);
    if (instance_layer_id == layer.id) {
      it = m_effect_instances.erase(it);
    } else {
      ++it;
    }
  }
  m_layer_effect_revisions[layer.id] = layer.effect_stack.revision;
}

EffectPackageRuntime* LayerPostProcessor::findOrCreateRuntime(
    const EffectPackage& package) {
  auto runtime_it = m_runtimes.find(package.id);
  if (runtime_it == m_runtimes.end()) {
    runtime_it = m_runtimes
                     .emplace(
                         package.id,
                         std::make_unique<EffectPackageRuntime>())
                     .first;
  }
  return runtime_it->second.get();
}

LayerPostProcessor::EffectChainInstanceState&
LayerPostProcessor::findOrResetEffectInstance(
    std::uint32_t layer_id,
    std::uint32_t effect_index,
    const EffectPackage& package) {
  const std::uint64_t instance_key = make_instance_key(layer_id, effect_index);
  auto instance_it = m_effect_instances.find(instance_key);
  if (instance_it == m_effect_instances.end()) {
    instance_it = m_effect_instances
                      .emplace(
                          instance_key,
                          std::make_unique<EffectChainInstanceState>())
                      .first;
  }
  EffectChainInstanceState& instance = *instance_it->second;
  if (instance.package_hash != package.last_known_package_hash) {
    instance = EffectChainInstanceState{};
    instance.package_hash = package.last_known_package_hash;
  }
  return instance;
}

bool LayerPostProcessor::ensureScratchBuffers(
    EffectChainInstanceState& instance,
    const EffectPackage& package,
    const Framebuffer& source_framebuffer) {
  for (const EffectScratchBuffer& scratch : package.scratch_buffers) {
    const int scratch_width = std::max(
        1,
        static_cast<int>(std::lround(
            static_cast<float>(source_framebuffer.getWidth()) * scratch.scale)));
    const int scratch_height = std::max(
        1,
        static_cast<int>(std::lround(
            static_cast<float>(source_framebuffer.getHeight()) * scratch.scale)));
    Framebuffer& scratch_target = instance.scratch_buffers[scratch.id];
    if (!ensure_framebuffer_target(
            scratch_target,
            scratch.id.c_str(),
            make_effect_scratch_desc(
                scratch_width,
                scratch_height,
                scratch.format))) {
      return false;
    }
    clear_scratch_buffer(scratch_target, scratch.clear);
  }
  return true;
}

Framebuffer* LayerPostProcessor::resolveOperationOutputTarget(
    EffectChainInstanceState& instance,
    const EffectOperation& operation,
    Framebuffer** io_current_output_target) {
  if (io_current_output_target == nullptr || *io_current_output_target == nullptr) {
    return nullptr;
  }
  if (operation.output == "output") {
    Framebuffer* output = *io_current_output_target;
    *io_current_output_target =
        output == &instance.output_a ? &instance.output_b : &instance.output_a;
    return output;
  }

  constexpr std::string_view kScratchPrefix = "scratch.";
  if (std::string_view(operation.output).rfind(kScratchPrefix, 0u) != 0u) {
    return nullptr;
  }

  const std::string scratch_id =
      operation.output.substr(kScratchPrefix.size());
  const auto scratch_it = instance.scratch_buffers.find(scratch_id);
  if (scratch_it == instance.scratch_buffers.end()) {
    return nullptr;
  }
  return &scratch_it->second;
}

bool LayerPostProcessor::updatePreviousFrameHistory(
    EffectChainInstanceState& instance,
    const Effect& effect,
    FrameTime frame,
    const Framebuffer& effect_output) {
  instance.last_frame_units = frame.to_frame_units();
  if (!effect.samples_previous) {
    instance.history_valid = false;
    return true;
  }
  if (!ensure_effect_output_target(
          instance.previous_output,
          "LayerEffectPrevious",
          effect_output.getWidth(),
          effect_output.getHeight())) {
    return false;
  }
  if (!GlHelpers::copyFramebufferColor(effect_output, instance.previous_output)) {
    return false;
  }
  instance.history_valid = true;
  return true;
}

bool LayerPostProcessor::executeEffectChain(
    const Layer& layer,
    FrameTime frame,
    const Framebuffer& layer_source,
    const Framebuffer* backdrop_framebuffer,
    const Framebuffer* mask_framebuffer,
    bool* out_applied_effect,
    const Framebuffer** out_effect_result) {
  if (!out_effect_result) {
    return false;
  }
  if (out_applied_effect) {
    *out_applied_effect = false;
  }
  if (!layer_source.isValid()) {
    return false;
  }
  if (!layer.effect_stack.has_enabled_effects()) {
    *out_effect_result = &layer_source;
    return true;
  }
  if (!m_effect_executor || !m_effect_package_index) {
    *out_effect_result = &layer_source;
    return true;
  }

  pruneLayerEffectInstances(layer);

  const std::vector<Effect>& evaluated_effects =
      m_evaluated_effects_cache
          ? evaluate_layer_effects_cached(
                *m_evaluated_effects_cache,
                layer,
                frame)
          : evaluate_layer_effects(layer, frame);
  if (render_debug_enabled()) {
    ENGINE_LOG(
        "[render.debug] LayerPostProcessor::executeEffectChain layer=%u frame=%lld effects=%zu",
        layer.id,
        static_cast<long long>(frame.frame_index),
        evaluated_effects.size());
  }
  const Framebuffer* current_source = &layer_source;
  bool applied_effect = false;

  for (std::size_t effect_index = 0u;
       effect_index < evaluated_effects.size();
       ++effect_index) {
    const Effect& effect = evaluated_effects[effect_index];
    if (!effect.enabled || effect.effect_id.empty()) {
      continue;
    }

    const EffectPackage* package =
        m_effect_package_index->find_by_id(effect.effect_id);
    if (!package) {
      if (render_debug_enabled()) {
        ENGINE_LOG_WARN(
            "[render.debug] LayerPostProcessor::executeEffectChain missing package layer=%u effect_index=%zu effect_id=%s",
            layer.id,
            effect_index,
            effect.effect_id.c_str());
      }
      continue;
    }

    EffectPackageRuntime* runtime = findOrCreateRuntime(*package);
    if (!m_effect_executor->prepareRuntime(*package, runtime)) {
      if (render_debug_enabled()) {
        ENGINE_LOG_WARN(
            "[render.debug] LayerPostProcessor::executeEffectChain runtime prepare failed layer=%u effect_index=%zu effect_id=%s",
            layer.id,
            effect_index,
            effect.effect_id.c_str());
      }
      continue;
    }

    EffectChainInstanceState& instance = findOrResetEffectInstance(
        layer.id,
        static_cast<std::uint32_t>(effect_index),
        *package);

    if (!ensure_effect_output_target(
            instance.output_a,
            "LayerEffectOutputA",
            current_source->getWidth(),
            current_source->getHeight()) ||
        !ensure_effect_output_target(
            instance.output_b,
            "LayerEffectOutputB",
            current_source->getWidth(),
            current_source->getHeight())) {
      return false;
    }

    if (!ensureScratchBuffers(instance, *package, *current_source)) {
      return false;
    }

    const bool has_previous =
        effect.samples_previous &&
        instance.history_valid &&
        instance.last_frame_units + 1 == frame.to_frame_units() &&
        ensure_effect_output_target(
            instance.previous_output,
            "LayerEffectPrevious",
            current_source->getWidth(),
            current_source->getHeight());
    const Framebuffer* previous_input = has_previous ? &instance.previous_output : nullptr;

    Framebuffer* current_output_target = &instance.output_a;
    const Framebuffer* effect_output = nullptr;
    for (const EffectOperation& operation : package->implementation.operations) {
      Framebuffer* operation_output = resolveOperationOutputTarget(
          instance,
          operation,
          &current_output_target);
      if (operation_output == nullptr) {
        return false;
      }

      EffectExecutionRequest execute_request;
      execute_request.package = package;
      execute_request.effect = &effect;
      execute_request.operation = &operation;
      execute_request.runtime = runtime;
      execute_request.images.input = current_source;
      execute_request.images.backdrop = backdrop_framebuffer;
      execute_request.images.mask = mask_framebuffer;
      execute_request.images.previous = previous_input;
      execute_request.images.scratch_buffers = &instance.scratch_buffers;
      execute_request.time.time_seconds =
          static_cast<float>(frame.to_seconds(60u, 1u));
      execute_request.time.frame_index =
          static_cast<std::int32_t>(frame.frame_index);
      execute_request.time.frame_rate = 60.0f;
      execute_request.output = operation_output;
      if (!m_effect_executor->execute(execute_request)) {
        return false;
      }
      if (operation.output == "output") {
        effect_output = operation_output;
      }
    }

    if (!effect_output || !effect_output->isValid()) {
      if (render_debug_enabled()) {
        ENGINE_LOG_WARN(
            "[render.debug] LayerPostProcessor::executeEffectChain no effect output layer=%u effect_index=%zu effect_id=%s",
            layer.id,
            effect_index,
            effect.effect_id.c_str());
      }
      continue;
    }
    if (!updatePreviousFrameHistory(
            instance,
            effect,
            frame,
            *effect_output)) {
      return false;
    }

    current_source = effect_output;
    applied_effect = true;
  }

  if (out_applied_effect) {
    *out_applied_effect = applied_effect;
  }
  *out_effect_result = applied_effect ? current_source : &layer_source;
  return true;
}

}  // namespace AnimationAPP
