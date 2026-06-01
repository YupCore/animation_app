#include "project/renderer_project_session.h"

#include "platform/log.h"
#include "rendering/render_target_utils.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <utility>

namespace AnimationAPP
{

namespace {

bool undo_transport_debug_enabled_for_timeline()
{
    static const bool enabled =
        envTruthy(std::getenv("ANIMATIONAPP_UNDO_DEBUG")) ||
        envTruthy(std::getenv("ANIMATIONAPP_INPUT_DEBUG"));
    return enabled;
}

void log_structural_cel_zero_export(const char* label, bool success)
{
    if (!undo_transport_debug_enabled_for_timeline()) {
        return;
    }
    ENGINE_LOG_BRIDGE(
        "structural_cel_command label=%s success=%d exported_payloads=0 exported_bytes=0",
        label ? label : "unknown",
        success ? 1 : 0);
}

} // namespace

    bool RendererProjectSession::moveLayer(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t before_layer_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::move_layer(
                m_projectDocument,
                composition_id,
                layer_id,
                before_layer_id)) {
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setActiveFrame(Renderer& renderer, std::uint32_t composition_id, FrameTime frame)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        const bool frame_changed =
            composition->active_frame.frame_index != frame.frame_index;
        if (!composition->set_active_frame(frame)) {
            return false;
        }
        if (frame_changed) {
            if (composition_id == m_projectDocument.active_composition_id) {
                renderer.resetEditPreviewState();
            }
            renderer.requestFrame();
        }
        return true;
    }

