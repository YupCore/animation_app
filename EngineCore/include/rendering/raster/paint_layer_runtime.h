#pragma once

#include "engine_api.h"
#include "gpu/uniform_buffer.h"
#include "brush_engine/brush.h"
#include "brush_engine/stroke_pipeline.h"
#include "rendering/raster/brush_tool_state.h"
#include "rendering/raster/brush_program_set.h"
#include "rendering/raster/paint_workspace_window.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/raster/raster_paint_pass.h"
#include "rendering/raster/raster_paint_targets.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/raster/stroke_tile_history.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include <cassert>
#include <cstdint>
#include <glm.hpp>
#include <vector>
#include <memory>

namespace AnimationAPP {

struct PaintEditSessionContext;

/**
 * @brief Leased active-edit workspace for one raster payload.
 *
 * PaintLayerRuntime is not canonical payload truth. Tiled/session-backed
 * payload storage owns durable pixels; this workspace exists only while an
 * edit session needs high-precision brush state and scratch surfaces.
 */
class PaintLayerRuntime {
public:
    PaintLayerRuntime();
    ~PaintLayerRuntime();

    // Move semantics
    PaintLayerRuntime(PaintLayerRuntime&& other) noexcept;
    PaintLayerRuntime& operator=(PaintLayerRuntime&& other) noexcept;

    // Delete copy to prevent accidental resource duplication
    PaintLayerRuntime(const PaintLayerRuntime&) = delete;
    PaintLayerRuntime& operator=(const PaintLayerRuntime&) = delete;

    /**
     * @brief Initialize PaintLayerRuntime with specified dimensions
     * @param width PaintLayerRuntime width in pixels
     * @param height PaintLayerRuntime height in pixels
     * @return true if initialization successful
     */
    bool initialize(int width, int height);
    bool initializeLayerWorkspace(int width, int height);

    /**
     * @brief Resize this raster payload's GPU surfaces.
     *
     * Project resolution changes must not call this: they only change the root
     * composition's visible area. Future explicit artwork scaling should be
     * wired as resampleContent() with alpha-correct filtering instead.
     */
    bool resize(int width, int height);

    /**
     * @brief Shutdown and free resources
     */
    void shutdown();

    /**
     * @brief Clear PaintLayerRuntime to specified color
     */
    void clear(float r = 0.0f, float g = 0.0f, float b = 0.0f, float a = 0.0f);

	// Resets all buffers and stroke data, call in @endStroke after finishing a stroke
    void resetStroke();

    /**
     * @brief Begin a new brush stroke
     * @param point Starting point in PaintLayerRuntime space
     */
    void beginStroke(const StrokePoint& point);

    /**
     * @brief Update hover position for pre-stroke velocity tracking
     * Call this when pen/mouse is moving but not drawing
     * @param position Current position in PaintLayerRuntime space
     * @param timestamp Current time
     */
    bool updateHoverPosition(glm::vec2 position, double timestamp);

    /**
     * @brief Continue current brush stroke
     * @param point Next point in PaintLayerRuntime space
     * @param dt Delta time in seconds
     */
    void continueStroke(const StrokePoint& point, float dt);

    /**
     * @brief End current brush stroke
     */
    void endStroke();

    /**
     * @brief Process pending stroke points and render
     * Should be called once per frame
     */
    PaintLayerUpdateResult update();

    /**
     * @brief Recreates PaintLayerRuntime GPU resources after the platform restores a GL context.
     */
    void onResourcesRecreated();
    void releaseGpuResourcesForContextLoss();

    // Export current clean PaintLayerRuntime content as raw linear RGBA16F words in GL row order.
    bool exportLinearRgba16(std::vector<std::uint16_t>* out_pixels) const;

    // Import linear RGBA16F pixels into the clean PaintLayerRuntime surface.
    bool importLinearRgba16(
        const std::uint16_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom);

    bool setBrushToolState(BrushToolState* brush_tool_state);
    bool refreshBrushToolState();
    int applyBrushSettings(const BrushSettings& settings);
    void setCanvasSampleUnderlay(const Framebuffer* underlay);
    void clearCanvasSampleUnderlay();
    bool buildBrushTipPreview(
        const EnginePointerEvent& event,
        const PaintEditSessionContext& context,
        BrushTipPreview* out_preview);

