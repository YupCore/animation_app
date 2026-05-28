#include "engine/engine_instance.h"

#include "engine_api.h"
#include "platform/log.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

namespace AnimationAPP {

std::unique_ptr<EngineInstance> EngineInstance::create(const EngineInitParams* params)
{
    if (!params) {
        return nullptr;
    }

    if (params->log_callback) {
        setLogCallback(params->log_callback);
    }

    Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path ? params->docs_path : "");

    auto instance = std::make_unique<EngineInstance>();
    if (!instance->m_renderer->initEngine(params)) {
        return nullptr;
    }
    return instance;
}

EngineInstance::EngineInstance()
    : m_renderer(std::make_unique<Renderer>())
{
}

EngineInstance::~EngineInstance()
{
    shutdown();
}

bool EngineInstance::initEngine(const EngineInitParams* params)
{
    if (!m_renderer) {
        m_renderer = std::make_unique<Renderer>();
    }
    return m_renderer->initEngine(params);
}

void EngineInstance::shutdown()
{
    if (m_renderer) {
        m_renderer->shutdown();
        m_renderer.reset();
    }
}

Renderer& EngineInstance::renderer()
{
    return *m_renderer;
}

const Renderer& EngineInstance::renderer() const
{
    return *m_renderer;
}

void EngineInstance::setViewport(int x, int y, int width, int height)
{
    m_renderer->setViewport(x, y, width, height);
}

bool EngineInstance::setViewportCameraContext(const EngineViewportCameraContext& context)
{
    return m_renderer->setViewportCameraContext(context);
}

bool EngineInstance::panViewportByOutput(double output_dx, double output_dy)
{
    return m_renderer->panViewportByOutput(output_dx, output_dy);
}

bool EngineInstance::zoomViewportAtOutput(
    double anchor_output_x,
    double anchor_output_y,
    double zoom_factor)
{
    return m_renderer->zoomViewportAtOutput(
        anchor_output_x,
        anchor_output_y,
        zoom_factor);
}

bool EngineInstance::resetViewportCamera()
{
    return m_renderer->resetViewportCamera();
}

bool EngineInstance::setViewportActualSize()
{
    return m_renderer->setViewportActualSize();
}

bool EngineInstance::getViewportCameraSnapshot(
    EngineViewportCameraSnapshot* out_snapshot) const
{
    return m_renderer->getViewportCameraSnapshot(out_snapshot);
}

void EngineInstance::readPixels(void* dst, int stride)
{
    m_renderer->readPixels(dst, stride);
}

int EngineInstance::viewportWidth() const
{
    return m_renderer->getViewportWidth();
}

int EngineInstance::viewportHeight() const
{
    return m_renderer->getViewportHeight();
}

std::uint32_t EngineInstance::activeCompositionId() const
{
    return m_renderer->activeCompositionId();
}

std::int64_t EngineInstance::activeFrameIndex() const
{
    return m_renderer->activeFrameIndex();
}

bool EngineInstance::hasActiveProject() const
{
    return m_renderer->hasActiveProject();
}

bool EngineInstance::needsContinuousRendering() const
{
    return m_renderer->needsContinuousRendering();
}

RenderFrameResult EngineInstance::renderFrame(bool force_present)
{
    return m_renderer->renderFrame(force_present);
}

void EngineInstance::requestFrame()
{
    m_renderer->requestFrame();
}

bool EngineInstance::renderThumbnailRgba8(
    const EngineThumbnailRequest& request,
    std::uint8_t* out_pixels,
    std::size_t out_pixel_bytes,
    EngineThumbnailResult* out_result)
{
    return m_renderer->renderThumbnailRgba8(
        request,
        out_pixels,
        out_pixel_bytes,
        out_result);
}

bool EngineInstance::handlePointer(const EnginePointerEvent& event)
{
    return m_renderer->handlePointer(event);
}

PaintLayerRuntime* EngineInstance::getActivePaintLayerRuntime()
{
    return m_renderer->getActivePaintLayerRuntime();
}

