#include "project/renderer_project_session.h"

#include "common/undo_transport.h"
#include "common/log.h"
#include "rendering/media/media_source_resolver.h"
#include "rendering/renderer.h"

#include <algorithm>
#include <utility>

namespace AnimationAPP
{

namespace {

std::uint64_t composition_render_revision(
    const ProjectDocument& document,
    std::uint32_t composition_id)
{
    const Composition* composition =
        find_composition_by_id(document, composition_id);
    return composition ? composition->render_revision : 0u;
}

bool composition_render_changed(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint64_t before_revision)
{
    const Composition* composition =
        find_composition_by_id(document, composition_id);
    return composition &&
           composition->render_revision != before_revision;
}

bool import_payload_tiles_to_runtime(
    RasterLayerRuntimeState& runtime,
    const std::vector<RasterPayloadTilePixels>& tiles)
{
    if (!runtime.tiled_runtime || !runtime.tiled_runtime->isInitialized()) {
        return false;
    }
    std::vector<RasterTileLinearRgba16Payload> runtime_tiles;
    runtime_tiles.reserve(tiles.size());
    for (const RasterPayloadTilePixels& tile : tiles) {
        runtime_tiles.push_back(RasterTileLinearRgba16Payload{
            tile.coord,
            tile.width,
            tile.height,
            tile.pixels_top_to_bottom,
        });
    }
    if (!runtime.tiled_runtime->importTilesLinearRgba16(
            runtime_tiles,
            /*pixels_top_to_bottom=*/true)) {
        return false;
    }
    return sync_paint_workspace_from_tiled_runtime(runtime);
}

bool onion_skin_settings_equal(
    const OnionSkinSettings& left,
    const OnionSkinSettings& right)
{
    return left.enabled == right.enabled &&
           left.previous_count == right.previous_count &&
           left.next_count == right.next_count &&
           left.color_mode == right.color_mode &&
           left.opacity_levels_enabled == right.opacity_levels_enabled &&
           left.opacity_start == right.opacity_start &&
           left.opacity_step == right.opacity_step &&
           left.previous_tint_rgba == right.previous_tint_rgba &&
           left.next_tint_rgba == right.next_tint_rgba &&
           left.sampling == right.sampling;
}

bool layer_has_frame_animation(const Layer& layer)
{
    for (const AnimationChannel& channel : layer.animation.channels) {
        if (!channel.keyframes.empty()) {
            return true;
        }
    }
    return false;
}

bool layer_can_contribute_pixels(const Layer& layer, FrameTime frame)
{
    if (!layer.visible || !layer.frame_range.contains(frame)) {
        return false;
    }
    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    return properties.opacity > 0.0f;
}

bool media_frame_requests_equal(
    const MediaFrameRequest& left,
    const MediaFrameRequest& right)
{
    return left.sampling_mode == right.sampling_mode &&
           left.source_frame_index == right.source_frame_index &&
           left.cache_time_units == right.cache_time_units;
}

bool raster_layer_output_changes(
    const Layer& layer,
    FrameTime old_frame,
    FrameTime new_frame)
{
    const RasterLayer* raster = raster_content(layer);
    if (!raster) {
        return false;
    }

    RasterDrawingResolveResult old_resolved;
    RasterDrawingResolveResult new_resolved;
    const bool old_has_drawing =
        resolve_drawing_for_frame(*raster, old_frame, &old_resolved) &&
        old_resolved.drawing_id != kInvalidDrawingId;
    const bool new_has_drawing =
        resolve_drawing_for_frame(*raster, new_frame, &new_resolved) &&
        new_resolved.drawing_id != kInvalidDrawingId;
    if (old_has_drawing != new_has_drawing) {
        return true;
    }
    if (!old_has_drawing) {
        return false;
    }
    return old_resolved.drawing_id != new_resolved.drawing_id;
}

bool media_layer_output_changes(
    const Composition& composition,
    const Layer& layer,
    FrameTime old_frame,
    FrameTime new_frame)
{
    const MediaLayerContent* media = media_content(layer);
    if (!media) {
        return false;
    }

    MediaFrameRequest old_request;
    MediaFrameRequest new_request;
    const bool old_has_sample =
        map_media_frame_request(composition, layer, *media, old_frame, &old_request);
    const bool new_has_sample =
        map_media_frame_request(composition, layer, *media, new_frame, &new_request);
    if (old_has_sample != new_has_sample) {
        return true;
    }
    if (!old_has_sample) {
        return false;
    }
    return !media_frame_requests_equal(old_request, new_request);
}

bool active_composition_output_changes_for_frame(
    const Composition& composition,
    FrameTime old_frame,
    FrameTime new_frame)
{
    if (composition.layers.empty()) {
        return false;
    }
    if (composition.onion_skin.enabled) {
        return true;
    }

    for (const Layer& layer : composition.layers) {
        const bool old_contributes = layer_can_contribute_pixels(layer, old_frame);
        const bool new_contributes = layer_can_contribute_pixels(layer, new_frame);
        if (old_contributes != new_contributes) {
            return true;
        }
        if (!old_contributes && !new_contributes) {
            continue;
        }
        if (layer_has_frame_animation(layer)) {
            return true;
        }

        switch (layer.kind) {
            case LayerKind::Raster:
                if (raster_layer_output_changes(layer, old_frame, new_frame)) {
                    return true;
                }
                break;
            case LayerKind::Media:
                if (media_layer_output_changes(
                        composition,
                        layer,
                        old_frame,
                        new_frame)) {
                    return true;
                }
                break;
            case LayerKind::Composition:
                return true;
            case LayerKind::Audio:
                break;
            case LayerKind::Adjustment:
                return true;
        }
    }
    return false;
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
        const std::uint64_t before_revision =
            composition_render_revision(m_projectDocument, composition_id);
        if (!AnimationAPP::move_layer(
                m_projectDocument,
                composition_id,
                layer_id,
                before_layer_id)) {
            return false;
        }
        if (composition_render_changed(
                m_projectDocument, composition_id, before_revision)) {
            renderer.requestCompositionRender();
        }
        return true;
    }

