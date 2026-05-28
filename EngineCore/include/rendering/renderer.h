#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/composition_renderer.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"
#include "rendering/paint_edit_session.h"
#include "rendering/brush_tool_state.h"
#include "rendering/readback_buffer.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/present_pass.h"
#include "rendering/raster_layer_runtime.h"
#include "rendering/viewport_camera_math.h"
#include "rendering/viewport_overlay.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

enum class RenderFrameResult {
    kUnchanged,
    kOverlayOnlyPublished,
    kCameraOnlyPublished,
    kPublished,
    kFailed,
};

struct ThumbnailAlphaBounds {
    int min_x = 0;
    int min_y = 0;
    int max_x_exclusive = 0;
    int max_y_exclusive = 0;
    bool has_pixels = false;
};

struct BrushStrokeHistoryEntry {
    std::uint64_t id = 0u;
    std::uint64_t generation = 0u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t layer_width = 0u;
    std::uint32_t layer_height = 0u;
    std::uint32_t brush_type = 0u;
    std::string label;
    std::vector<PaintStrokeTileChange> tiles;
};

enum class NativeUndoEntryKind : std::uint32_t {
    StructuralTimeline = 1u,
    PixelRuntime = 2u,
};

struct NativeUndoPayloadPixels {
    RasterPayloadDescriptor descriptor;
    std::vector<std::uint8_t> pixels;
};

struct NativeUndoEntry {
    std::uint64_t generation = 0u;
    NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
    ProjectDocument before_document;
    ProjectDocument after_document;
    std::vector<NativeUndoPayloadPixels> before_payloads;
    std::vector<NativeUndoPayloadPixels> after_payloads;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool initEngine(const EngineInitParams* params);
    void shutdown();

    RenderFrameResult renderFrame(bool force_present = true);
    bool hasActiveProject() const;

    void setClearColor(float r, float g, float b, float a);
    void clear();

    // Context lifecycle — platform calls these on context loss/restore.
    // Context must be rebound before calling onContextRestored().
    void onContextLost();
    void onContextRestored();