bool EngineInstance::createProject(const CompositionCreateParams& settings)
{
    return m_renderer->createProject(settings);
}

bool EngineInstance::getProjectSnapshot(
    EngineProjectSnapshot* out_snapshot,
    EngineCompositionSummary* out_compositions,
    std::uint32_t composition_capacity) const
{
    return m_renderer->getProjectSnapshot(
        out_snapshot,
        out_compositions,
        composition_capacity);
}

bool EngineInstance::saveProjectToFile(const std::string& path)
{
    return m_renderer->saveProjectToFile(path);
}

bool EngineInstance::loadProjectFromFile(const std::string& path)
{
    return m_renderer->loadProjectFromFile(path);
}

bool EngineInstance::importImageToActiveRasterLayer(
    const char* path,
    bool fit_to_layer_bounds)
{
    return m_renderer->importImageToActiveRasterLayer(
        path,
        fit_to_layer_bounds);
}

bool EngineInstance::createComposition(
    const CompositionCreateParams& params,
    std::uint32_t* out_composition_id)
{
    return m_renderer->createComposition(params, out_composition_id);
}

bool EngineInstance::updateCompositionSettings(
    std::uint32_t composition_id,
    const CompositionCreateParams& settings)
{
    return m_renderer->updateCompositionSettings(composition_id, settings);
}

bool EngineInstance::renameComposition(
    std::uint32_t composition_id,
    const std::string& name)
{
    return m_renderer->renameComposition(composition_id, name);
}

bool EngineInstance::deleteComposition(std::uint32_t composition_id)
{
    return m_renderer->deleteComposition(composition_id);
}

bool EngineInstance::setDefaultComposition(std::uint32_t composition_id)
{
    return m_renderer->setDefaultComposition(composition_id);
}

bool EngineInstance::createRasterLayer(
    std::uint32_t composition_id,
    ExposureCreationMode creation_mode,
    std::uint32_t label_slot,
    std::uint32_t* out_layer_id)
{
    return m_renderer->createRasterLayer(
        composition_id,
        creation_mode,
        label_slot,
        out_layer_id);
}

bool EngineInstance::createCompositionLayer(
    std::uint32_t parent_composition_id,
    std::uint32_t source_composition_id,
    std::uint32_t label_slot,
    std::uint32_t* out_layer_id)
{
    return m_renderer->createCompositionLayer(
        parent_composition_id,
        source_composition_id,
        label_slot,
        out_layer_id);
}

bool EngineInstance::precomposeLayers(
    std::uint32_t parent_composition_id,
    const std::uint32_t* layer_ids,
    std::size_t layer_count,
    const std::string& name,
    std::uint32_t label_slot,
    std::uint32_t* out_composition_id,
    std::uint32_t* out_layer_id)
{
    return m_renderer->precomposeLayers(
        parent_composition_id,
        layer_ids,
        layer_count,
        name,
        label_slot,
        out_composition_id,
        out_layer_id);
}

bool EngineInstance::setActiveComposition(std::uint32_t composition_id)
{
    return m_renderer->setActiveComposition(composition_id);
}

bool EngineInstance::setActiveLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    return m_renderer->setActiveLayer(composition_id, layer_id);
}

bool EngineInstance::setActiveFrame(
    std::uint32_t composition_id,
    FrameTime frame)
{
    return m_renderer->setActiveFrame(composition_id, frame);
}

bool EngineInstance::getCompositionLayers(
    std::uint32_t composition_id,
    EngineCompositionLayerList* out_list,
    EngineLayerSummary* out_layers,
    std::uint32_t layer_capacity) const
{
    return m_renderer->getCompositionLayers(
        composition_id,
        out_list,
        out_layers,
        layer_capacity);
}