    bool RendererProjectSession::createBlankFrame(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        DrawingId drawing_id = kInvalidDrawingId;
        if (!AnimationAPP::create_blank_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                &drawing_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        const RasterLayer* raster =
            composition ? find_raster_layer_by_layer_id(*composition, layer_id) : nullptr;
        if (!composition || !raster ||
            !rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes) ||
            !m_rasterLayerRuntimes.ensureDrawingRuntime(
                RasterLayerRuntimeKey{composition_id, layer_id, drawing_id},
                raster->width,
                raster->height, &m_brushToolState)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::duplicateDrawing(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        const RasterLayer* raster =
            composition ? find_raster_layer_by_layer_id(*composition, layer_id) : nullptr;
        if (!composition || !raster) {
            return false;
        }
        RasterDrawingResolveResult resolved;
        if (!resolve_drawing_for_frame(*raster, frame, &resolved) ||
            resolved.drawing_id == kInvalidDrawingId) {
            return false;
        }
        const RasterLayerRuntimeState* source_state =
            lookup.find(composition_id, layer_id, resolved.drawing_id);
        if (!source_state) {
            return false;
        }
        std::vector<std::uint8_t> pixels;
        if (!export_raster_runtime_srgb_rgba8(*source_state, &pixels)) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        DrawingId source_drawing_id = kInvalidDrawingId;
        DrawingId new_drawing_id = kInvalidDrawingId;
        if (!AnimationAPP::duplicate_drawing_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                &source_drawing_id,
                &new_drawing_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        composition = find_composition_by_id(m_projectDocument, composition_id);
        const RasterLayer* updated_raster = composition
            ? find_raster_layer_by_layer_id(*composition, layer_id)
            : nullptr;
        if (!composition ||
            !updated_raster ||
            !rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes) ||
            !m_rasterLayerRuntimes.ensureDrawingRuntime(
                RasterLayerRuntimeKey{composition_id, layer_id, new_drawing_id},
                updated_raster->width,
                updated_raster->height, &m_brushToolState)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        RasterLayerRuntimeState* new_state = m_rasterLayerRuntimes.find(
            RasterLayerRuntimeKey{composition_id, layer_id, new_drawing_id});
        if (!new_state ||
            !import_raster_runtime_srgb_rgba8(
                *new_state,
                pixels.data(),
                static_cast<int>(updated_raster->width),
                static_cast<int>(updated_raster->height),
                true)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::createFrameReference(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        DrawingId drawing_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        if (!AnimationAPP::create_frame_reference_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                drawing_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::insertHoldFrame(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            log_structural_cel_zero_export("insert_hold_frame", false);
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        if (!AnimationAPP::insert_hold_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("insert_hold_frame", false);
            return false;
        }
        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("insert_hold_frame", false);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        log_structural_cel_zero_export("insert_hold_frame", true);
        return true;
    }

    bool RendererProjectSession::clearExposure(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            log_structural_cel_zero_export("clear_exposure", false);
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        if (!AnimationAPP::clear_exposure_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("clear_exposure", false);
            return false;
        }
        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("clear_exposure", false);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        log_structural_cel_zero_export("clear_exposure", true);
        return true;
    }

    bool RendererProjectSession::setRasterExposureFrameRange(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range)
    {
        if (!m_hasActiveProject) {
            log_structural_cel_zero_export("set_raster_exposure_frame_range", false);
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        if (!AnimationAPP::set_raster_exposure_frame_range(
                m_projectDocument,
                composition_id,
                layer_id,
                original_start,
                frame_range)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("set_raster_exposure_frame_range", false);
            return false;
        }
        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("set_raster_exposure_frame_range", false);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        log_structural_cel_zero_export("set_raster_exposure_frame_range", true);
        return true;
    }

    bool RendererProjectSession::batchEditRasterExposures(Renderer& renderer, 
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count)
    {
        if (!m_hasActiveProject) {
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.contentDirty(),
        };
        if (!AnimationAPP::batch_edit_raster_exposures(
                m_projectDocument,
                composition_id,
                operation,
                spans,
                span_count)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        log_structural_cel_zero_export("batch_edit_raster_exposures", true);
        return true;
    }

    bool RendererProjectSession::setOnionSkinSettings(Renderer& renderer, 
        std::uint32_t composition_id,
        const OnionSkinSettings& settings)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        OnionSkinSettings normalized = settings;
        normalized.opacity_start =
            std::clamp(normalized.opacity_start, 0.0f, 1.0f);
        normalized.opacity_step =
            std::clamp(normalized.opacity_step, 0.0f, 1.0f);
        for (float& value : normalized.previous_tint_rgba) {
            value = std::clamp(value, 0.0f, 1.0f);
        }
        for (float& value : normalized.next_tint_rgba) {
            value = std::clamp(value, 0.0f, 1.0f);
        }
        if (normalized.sampling != OnionSkinSampling::ByTimelineFrame &&
            normalized.sampling != OnionSkinSampling::ByDistinctDrawing) {
            return false;
        }
        if (normalized.color_mode != OnionSkinColorMode::Color &&
            normalized.color_mode != OnionSkinColorMode::HalfColor &&
            normalized.color_mode != OnionSkinColorMode::Monochrome) {
            return false;
        }

        composition->onion_skin = normalized;
        ++composition->render_revision;
        renderer.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setPaintLayerExposureOptions(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        ExposureCreationMode creation_mode,
        std::uint32_t fixed_exposure_length,
        PrePostBehavior pre_behavior,
        PrePostBehavior post_behavior)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, layer_id)
            : nullptr;
        Layer* layer = composition ? find_layer_by_id(*composition, layer_id) : nullptr;
        if (!composition || !raster || !layer) {
            return false;
        }
        if (creation_mode != ExposureCreationMode::HoldUntilNext &&
            creation_mode != ExposureCreationMode::SingleFrame &&
            creation_mode != ExposureCreationMode::FixedExposure &&
            creation_mode != ExposureCreationMode::ShiftReplace) {
            return false;
        }
        if (pre_behavior != PrePostBehavior::None &&
            pre_behavior != PrePostBehavior::Hold &&
            pre_behavior != PrePostBehavior::Loop &&
            pre_behavior != PrePostBehavior::PingPong) {
            return false;
        }
        if (post_behavior != PrePostBehavior::None &&
            post_behavior != PrePostBehavior::Hold &&
            post_behavior != PrePostBehavior::Loop &&
            post_behavior != PrePostBehavior::PingPong) {
            return false;
        }

        raster->creation_mode = creation_mode;
        raster->fixed_exposure_length =
            std::max(1u, fixed_exposure_length);
        raster->pre_behavior = pre_behavior;
        raster->post_behavior = post_behavior;
        ++raster->drawing_token;
        ++layer->content_revision;
        ++composition->render_revision;
        renderer.invalidateLayerAndParents(composition_id, layer_id);
        renderer.requestFrame();
        return true;
    }

} // namespace AnimationAPP
