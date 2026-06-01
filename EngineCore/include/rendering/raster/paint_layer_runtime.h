#pragma once

#include "engine_api.h"
#include "rendering/gl/mesh.h"
#include "rendering/gl/uniform_buffer.h"
#include "brush_engine/brush.h"
#include "brush_engine/stroke_pipeline.h"
#include "rendering/raster/brush_tool_state.h"
#include "rendering/raster/brush_program_set.h"
#include "rendering/overlays/brush_tip_preview.h"
#include "rendering/raster/raster_paint_pass.h"
#include "rendering/raster/raster_paint_targets.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include <cassert>
#include <cstdint>
#include <glm.hpp>
#include <vector>
#include <memory>

namespace AnimationAPP {

struct PaintEditSessionContext;

struct PaintLayerUpdateResult {
    bool painted = false;
    bool stroke_active = false;
    RasterIntRect dirty_rect;
    std::vector<RasterTileCoord> changed_tiles;
};

struct PaintStrokeTileChange {
    RasterTileCoord coord;
    RasterIntRect bounds;
    bool before_present = false;
    bool after_present = false;
    Framebuffer before_framebuffer;
    Framebuffer after_framebuffer;
};

/**
 * @brief PaintLayerRuntime for 2D painting operations
 * Manages a paintable surface with brush tools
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

    // Export current clean PaintLayerRuntime content as RGBA8 pixels in top-to-bottom row order.
    bool exportSrgbRgba8(std::vector<std::uint8_t>* out_pixels) const;

    // Import RGBA8 pixels into the clean PaintLayerRuntime surface.
    bool importSrgbRgba8(
        const std::uint8_t* pixels,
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

    // Context backup (Android)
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

    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    int getLayerWidth() const { return m_layerWidth > 0 ? m_layerWidth : m_width; }
    int getLayerHeight() const { return m_layerHeight > 0 ? m_layerHeight : m_height; }
    int getWorkspaceWidth() const { return m_width; }
    int getWorkspaceHeight() const { return m_height; }
    RasterIntRect getWorkspaceRect() const { return m_workspaceRect; }
    bool usesBoundedWorkspace() const { return m_usesBoundedWorkspace; }
    void setCanonicalRuntime(TiledRasterRuntime* runtime) { m_canonicalRuntime = runtime; }
    bool refreshWorkspaceFromCanonical();
    std::vector<PaintStrokeTileChange>& committedStrokeTileChanges() {
        return m_committedStrokeTileChanges;
    }
    const std::vector<PaintStrokeTileChange>& committedStrokeTileChanges() const {
        return m_committedStrokeTileChanges;
    }
    void clearCommittedStrokeTileChanges() { m_committedStrokeTileChanges.clear(); }
    std::vector<PaintStrokeTileChange> consumeCommittedStrokeTileChanges();
    const BrushSettings& getBrushSettings() const { return brushSettings(); }
    glm::vec2 getLastPointPos() const {
        if (!m_strokeState.currentStroke.empty()) {
            return m_strokeState.currentStroke.back().position;
        }
        return glm::vec2(0.0f);
	}
	bool isValid() const {
        if (m_usesBoundedWorkspace) {
            return m_quadMesh && m_quadMesh->isValid() &&
                   m_brushSettingsUBO &&
                   m_noiseMap && m_noiseMap->isValid() &&
                   m_brushPrograms.composite_shader.isValid();
        }
        return m_paintTargets.scratch && m_paintTargets.scratch->isValid() &&
               m_paintTargets.buffer_a && m_paintTargets.buffer_a->isValid() &&
               m_paintTargets.buffer_b && m_paintTargets.buffer_b->isValid();
    }
    bool isDrawing() const { return m_isDrawing; }
    bool needsContinuousRendering() const {
        return m_isDrawing &&
               (brushSettings().airbrush.enabled || brushSettings().dabsPerSecond > 0.0f);
    }
    static void debugResetGpuReadbackCount();
    static std::uint64_t debugGpuReadbackCount();

private:
    RasterPaintTargets m_paintTargets;
    BrushProgramSet m_brushPrograms;
    BrushDrawCache m_brushDrawCache;
    RasterPaintPass m_rasterPaintPass;

    std::unique_ptr<UniformBuffer<BrushSettingsLayout>> m_brushSettingsUBO;

    std::unique_ptr<Texture> m_noiseMap; // For dissolve blend mode

    std::unique_ptr<BrushToolState> m_ownedBrushToolState;
    BrushToolState* m_brushToolState = nullptr;
    const Framebuffer* m_canvasSampleUnderlay = nullptr;
    bool m_canvasSampleCacheValid = false;
    TiledRasterRuntime* m_canonicalRuntime = nullptr;

    std::vector<float> m_backupPixels; // Linear RGBA backup for context loss
    bool m_backupValid = false;          // Whether backup contains valid data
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
    int m_layerWidth = 0;
    int m_layerHeight = 0;
    bool m_usesBoundedWorkspace = false;
    RasterIntRect m_workspaceRect;
    glm::mat4 m_projection = glm::mat4(1.0f);
    std::vector<PaintStrokeTileChange> m_activeStrokeTileChanges;
    std::vector<PaintStrokeTileChange> m_committedStrokeTileChanges;

    /**
     * @brief Initialize shaders for rendering
     */
    bool initializeRasterPaintPassResources();
    bool loadNoiseMap();
    bool reloadBrushRuntimeResources();
    bool rebuildBrushTipOutlineCache(BrushRuntimeResources& runtime,
                                     const BrushSettings& settings);
    bool initializeSharedResources();
    bool ensureWorkspaceForRect(RasterIntRect write_rect);
    bool rebuildWorkspace(RasterIntRect workspace_rect);
    bool importWorkspacePixels(const std::uint8_t* pixels, int width, int height);
    bool flushWorkspaceDirtyRect(RasterIntRect dirty_rect, PaintLayerUpdateResult* result);
    bool copyCanonicalToWorkspace();
    bool snapshotStrokeTile(RasterTileCoord coord, Framebuffer* target);
    bool recordStrokeTileBefore(RasterTileCoord coord);
    bool recordStrokeTileAfter(RasterTileCoord coord);
    bool finalizeStrokeTileHistory();
    RasterIntRect workspaceRectForWriteRect(RasterIntRect write_rect) const;
    RasterIntRect inflateForSourceSampling(RasterIntRect write_rect) const;
    bool bakeBrushTipCoverageLayer(const BrushRuntimeResources& runtime,
                                   const BrushSettings& settings,
                                   int width,
                                   int height,
                                   float layer_index,
                                   std::vector<std::uint8_t>* out_coverage);
    /**
     * @brief Setup OpenGL blend state for brush accumulation
     */
    void setupBrushBlendState();

    /**
     * @brief Create or recreate the instanced rendering Mesh
     */
    void createMesh();

    /**
     * @brief Create or recreate the brush settings UBO
     */
    void createBrushUBO();

    // Instanced rendering resources
    std::unique_ptr<Mesh> m_quadMesh;
    std::unique_ptr<Mesh> m_colorQuadMesh;
    std::unique_ptr<Mesh> m_colorMixQuadMesh;
    std::unique_ptr<Mesh> m_blurQuadMesh;
    std::unique_ptr<Mesh> m_smudgeQuadMesh;
    std::unique_ptr<Mesh> m_softMaskSegmentMesh;
    std::vector<uint32_t> m_instanceData;  // Packed coverage or color/smudge stamp words.
    
    void updateUBO();

    // Refactored helpers
    float getInputValue(InputSource src, float pressure, float speed, float tiltMag) const;
    bool usesColorScratch() const;
    bool samplesPaintLayerColor() const;
    bool usesSweptSoftMask() const;
    BrushToolState& brushToolState();
    const BrushToolState& brushToolState() const;
    const BrushSettings& brushSettings() const;
    BrushRuntimeResources& brushRuntimeResources();
    const BrushRuntimeResources& brushRuntimeResources() const;
};

} // namespace AnimationAPP