bool EngineInstance::getCompositionTimeline(
    std::uint32_t composition_id,
    EngineCompositionTimeline* out_timeline,
    EngineRasterLayerTimeline* out_layers,
    std::uint32_t layer_capacity,
    EngineExposureSpanSummary* out_exposures,
    std::uint32_t exposure_capacity) const
{
    return m_renderer->getCompositionTimeline(
        composition_id,
        out_timeline,
        out_layers,
        layer_capacity,
        out_exposures,
        exposure_capacity);
}

bool EngineInstance::renameLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const std::string& name)
{
    return m_renderer->renameLayer(composition_id, layer_id, name);
}

bool EngineInstance::setLayerLabelSlot(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t label_slot)
{
    return m_renderer->setLayerLabelSlot(composition_id, layer_id, label_slot);
}

bool EngineInstance::setLayerVisible(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    bool visible)
{
    return m_renderer->setLayerVisible(composition_id, layer_id, visible);
}

bool EngineInstance::setLayerFrameRange(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameRange frame_range)
{
    return m_renderer->setLayerFrameRange(
        composition_id,
        layer_id,
        frame_range);
}

bool EngineInstance::setLayerProperties(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    const LayerTransform& transform,
    float opacity)
{
    return m_renderer->setLayerProperties(
        composition_id,
        layer_id,
        transform,
        opacity);
}

bool EngineInstance::deleteLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    return m_renderer->deleteLayer(composition_id, layer_id);
}

bool EngineInstance::deleteLayerForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_renderer->deleteLayerForUndo(
        composition_id,
        layer_id,
        out_snapshot);
}

bool EngineInstance::deleteCompositionForUndo(
    std::uint32_t composition_id,
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_renderer->deleteCompositionForUndo(
        composition_id,
        out_snapshot);
}

bool EngineInstance::restoreUndoSnapshot(const std::vector<std::uint8_t>& snapshot)
{
    return m_renderer->restoreUndoSnapshot(snapshot);
}

bool EngineInstance::restoreUndoSnapshotPairBefore(
    const std::vector<std::uint8_t>& snapshot_pair)
{
    return m_renderer->restoreUndoSnapshotPairBefore(snapshot_pair);
}

bool EngineInstance::restoreUndoSnapshotPairAfter(
    const std::vector<std::uint8_t>& snapshot_pair)
{
    return m_renderer->restoreUndoSnapshotPairAfter(snapshot_pair);
}

bool EngineInstance::consumeBrushStrokeUndoSnapshot(
    std::vector<std::uint8_t>* out_snapshot)
{
    return m_renderer->consumeBrushStrokeUndoSnapshot(out_snapshot);
}

bool EngineInstance::undoBrushStroke(const std::vector<std::uint8_t>& snapshot)
{
    return m_renderer->undoBrushStroke(snapshot);
}

bool EngineInstance::redoBrushStroke(const std::vector<std::uint8_t>& snapshot)
{
    return m_renderer->redoBrushStroke(snapshot);
}

bool EngineInstance::releaseBrushStrokeUndoSnapshot(
    const std::vector<std::uint8_t>& snapshot)
{
    return m_renderer->releaseBrushStrokeUndoSnapshot(snapshot);
}

bool EngineInstance::releaseNativeUndoToken(
    const std::vector<std::uint8_t>& token_payload)
{
    return m_renderer->releaseNativeUndoToken(token_payload);
}

bool EngineInstance::moveLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t before_layer_id)
{
    return m_renderer->moveLayer(
        composition_id,
        layer_id,
        before_layer_id);
}

bool EngineInstance::createBlankFrame(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_renderer->createBlankFrame(composition_id, layer_id, frame);
}

bool EngineInstance::createBlankFrameForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_snapshot_pair)
{
    return m_renderer->createBlankFrameForUndo(
        composition_id,
        layer_id,
        frame,
        out_snapshot_pair);
}

bool EngineInstance::insertHoldFrameForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_token)
{
    return m_renderer->insertHoldFrameForUndo(
        composition_id,
        layer_id,
        frame,
        out_token);
}