    // Context-loss backup for an actively leased workspace.
    void backup();

    // Get texture for display
    GLuint getDisplayTextureID() const {
        if (!m_paintTargets.clean_source || !m_paintTargets.work_dest) return 0;
        const Framebuffer* displayFBO =
            m_isDrawing ? m_paintTargets.work_dest : m_paintTargets.clean_source;
        const Texture* texture = displayFBO->getColorTexture();
        assert(texture && texture->isValid());
        return texture && texture->isValid() ? texture->getID() : 0;
    }
    const Framebuffer* getDisplayFramebuffer() const {
        if (!m_paintTargets.clean_source || !m_paintTargets.work_dest) {
            return nullptr;
        }
        const Framebuffer* displayFBO =
            m_isDrawing ? m_paintTargets.work_dest : m_paintTargets.clean_source;
        if (!displayFBO || !displayFBO->isValid()) {
            return nullptr;
        }
        return displayFBO;
    }
    Framebuffer* cleanSourceFramebuffer() { return m_paintTargets.clean_source; }
    const Framebuffer* cleanSourceFramebuffer() const { return m_paintTargets.clean_source; }
    Framebuffer* workDestinationFramebuffer() { return m_paintTargets.work_dest; }
    const Framebuffer* workDestinationFramebuffer() const { return m_paintTargets.work_dest; }

    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    int getLayerWidth() const { return m_workspaceWindow.layerWidth() > 0 ? m_workspaceWindow.layerWidth() : m_width; }
    int getLayerHeight() const { return m_workspaceWindow.layerHeight() > 0 ? m_workspaceWindow.layerHeight() : m_height; }

    /**
     * @brief One-shot bucket fill on the active raster layer.
     *
     * Reads the clean surface, runs a CPU scanline flood fill anchored at
     * `seed_x` / `seed_y` (top-left pixel coords), writes the new pixels
     * back, and records a brush-stroke undo entry so the existing
     * `finalizeCommittedBrushStroke` path treats this click as one
     * undoable stroke.
     *
     * @param seed_x Top-left X of the click.
     * @param seed_y Top-left Y of the click.
     * @param tolerance 0.0 = exact match, 1.0 = match anything.
     * @param contiguous true = 4-connected region; false = global replace.
     * @return true on success (even if no pixels matched the seed).
     */
    bool floodFill(
        int seed_x,
        int seed_y,
        float tolerance,
        bool contiguous);
    int getWorkspaceWidth() const { return m_workspaceWindow.targetWidth(); }
    int getWorkspaceHeight() const { return m_workspaceWindow.targetHeight(); }
    RasterIntRect getWorkspaceRect() const { return m_workspaceWindow.workspaceRect(); }
    RasterIntRect lastDirtyRect() const { return m_lastDirtyRect; }
    bool usesBoundedWorkspace() const { return m_workspaceWindow.usesBoundedWorkspace(); }
    void setCanonicalRuntime(TiledRasterRuntime* runtime);
    bool refreshWorkspaceFromCanonical();
    std::vector<PaintStrokeTileChange>& committedStrokeTileChanges() {
        return m_strokeTileHistory.committed();
    }
    const std::vector<PaintStrokeTileChange>& committedStrokeTileChanges() const {
        return m_strokeTileHistory.committed();
    }
    void clearCommittedStrokeTileChanges() { m_strokeTileHistory.clearCommitted(); }
    std::vector<PaintStrokeTileChange> consumeCommittedStrokeTileChanges();
    void returnStrokeTileFbos(std::vector<PaintStrokeTileChange>& changes) {
        m_strokeTileHistory.returnFbos(changes);
    }
    const BrushSettings& getBrushSettings() const { return m_brushToolState->settings(); }
    BrushToolState* boundBrushToolState() const { return m_brushToolState; }
    glm::vec2 getLastPointPos() const {
        if (!m_strokeState.currentStroke.empty()) {
            return m_strokeState.currentStroke.back().position;
        }
        return glm::vec2(0.0f);
	}
	bool isValid() const {
        if (usesBoundedWorkspace()) {
            return m_brushPrograms.quadMesh() && m_brushPrograms.quadMesh()->isValid() &&
                   m_brushSettingsUBO &&
                   m_brushToolState->resources().noiseMap && m_brushToolState->resources().noiseMap->isValid() &&
                   m_brushPrograms.composite_shader.isValid();
        }
        return m_paintTargets.scratch && m_paintTargets.scratch->isValid() &&
               m_paintTargets.buffer_a && m_paintTargets.buffer_a->isValid() &&
               m_paintTargets.buffer_b && m_paintTargets.buffer_b->isValid();
    }
    bool isDrawing() const { return m_isDrawing; }
    BrushProgramSet& brushPrograms() { return m_brushPrograms; }
    const BrushProgramSet& brushPrograms() const { return m_brushPrograms; }
    bool needsContinuousRendering() const {
        return m_isDrawing &&
               (m_brushToolState->settings().airbrush.enabled || m_brushToolState->settings().dabsPerSecond > 0.0f);
    }
    std::uint64_t approximateResidentBytes() const;
private:
    RasterPaintTargets m_paintTargets;
    BrushProgramSet m_brushPrograms;
    BrushDrawCache m_brushDrawCache;
    RasterPaintPass m_rasterPaintPass;

