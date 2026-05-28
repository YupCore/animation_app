#include "rendering/renderer.h"

#include <utility>

namespace AnimationAPP
{

    void Renderer::clearBrushStrokeHistory()
    {
        m_projectSession.clearBrushStrokeHistory();
    }

    void Renderer::clearNativeUndoStore()
    {
        m_projectSession.clearNativeUndoStore();
    }

    bool Renderer::captureStructuralTimelineUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.captureStructuralTimelineUndoToken(debug_label, before_document, out_token);
    }

    bool Renderer::capturePixelRuntimeUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<NativeUndoPayloadPixels> after_payloads,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.capturePixelRuntimeUndoToken(debug_label, before_document, after_payloads, out_token);
    }

    bool Renderer::applyProjectDocumentForUndo(
        const ProjectDocument& document,
        const std::vector<NativeUndoPayloadPixels>* payloads)
    {
        return m_projectSession.applyProjectDocumentForUndo(*this, document, payloads);
    }

    bool Renderer::createProject(const CompositionCreateParams& settings)
    {
        return m_projectSession.createProject(*this, settings);
    }

    bool Renderer::getProjectSnapshot(
        EngineProjectSnapshot* out_snapshot,
        EngineCompositionSummary* out_compositions,
        std::uint32_t composition_capacity) const
    {
        return m_projectSession.getProjectSnapshot(out_snapshot, out_compositions, composition_capacity);
    }

    bool Renderer::getCompositionLayers(
        std::uint32_t composition_id,
        EngineCompositionLayerList* out_list,
        EngineLayerSummary* out_layers,
        std::uint32_t layer_capacity) const
    {
        return m_projectSession.getCompositionLayers(composition_id, out_list, out_layers, layer_capacity);
    }

    bool Renderer::getCompositionTimeline(
        std::uint32_t composition_id,
        EngineCompositionTimeline* out_timeline,
        EngineRasterLayerTimeline* out_layers,
        std::uint32_t layer_capacity,
        EngineExposureSpanSummary* out_exposures,
        std::uint32_t exposure_capacity) const
    {
        return m_projectSession.getCompositionTimeline(composition_id, out_timeline, out_layers, layer_capacity, out_exposures, exposure_capacity);
    }

    bool Renderer::updateCompositionSettings(
        std::uint32_t composition_id,
        const CompositionCreateParams& settings)
    {
        return m_projectSession.updateCompositionSettings(*this, composition_id, settings);
    }

    bool Renderer::createComposition(
        const CompositionCreateParams& params,
        std::uint32_t* out_composition_id)
    {
        return m_projectSession.createComposition(*this, params, out_composition_id);
    }

    bool Renderer::setDefaultComposition(std::uint32_t composition_id)
    {
        return m_projectSession.setDefaultComposition(*this, composition_id);
    }

    bool Renderer::renameComposition(
        std::uint32_t composition_id,
        const std::string& name)
    {
        return m_projectSession.renameComposition(composition_id, name);
    }

    bool Renderer::deleteComposition(std::uint32_t composition_id)
    {
        return m_projectSession.deleteComposition(*this, composition_id);
    }

    bool Renderer::createRasterLayer(
        std::uint32_t composition_id,
        ExposureCreationMode creation_mode,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        return m_projectSession.createRasterLayer(*this, composition_id, creation_mode, label_slot, out_layer_id);
    }

    bool Renderer::createCompositionLayer(
        std::uint32_t parent_composition_id,
        std::uint32_t source_composition_id,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        return m_projectSession.createCompositionLayer(*this, parent_composition_id, source_composition_id, label_slot, out_layer_id);
    }

    bool Renderer::precomposeLayers(
        std::uint32_t parent_composition_id,
        const std::uint32_t* layer_ids,
        std::size_t layer_count,
        const std::string& name,
        std::uint32_t label_slot,
        std::uint32_t* out_composition_id,
        std::uint32_t* out_layer_id)
    {
        return m_projectSession.precomposeLayers(*this, parent_composition_id, layer_ids, layer_count, name, label_slot, out_composition_id, out_layer_id);
    }

    bool Renderer::setActiveComposition(std::uint32_t composition_id)
    {
        return m_projectSession.setActiveComposition(*this, composition_id);
    }

    bool Renderer::setActiveLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id)
    {
        return m_projectSession.setActiveLayer(*this, composition_id, layer_id);
    }

    bool Renderer::renameLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const std::string& name)
    {
        return m_projectSession.renameLayer(composition_id, layer_id, name);
    }

    bool Renderer::setLayerLabelSlot(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t label_slot)
    {
        return m_projectSession.setLayerLabelSlot(composition_id, layer_id, label_slot);
    }

    bool Renderer::setLayerVisible(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        bool visible)
    {
        return m_projectSession.setLayerVisible(*this, composition_id, layer_id, visible);
    }

    bool Renderer::setLayerFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameRange frame_range)
    {
        return m_projectSession.setLayerFrameRange(*this, composition_id, layer_id, frame_range);
    }

    bool Renderer::setLayerProperties(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const LayerTransform& transform,
        float opacity)
    {
        return m_projectSession.setLayerProperties(*this, composition_id, layer_id, transform, opacity);
    }

    bool Renderer::deleteLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id)
    {
        return m_projectSession.deleteLayer(*this, composition_id, layer_id);
    }

    bool Renderer::deleteLayerForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        return m_projectSession.deleteLayerForUndo(*this, composition_id, layer_id, out_snapshot);
    }

    bool Renderer::deleteCompositionForUndo(
        std::uint32_t composition_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        return m_projectSession.deleteCompositionForUndo(*this, composition_id, out_snapshot);
    }

    bool Renderer::restoreUndoSnapshot(
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        return m_projectSession.restoreUndoSnapshot(*this, snapshot_payload);
    }

    bool Renderer::restoreUndoSnapshotPairBefore(
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return m_projectSession.restoreUndoSnapshotPairBefore(*this, snapshot_pair_payload);
    }

    bool Renderer::restoreUndoSnapshotPairAfter(
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return m_projectSession.restoreUndoSnapshotPairAfter(*this, snapshot_pair_payload);
    }

    bool Renderer::consumeBrushStrokeUndoSnapshot(
        std::vector<std::uint8_t>* out_snapshot)
    {
        return m_projectSession.consumeBrushStrokeUndoSnapshot(out_snapshot);
    }

    bool Renderer::captureCommittedBrushStrokeUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::vector<PaintStrokeTileChange> changes)
    {
        return m_projectSession.captureCommittedBrushStrokeUndo(*this, composition_id, layer_id, drawing_id, std::move(changes));
    }

    bool Renderer::undoBrushStroke(const std::vector<std::uint8_t>& snapshot_payload)
    {
        return m_projectSession.undoBrushStroke(*this, snapshot_payload);
    }

    bool Renderer::redoBrushStroke(const std::vector<std::uint8_t>& snapshot_payload)
    {
        return m_projectSession.redoBrushStroke(*this, snapshot_payload);
    }

    bool Renderer::releaseBrushStrokeUndoSnapshot(
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        return m_projectSession.releaseBrushStrokeUndoSnapshot(snapshot_payload);
    }

    bool Renderer::applyNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state)
    {
        return m_projectSession.applyNativeUndoToken(*this, token_payload, restore_before_state);
    }

    bool Renderer::releaseNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload)
    {
        return m_projectSession.releaseNativeUndoToken(token_payload);
    }

    bool Renderer::moveLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t before_layer_id)
    {
        return m_projectSession.moveLayer(*this, composition_id, layer_id, before_layer_id);
    }

    bool Renderer::setActiveFrame(std::uint32_t composition_id, FrameTime frame)
    {
        return m_projectSession.setActiveFrame(*this, composition_id, frame);
    }

    bool Renderer::createBlankFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        return m_projectSession.createBlankFrame(*this, composition_id, layer_id, frame);
    }

    bool Renderer::createBlankFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        return m_projectSession.createBlankFrameForUndo(*this, composition_id, layer_id, frame, out_snapshot_pair);
    }

    bool Renderer::insertHoldFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.insertHoldFrameForUndo(*this, composition_id, layer_id, frame, out_token);
    }

    bool Renderer::clearExposureForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.clearExposureForUndo(*this, composition_id, layer_id, frame, out_token);
    }

    bool Renderer::setRasterExposureFrameRangeForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.setRasterExposureFrameRangeForUndo(*this, composition_id, layer_id, original_start, frame_range, out_token);
    }

    bool Renderer::batchEditRasterExposuresForUndo(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count,
        std::vector<std::uint8_t>* out_token)
    {
        return m_projectSession.batchEditRasterExposuresForUndo(*this, composition_id, operation, spans, span_count, out_token);
    }

    bool Renderer::duplicateDrawing(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        return m_projectSession.duplicateDrawing(*this, composition_id, layer_id, frame);
    }

    bool Renderer::duplicateDrawingForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        return m_projectSession.duplicateDrawingForUndo(*this, composition_id, layer_id, frame, out_snapshot_pair);
    }

    bool Renderer::createFrameReference(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        DrawingId drawing_id)
    {
        return m_projectSession.createFrameReference(*this, composition_id, layer_id, frame, drawing_id);
    }

    bool Renderer::insertHoldFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        return m_projectSession.insertHoldFrame(*this, composition_id, layer_id, frame);
    }

    bool Renderer::clearExposure(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        return m_projectSession.clearExposure(*this, composition_id, layer_id, frame);
    }

    bool Renderer::setRasterExposureFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range)
    {
        return m_projectSession.setRasterExposureFrameRange(*this, composition_id, layer_id, original_start, frame_range);
    }

    bool Renderer::batchEditRasterExposures(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count)
    {
        return m_projectSession.batchEditRasterExposures(*this, composition_id, operation, spans, span_count);
    }

    bool Renderer::getRasterPayloadLibrary(
        std::vector<RasterPayloadDescriptor>* out_payloads) const
    {
        return m_projectSession.getRasterPayloadLibrary(out_payloads);
    }

    bool Renderer::deleteRasterPayloadReferences(DrawingId drawing_id)
    {
        return m_projectSession.deleteRasterPayloadReferences(*this, drawing_id);
    }

    bool Renderer::deleteUnusedRasterPayloads()
    {
        return m_projectSession.deleteUnusedRasterPayloads(*this);
    }

    bool Renderer::setOnionSkinSettings(
        std::uint32_t composition_id,
        const OnionSkinSettings& settings)
    {
        return m_projectSession.setOnionSkinSettings(*this, composition_id, settings);
    }

    bool Renderer::setPaintLayerExposureOptions(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        ExposureCreationMode creation_mode,
        std::uint32_t fixed_exposure_length,
        PrePostBehavior pre_behavior,
        PrePostBehavior post_behavior)
    {
        return m_projectSession.setPaintLayerExposureOptions(*this, composition_id, layer_id, creation_mode, fixed_exposure_length, pre_behavior, post_behavior);
    }

    bool Renderer::saveProjectToFile(const std::string& path)
    {
        return m_projectSession.saveProjectToFile(path);
    }

    bool Renderer::loadProjectFromFile(const std::string& path)
    {
        return m_projectSession.loadProjectFromFile(*this, path);
    }

    bool Renderer::importImageToActiveRasterLayer(
        const char* path,
        bool fit_to_layer_bounds)
    {
        return m_projectSession.importImageToActiveRasterLayer(*this, path, fit_to_layer_bounds);
    }

    bool Renderer::saveActiveRasterLayerToFile(const std::string& path)
    {
        return m_projectSession.saveActiveRasterLayerToFile(path);
    }

    bool Renderer::loadActiveRasterLayerFromFile(const std::string& path)
    {
        return m_projectSession.loadActiveRasterLayerFromFile(*this, path);
    }

} // namespace AnimationAPP