bool EngineInstance::clearExposureForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_token)
{
    return m_renderer->clearExposureForUndo(
        composition_id,
        layer_id,
        frame,
        out_token);
}

bool EngineInstance::setRasterExposureFrameRangeForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameIndex original_start,
    FrameRange frame_range,
    std::vector<std::uint8_t>* out_token)
{
    return m_renderer->setRasterExposureFrameRangeForUndo(
        composition_id,
        layer_id,
        original_start,
        frame_range,
        out_token);
}

bool EngineInstance::batchEditRasterExposuresForUndo(
    std::uint32_t composition_id,
    RasterCelEditOperation operation,
    const RasterCelEditSpan* spans,
    std::size_t span_count,
    std::vector<std::uint8_t>* out_token)
{
    return m_renderer->batchEditRasterExposuresForUndo(
        composition_id,
        operation,
        spans,
        span_count,
        out_token);
}

bool EngineInstance::duplicateDrawing(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_renderer->duplicateDrawing(composition_id, layer_id, frame);
}

bool EngineInstance::duplicateDrawingForUndo(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    std::vector<std::uint8_t>* out_snapshot_pair)
{
    return m_renderer->duplicateDrawingForUndo(
        composition_id,
        layer_id,
        frame,
        out_snapshot_pair);
}

bool EngineInstance::createFrameReference(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame,
    DrawingId drawing_id)
{
    return m_renderer->createFrameReference(
        composition_id,
        layer_id,
        frame,
        drawing_id);
}

bool EngineInstance::insertHoldFrame(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_renderer->insertHoldFrame(composition_id, layer_id, frame);
}

bool EngineInstance::clearExposure(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameTime frame)
{
    return m_renderer->clearExposure(composition_id, layer_id, frame);
}

bool EngineInstance::setRasterExposureFrameRange(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    FrameIndex original_start,
    FrameRange frame_range)
{
    return m_renderer->setRasterExposureFrameRange(
        composition_id,
        layer_id,
        original_start,
        frame_range);
}

bool EngineInstance::batchEditRasterExposures(
    std::uint32_t composition_id,
    RasterCelEditOperation operation,
    const RasterCelEditSpan* spans,
    std::size_t span_count)
{
    return m_renderer->batchEditRasterExposures(
        composition_id,
        operation,
        spans,
        span_count);
}

bool EngineInstance::getRasterPayloadLibrary(
    std::vector<RasterPayloadDescriptor>* out_payloads) const
{
    return m_renderer->getRasterPayloadLibrary(out_payloads);
}

bool EngineInstance::deleteRasterPayloadReferences(DrawingId drawing_id)
{
    return m_renderer->deleteRasterPayloadReferences(drawing_id);
}

bool EngineInstance::deleteUnusedRasterPayloads()
{
    return m_renderer->deleteUnusedRasterPayloads();
}

bool EngineInstance::setOnionSkinSettings(
    std::uint32_t composition_id,
    const OnionSkinSettings& settings)
{
    return m_renderer->setOnionSkinSettings(composition_id, settings);
}

bool EngineInstance::setPaintLayerExposureOptions(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    ExposureCreationMode creation_mode,
    std::uint32_t fixed_exposure_length,
    PrePostBehavior pre_behavior,
    PrePostBehavior post_behavior)
{
    return m_renderer->setPaintLayerExposureOptions(
        composition_id,
        layer_id,
        creation_mode,
        fixed_exposure_length,
        pre_behavior,
        post_behavior);
}

const BrushSettings* EngineInstance::getBrushSettings() const
{
    return m_renderer->getBrushSettings();
}

void EngineInstance::setBrushSettings(const BrushSettings& settings)
{
    m_renderer->setBrushSettings(settings);
}

int EngineInstance::applyBrushSettings(const BrushSettings& settings)
{
    return m_renderer->applyBrushSettings(settings);
}

bool EngineInstance::loadBrushPreset(const std::string& preset_name)
{
    return m_renderer->loadBrushPreset(preset_name);
}

} // namespace AnimationAPP