    std::unique_ptr<UniformBuffer<BrushSettingsLayout>> m_brushSettingsUBO;

    std::unique_ptr<BrushToolState> m_ownedBrushToolState;
    BrushToolState* m_brushToolState = nullptr;
    const Framebuffer* m_canvasSampleUnderlay = nullptr;
    bool m_canvasSampleCacheValid = false;

    std::vector<std::uint16_t> m_backupPixels; // Context-loss backup for one leased workspace.
    bool m_backupValid = false;          // Whether the context-loss backup contains valid data.
    BrushStrokeState m_strokeState;

    // Pre-stroke velocity tracking for accurate first stamp direction
    glm::vec2 m_preStrokeVelocity = glm::vec2(0.0f);   // Velocity before stroke started
    glm::vec2 m_lastHoverPos = glm::vec2(0.0f);        // Last position while hovering (not drawing)
    double m_lastHoverTime = 0.0;                       // Timestamp of last hover position
    bool m_hasPreStrokeVelocity = false;               // Whether we have valid pre-stroke velocity
    float m_sourceDrivenRealtimeQuality = 0.0f;

    bool m_isDrawing;

    int m_width;
    int m_height;
    glm::mat4 m_projection = glm::mat4(1.0f);
    PaintWorkspaceWindow m_workspaceWindow;
    StrokeTileHistory m_strokeTileHistory;
    RasterIntRect m_lastDirtyRect;

    /**
     * @brief Initialize shaders for rendering
     */
    bool initializeRasterPaintPassResources();
    bool reloadBrushRuntimeResources();
    bool initializeSharedResources();
    bool rebuildWorkspaceWindowTargets();
    void bindHelperDependencies();

    /**
     * @brief Create or recreate the instanced rendering Mesh
     */
    void createBrushUBO();
    std::vector<uint32_t> m_instanceData;  // Packed coverage or color/smudge stamp words.
    
    void updateUBO();

    // Refactored helpers
    float getInputValue(InputSource src, float pressure, float speed, float tiltMag) const;
    // Phase 3: Internal split of update() and endStroke deduplication
    void buildPendingStampInstances(bool applyFadeOutOverride);
    RasterIntRect computeLayerDirtyRect(std::size_t wordsPerStamp, bool sweptSoftMask) const;
    bool renderFilterStampsSequentially(int totalInstances, std::size_t wordsPerStamp, glm::vec2 instanceTranslation, PaintLayerUpdateResult& result);
    void renderBatchedStamps(int totalInstances, std::size_t wordsPerStamp, RasterIntRect sc_rect, bool sweptSoftMask);
    bool applyEndFadeRerender(RasterIntRect& fade_dirty);
    float computeApproximateStampSpacingPx(const BrushSettings& settings,
        float pressure,
        float speed,
        float tiltMagnitude);
};

} // namespace AnimationAPP