    void setViewport(int x, int y, int width, int height);
    bool setViewportCameraContext(const EngineViewportCameraContext& context);
    bool panViewportByOutput(double output_dx, double output_dy);
    bool zoomViewportAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor);
    bool resetViewportCamera();
    bool setViewportActualSize();
    bool getViewportCameraSnapshot(
        EngineViewportCameraSnapshot* out_snapshot) const;

    // Read the last rendered frame (RGBA, top-to-bottom) into dst.
    // dst must hold at least width * height * 4 bytes.
    // stride is the row pitch in bytes; pass 0 to use width*4.
    void readPixels(void* dst, int stride);

    bool needsContinuousRendering() const; // Call this instead of frameDirty
    void requestFrame();

    // Input — forwarded from Flutter / platform layer.
    bool handlePointer(const EnginePointerEvent& event);

    void setBrushSettings(const BrushSettings& settings);
    const BrushSettings* getBrushSettings() const;
    int applyBrushSettings(const BrushSettings& settings);
    bool loadBrushPreset(const std::string& preset_name);

    inline static ImFont* g_fontIcons = nullptr;

    int& getViewportWidth() { return m_viewportWidth; }
    int& getViewportHeight() { return m_viewportHeight; }
    std::uint32_t activeCompositionId() const;
    std::int64_t activeFrameIndex() const;

    PaintLayerRuntime* getActivePaintLayerRuntime();
    bool createProject(const CompositionCreateParams& settings);
    bool getProjectSnapshot(
        EngineProjectSnapshot* out_snapshot,
        EngineCompositionSummary* out_compositions,
        std::uint32_t composition_capacity) const;
    bool getCompositionLayers(
        std::uint32_t composition_id,
        EngineCompositionLayerList* out_list,
        EngineLayerSummary* out_layers,
        std::uint32_t layer_capacity) const;
    bool getCompositionTimeline(
        std::uint32_t composition_id,
        EngineCompositionTimeline* out_timeline,
        EngineRasterLayerTimeline* out_layers,
        std::uint32_t layer_capacity,
        EngineExposureSpanSummary* out_exposures,
        std::uint32_t exposure_capacity) const;
    bool updateCompositionSettings(
        std::uint32_t composition_id,
        const CompositionCreateParams& settings);
    bool createComposition(
        const CompositionCreateParams& params,
        std::uint32_t* out_composition_id);
    bool renameComposition(std::uint32_t composition_id, const std::string& name);
    bool deleteComposition(std::uint32_t composition_id);
    bool setDefaultComposition(std::uint32_t composition_id);
    bool createRasterLayer(
        std::uint32_t composition_id,
        ExposureCreationMode creation_mode,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id);
    bool createCompositionLayer(
        std::uint32_t parent_composition_id,
        std::uint32_t source_composition_id,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id);
    bool precomposeLayers(
        std::uint32_t parent_composition_id,
        const std::uint32_t* layer_ids,
        std::size_t layer_count,
        const std::string& name,
        std::uint32_t label_slot,
        std::uint32_t* out_composition_id,
        std::uint32_t* out_layer_id);
    bool setActiveComposition(std::uint32_t composition_id);
    bool setActiveLayer(std::uint32_t composition_id, std::uint32_t layer_id);
    bool renameLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const std::string& name);
    bool setLayerLabelSlot(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t label_slot);
    bool setLayerVisible(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        bool visible);
    bool setLayerFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameRange frame_range);
    bool setLayerProperties(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const LayerTransform& transform,
        float opacity);
    bool deleteLayer(std::uint32_t composition_id, std::uint32_t layer_id);
    bool deleteLayerForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::vector<std::uint8_t>* out_snapshot);
    bool deleteCompositionForUndo(
        std::uint32_t composition_id,
        std::vector<std::uint8_t>* out_snapshot);
    bool restoreUndoSnapshot(const std::vector<std::uint8_t>& snapshot);
    bool restoreUndoSnapshotPairBefore(const std::vector<std::uint8_t>& snapshot_pair);
    bool restoreUndoSnapshotPairAfter(const std::vector<std::uint8_t>& snapshot_pair);
    bool consumeBrushStrokeUndoSnapshot(std::vector<std::uint8_t>* out_snapshot);
    bool undoBrushStroke(const std::vector<std::uint8_t>& snapshot);
    bool redoBrushStroke(const std::vector<std::uint8_t>& snapshot);
    bool releaseBrushStrokeUndoSnapshot(const std::vector<std::uint8_t>& snapshot);
    bool applyNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state);
    bool releaseNativeUndoToken(const std::vector<std::uint8_t>& token_payload);
    bool moveLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t before_layer_id);
    bool setActiveFrame(std::uint32_t composition_id, FrameTime frame);
    bool createBlankFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame);
    bool createBlankFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair);
    bool insertHoldFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token);
    bool clearExposureForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token);
    bool setRasterExposureFrameRangeForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range,
        std::vector<std::uint8_t>* out_token);
    bool batchEditRasterExposuresForUndo(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count,
        std::vector<std::uint8_t>* out_token);
    bool duplicateDrawing(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame);
    bool duplicateDrawingForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair);
    bool createFrameReference(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        DrawingId drawing_id);
    bool insertHoldFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame);
    bool clearExposure(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame);
    bool setRasterExposureFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range);
    bool batchEditRasterExposures(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count);
    bool renderThumbnailRgba8(
        const EngineThumbnailRequest& request,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes,
        EngineThumbnailResult* out_result);
    bool getRasterPayloadLibrary(
        std::vector<RasterPayloadDescriptor>* out_payloads) const;
    bool deleteRasterPayloadReferences(DrawingId drawing_id);
    bool deleteUnusedRasterPayloads();
    bool setOnionSkinSettings(
        std::uint32_t composition_id,
        const OnionSkinSettings& settings);
    bool setPaintLayerExposureOptions(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        ExposureCreationMode creation_mode,
        std::uint32_t fixed_exposure_length,
        PrePostBehavior pre_behavior,
        PrePostBehavior post_behavior);
    bool saveProjectToFile(const std::string& path);
    bool loadProjectFromFile(const std::string& path);
    bool importImageToActiveRasterLayer(const char* path, bool fit_to_layer_bounds);
    bool saveActiveRasterLayerToFile(const std::string& path);
    bool loadActiveRasterLayerFromFile(const std::string& path);
    void invalidateActiveCompositionFrameCache();