    bool RendererProjectSession::setActiveFrame(Renderer& renderer, std::uint32_t composition_id, FrameTime frame)
    {
        DrawingId previous_active_drawing_id = kInvalidDrawingId;
        const bool active_composition_frame_change =
            composition_id == m_projectDocument.active_composition_id;
        if (active_composition_frame_change) {
            (void)resolve_active_raster_drawing_id(
                m_projectDocument,
                &previous_active_drawing_id);
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        const FrameTime old_frame = composition->active_frame;
        const bool frame_changed =
            old_frame.to_frame_units() != frame.to_frame_units();
        if (!composition->set_active_frame(frame)) {
            return false;
        }
        if (frame_changed) {
            if (composition_id == m_projectDocument.active_composition_id) {
                DrawingId next_active_drawing_id = kInvalidDrawingId;
                (void)resolve_active_raster_drawing_id(
                    m_projectDocument,
                    &next_active_drawing_id);
                if (previous_active_drawing_id != kInvalidDrawingId &&
                    previous_active_drawing_id != next_active_drawing_id &&
                    !flushAndReleaseEditWorkspace(previous_active_drawing_id)) {
                    return false;
                }
                renderer.resetEditPreviewState();
                if (active_composition_output_changes_for_frame(
                        *composition,
                        old_frame,
                        composition->active_frame)) {
                    renderer.requestCompositionRender();
                }
            } else {
                renderer.requestCompositionRender();
            }
        }
        return true;
    }

    bool RendererProjectSession::createBlankFrame(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        ENGINE_LOG(
            "RendererProjectSession::createBlankFrame - begin composition=%u layer=%u frame=%lld hasProject=%d",
            composition_id,
            layer_id,
            static_cast<long long>(frame.frame_index),
            m_hasActiveProject ? 1 : 0);
        if (!m_hasActiveProject) {
            ENGINE_LOG_ERROR("RendererProjectSession::createBlankFrame - no active project");
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };
        DrawingId drawing_id = kInvalidDrawingId;
        if (!AnimationAPP::create_blank_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                &drawing_id)) {
            ENGINE_LOG_ERROR(
                "RendererProjectSession::createBlankFrame - document rejected blank frame composition=%u layer=%u frame=%lld",
                composition_id,
                layer_id,
                static_cast<long long>(frame.frame_index));
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        ENGINE_LOG(
            "RendererProjectSession::createBlankFrame - document created drawing=%llu",
            static_cast<unsigned long long>(drawing_id));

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
                raster->height, &m_brushToolState) ||
            !syncRuntimePayloadTilesToSessionStore(
                drawing_id,
                raster->width,
                raster->height,
                {})) {
            ENGINE_LOG_ERROR(
                "RendererProjectSession::createBlankFrame - runtime bind failed compositionFound=%d rasterFound=%d drawing=%llu rasterSize=%ux%u",
                composition ? 1 : 0,
                raster ? 1 : 0,
                static_cast<unsigned long long>(drawing_id),
                raster ? raster->width : 0u,
                raster ? raster->height : 0u);
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        renderer.requestCompositionRender();
        ENGINE_LOG(
            "RendererProjectSession::createBlankFrame - success composition=%u layer=%u drawing=%llu",
            composition_id,
            layer_id,
            static_cast<unsigned long long>(drawing_id));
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
        if (!lookup.find(composition_id, layer_id, resolved.drawing_id)) {
            return false;
        }
        if (!ensurePayloadSessionStore()) {
            return false;
        }
        RasterPayloadManifest source_manifest;
        std::vector<RasterPayloadTilePixels> source_tiles;
        if (!m_payloadSessionStore.readPayloadTiles(
                resolved.drawing_id,
                &source_manifest,
                &source_tiles) &&
            (!syncRuntimePayloadToSessionStore(
                 resolved.drawing_id,
                 raster->width,
                 raster->height) ||
             !m_payloadSessionStore.readPayloadTiles(
                 resolved.drawing_id,
                 &source_manifest,
                 &source_tiles))) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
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
            source_manifest.width != updated_raster->width ||
            source_manifest.height != updated_raster->height ||
            !import_payload_tiles_to_runtime(*new_state, source_tiles)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        source_manifest.drawing_id = new_drawing_id;
        if (!m_payloadSessionStore.writePayloadTiles(
                new_drawing_id,
                source_manifest,
                source_tiles)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        renderer.requestCompositionRender();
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
            renderer.m_contentDirty,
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
        renderer.requestCompositionRender();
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
            renderer.m_contentDirty,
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
        renderer.requestCompositionRender();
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
            renderer.m_contentDirty,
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
        renderer.requestCompositionRender();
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
            renderer.m_contentDirty,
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
        renderer.requestCompositionRender();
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
            renderer.m_contentDirty,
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
        renderer.requestCompositionRender();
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
        if (onion_skin_settings_equal(composition->onion_skin, normalized)) {
            return true;
        }

        composition->onion_skin = normalized;
        ++composition->render_revision;
        renderer.requestCompositionRender();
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
        (void)renderer;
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
        return true;
    }

} // namespace AnimationAPP