private:
    struct DirtyState {
        bool content_dirty = false;
        bool camera_dirty = false;
        bool overlay_dirty = false;
    };

    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;
    bool m_hasViewportCameraState = false;
    ViewportSizeD m_cameraViewportSize = {};
    ViewportSizeD m_cameraCompositionSize = {};
    ViewportTransformState m_cameraTransform = {};
    double m_cameraDevicePixelRatio = 1.0;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    RasterLayerRuntimeTable m_rasterLayerRuntimes;
    ProjectDocument m_projectDocument;
    Framebuffer m_renderFBO;
    LayerCompositePass m_layerCompositePass;
    OnionSkinPass m_onionSkinPass;
    EffectPass m_effectPass;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheConfig m_frameCacheConfig{8u, 64u};
    Framebuffer m_activeLayerUnderlayFBO;
    Framebuffer m_thumbnailFBO;
    Framebuffer m_thumbnailSourceFBO;
    std::vector<Framebuffer> m_thumbnailBoundsFBOs;
    FullscreenTriangle m_thumbnailTriangle;
    Shader m_thumbnailShader;
    Shader m_thumbnailBoundsInitShader;
    Shader m_thumbnailBoundsReduceShader;
    GLint m_thumbnailCanvasUniform = -1;
    GLint m_thumbnailCropMinUniform = -1;
    GLint m_thumbnailCropMaxUniform = -1;
    GLint m_thumbnailSourceSizeUniform = -1;
    GLint m_thumbnailBoundsInitCanvasUniform = -1;
    GLint m_thumbnailBoundsInitSourceSizeUniform = -1;
    GLint m_thumbnailBoundsReduceSourceUniform = -1;
    GLint m_thumbnailBoundsReduceSourceSizeUniform = -1;
    PresentPass m_presentPass;
    ReadbackBuffer m_readbackBuffer;
    ViewportOverlay m_viewportOverlay;
    BrushToolState m_brushToolState;

    PaintEditSession m_paintEditSession;
    bool  m_contentDirty        = false;
    bool  m_cameraDirty = false;
    bool m_inputStrokeDirty = false;
    bool m_hasActiveProject = false;
    EnginePointerEvent m_lastBrushPreviewEvent{};
    bool m_hasBrushPreviewEvent = false;
    bool m_overlayDirty = false;
    std::vector<std::uint8_t> m_pendingBrushStrokeUndoToken;
    std::unordered_map<std::uint64_t, BrushStrokeHistoryEntry> m_brushStrokeHistory;
    std::uint64_t m_nextBrushStrokeHistoryId = 1u;
    std::uint64_t m_nextBrushStrokeHistoryGeneration = 1u;
    std::unordered_map<std::uint64_t, NativeUndoEntry> m_nativeUndoEntries;
    std::uint64_t m_nextNativeUndoEntryId = 1u;
    std::uint64_t m_nextNativeUndoEntryGeneration = 1u;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    bool ensureActivePaintLayerRuntime();
    bool ensureActivePaintLayerRuntimeForEdit();
    bool renderActiveCompositionFrame();
    PresentOutputRect resolvePresentOutputRect(
        int output_width,
        int output_height) const;
    bool mapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const;
    bool resolveOutputScaleFromCameraContext(
        double* out_scale_x,
        double* out_scale_y,
        int* out_output_width = nullptr,
        int* out_output_height = nullptr) const;
    DirtyState collectDirtyState(
        bool force_present,
        bool paint_content_dirty) const;
    void clearDirtyState();
    bool renderViewportOverlayFrame();
    bool readFramebufferPixels(Framebuffer& framebuffer, ReadbackBuffer& readback, void* dst, int stride);
    bool initializeOverlay();
    bool routePointerToViewportOverlay(const EnginePointerEvent& event);
    bool routePointerToActiveRasterLayer(const EnginePointerEvent& event);
    bool captureCommittedBrushStrokeUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::vector<PaintStrokeTileChange> changes);
    bool prepareActiveLayerBrushUnderlay(PaintLayerRuntime& active_runtime);
    bool buildActiveBrushTipPreview(BrushTipPreview* out_preview);
    bool ensureThumbnailResources(int output_size);
    bool ensureThumbnailBoundsResources(int source_width, int source_height);
    bool findThumbnailAlphaBoundsGpu(
        const Framebuffer& source_framebuffer,
        ThumbnailAlphaBounds* out_bounds);
    bool renderThumbnailFromFramebuffer(
        const Framebuffer& source_framebuffer,
        bool crop_to_alpha,
        int output_size,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes);
    bool captureStructuralTimelineUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<std::uint8_t>* out_token);
    bool capturePixelRuntimeUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<NativeUndoPayloadPixels> after_payloads,
        std::vector<std::uint8_t>* out_token);
    bool applyProjectDocumentForUndo(
        const ProjectDocument& document,
        const std::vector<NativeUndoPayloadPixels>* payloads = nullptr);
    void clearNativeUndoStore();
    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void resetEditPreviewState();
    void clearBrushStrokeHistory();
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
