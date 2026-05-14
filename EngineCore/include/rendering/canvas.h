#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/shader.h"
#include "rendering/gl/mesh.h"
#include "rendering/gl/typed_uniform_buffer.h"
#include "brush_engine/brush.h"
#include <cassert>
#include <glm.hpp>
#include <array>
#include <vector>
#include <memory>
#include <deque>

namespace AnimationAPP {

/**
 * @brief Canvas for 2D painting operations
 * Manages a paintable surface with brush tools
 */
class Canvas {
public:
    Canvas();
    ~Canvas();

    // Move semantics
    Canvas(Canvas&& other) noexcept;
    Canvas& operator=(Canvas&& other) noexcept;

    // Delete copy to prevent accidental resource duplication
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    /**
     * @brief Initialize canvas with specified dimensions
     * @param width Canvas width in pixels
     * @param height Canvas height in pixels
     * @return true if initialization successful
     */
    bool initialize(int width, int height);

    /**
     * @brief Resize GPU canvas surfaces to match the viewport backing size.
     * Existing content is scaled into the new clean surface.
     */
    bool resize(int width, int height);

    /**
     * @brief Shutdown and free resources
     */
    void shutdown();

    /**
     * @brief Clear canvas to specified color
     */
    void clear(float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f);

	// Resets all buffers and stroke data, call in @endStroke after finishing a stroke
    void resetStroke();

    /**
     * @brief Begin a new brush stroke
     * @param point Starting point in canvas space
     */
    void beginStroke(const StrokePoint& point);

    /**
     * @brief Update hover position for pre-stroke velocity tracking
     * Call this when pen/mouse is moving but not drawing
     * @param position Current position in canvas space
     * @param timestamp Current time
     */
    void updateHoverPosition(glm::vec2 position, double timestamp);

    /**
     * @brief Continue current brush stroke
     * @param point Next point in canvas space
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
    void update();

    /**
     * @brief Update airbrush accumulation
     * @param currentTime Current timestamp
     */
    void updateAirbrush(double currentTime);

    /**
     * @brief Called by GLResourceManager after all GPU resources are recreated
     * Restores pixel backup and rebinds shader UBOs
     */
    void onResourcesRecreated();

    /**
     * @brief Save canvas content to a file
     * @param filename Path to save the file to
     * @return true if successful
     */
    bool saveToFile(const std::string& filename);

    /**
     * @brief Load image from file onto canvas
     * @param filename Path to the image file
     * @return true if successful
     */
    bool loadFromFile(const std::string& filename);
    
    // Brush Presets
    bool saveBrushPreset(const std::string& filename);
    bool loadBrushPreset(const std::string& filename);
    int loadBrushPreset(const char* data, size_t size);
    int applyBrushSettings(const BrushSettings& settings);
    void createDefaultBrushes(); // Helper to generate defaults

    // Context backup (Android)
    void backup();

    // Get texture for display
    GLuint getDisplayTextureID() const {
        assert(m_cleanSource && m_workDest);
        if (!m_cleanSource || !m_workDest) return 0;
        const Framebuffer* displayFBO = m_isDrawing ? m_workDest : m_cleanSource;
        const Texture2D* texture = displayFBO->getColorTexture();
        assert(texture && texture->isValid());
        return texture && texture->isValid() ? texture->getID() : 0;
    }

    GLuint getDisplayFramebufferID() const {
        assert(m_cleanSource && m_workDest);
        const Framebuffer* displayFBO = m_isDrawing ? m_workDest : m_cleanSource;
        return displayFBO ? displayFBO->getID() : 0;
    }

    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    BrushSettings& getBrushSettings() { return m_brushSettings; }
    const BrushSettings& getBrushSettings() const { return m_brushSettings; }
    glm::vec2 getLastPointPos() const {
        if (!m_currentStroke.empty()) {
            return m_currentStroke.back().position;
        }
        return glm::vec2(0.0f);
	}
	bool isValid() const { return m_scratch && m_scratch->isValid() && m_bufferA && m_bufferA->isValid() && m_bufferB && m_bufferB->isValid(); }
    bool isDrawing() const { return m_isDrawing; }
    bool needsContinuousRendering() const {
        return m_isDrawing &&
               (m_brushSettings.airbrush.enabled || m_brushSettings.dabsPerSecond > 0.0f);
    }

private:
    std::shared_ptr<Framebuffer> m_scratch; // Render current brush stroke here
    std::shared_ptr<Framebuffer> m_bufferA; // Ping, Final canvas framebuffer after applying blend modes
    std::shared_ptr<Framebuffer> m_bufferB; // Pong, Baked canvas content (ping-pong buffer)

    // Pointers that flip-flop (raw pointers to managed objects)
    Framebuffer* m_cleanSource = nullptr; // "m_canvas" (Read Only!)
    Framebuffer* m_workDest = nullptr;    // "m_liveBuffer" (Draw / Display)

    std::shared_ptr<TypedUniformBuffer<BrushSettingsLayout>> m_brushSettingsUBO;

    std::shared_ptr<Texture2D> m_noiseMap; // For dissolve blend mode
    std::shared_ptr<Framebuffer> m_smudgeStateA;
    std::shared_ptr<Framebuffer> m_smudgeStateB;
    Framebuffer* m_smudgeStateRead = nullptr;
    Framebuffer* m_smudgeStateWrite = nullptr;

    BrushSettings m_brushSettings;

    enum class BrushShaderVariant : int {
        Coverage = 0,
        Color,
        ColorMix,
        SmudgeSmear,
        SmudgeDull,
        SmudgeBlender,
        SmudgeKritaSmear,
        SmudgeKritaDull,
        SmudgeMyPaintClassic,
        Blur,
        SoftMaskSegment,
        Count,
    };
    static constexpr int kBrushShaderVariantCount =
        static_cast<int>(BrushShaderVariant::Count);

    std::array<std::shared_ptr<Shader>, kBrushShaderVariantCount> m_brushShaders;
    std::shared_ptr<Shader> m_compositeShader;
    std::shared_ptr<Shader> m_smudgeStateShader;

    std::vector<StrokePoint> m_currentStroke;
    std::deque<StrokePoint> m_inputHistory; // For weighted smoothing
    std::vector<float> m_backupPixels; // Linear RGBA backup for context loss
    bool m_backupValid = false;          // Whether backup contains valid data
    glm::vec2 m_filteredPos; // For stabilizer
    size_t m_lastDrawnIndex = 0;
    float m_distanceRemainder = 0.0f;
    float m_smoothedSpeed = 0.0f;       // EMA-smoothed speed for smooth transitions
    float m_smoothedStrokeAngle = 0.0f;
    bool m_hasSmoothedStrokeAngle = false;
    double m_lastRotationSampleTime = 0.0;
    float m_strokeTotalDistance = 0.0f; // Accumulated distance from stroke start

    // Store stamp data for Force Fade Out re-rendering
    struct StampData {
        glm::vec2 position;
        float size;
        float flow;         // Flow (alpha per stamp)
        float opacity;      // Opacity (global alpha limit)
        float rotation;
        float aspect;
        float layerIndex;
        float flipH;
        float flipV;
        float maskLayerIndex;
        float maskScale;
        float maskRotation;
        glm::vec4 paintColor;
        float mixAmount;
        float darkenAmount;
        float smudgePickup;
        float smudgeLength;
        float smudgeRadius;
        float smudgeColorBlend;
        float smudgeTransparency;
        float smudgeBucket;
        glm::vec2 previousDabOffset;
        glm::vec2 strokeDirection;
        std::uint16_t seed;
        float distance;     // From stroke start
    };
    std::vector<StampData> m_strokeStamps;
    size_t m_lastRenderedStamp = 0;           // Tracks which stamps have been rendered (for fade-out mode)
    bool m_needsFadeOut = false;              // Cached: whether current stroke needs fade-out processing
    bool m_scratchStoresColor = false;         // Scratch format: false = R16F coverage, true = RGBA16F premul color

    // Incremental dirty rect tracking (avoids post-render loop)
    glm::vec2 m_dirtyMin = glm::vec2(0.0f);
    glm::vec2 m_dirtyMax = glm::vec2(0.0f);

    // Pre-stroke velocity tracking for accurate first stamp direction
    glm::vec2 m_preStrokeVelocity = glm::vec2(0.0f);   // Velocity before stroke started
    glm::vec2 m_lastHoverPos = glm::vec2(0.0f);        // Last position while hovering (not drawing)
    double m_lastHoverTime = 0.0;                       // Timestamp of last hover position
    bool m_hasPreStrokeVelocity = false;               // Whether we have valid pre-stroke velocity

    // First stamp deferral for StrokeDirection rotation mode
    bool m_firstStampDeferred = false;                  // Whether first stamp is waiting for direction
    StrokePoint m_deferredFirstPoint;                   // Stored first point data
    bool m_finishingStroke = false;                     // Force deferred first stamp before stroke commit

    // Airbrush mode state
    double m_lastAirbrushTime = 0.0;                    // Last time an airbrush stamp was emitted
    double m_nextTimedDabTime = 0.0;                    // Next scheduled timed dab timestamp
    StrokePoint m_lastStrokePoint;                      // Last stroke point for airbrush accumulation
    bool m_hasMovementSinceTimedDab = false;
    glm::vec2 m_previousSmudgeDabPos = glm::vec2(0.0f);
    bool m_hasPreviousSmudgeDab = false;
    bool m_hasPreviousSoftMaskDab = false;
    glm::vec2 m_previousSoftMaskPos = glm::vec2(0.0f);
    float m_previousSoftMaskSize = 1.0f;
    float m_previousSoftMaskOpacity = 1.0f;
    float m_previousSoftMaskFlow = 1.0f;

    Shader* m_lastBrushDrawShader = nullptr;
    int m_cachedBrushWidth = -1;
    int m_cachedBrushHeight = -1;
    int m_cachedScratchStoresColor = -1;
    int m_cachedUseTexture = -1;
    int m_cachedUseTextureArray = -1;
    int m_cachedLayerCount = -1;
    int m_cachedMaskingEnabled = -1;
    int m_cachedMaskUseTexture = -1;
    int m_cachedMaskUseTextureArray = -1;
    int m_cachedMaskLayerCount = -1;
    int m_cachedMaskCompositeOp = -1;

    bool m_isDrawing;
    
    int m_width;
    int m_height;
    glm::mat4 m_projection = glm::mat4(1.0f);

    /**
     * @brief Initialize shaders for rendering
     */
    bool initializeShaders();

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

    /**
     * @brief Bind UBO to shader uniform blocks
     */
    void bindShaderUBOs();
    bool loadBrushShaderVariant(BrushShaderVariant variant, const std::string& vertexSource, const std::string& fragmentSource);
    void bindBrushShaderStaticUniforms(Shader& shader);
    Shader* currentBrushShader() const;

    // Instanced rendering resources
    std::shared_ptr<Mesh> m_quadMesh;
    std::shared_ptr<Mesh> m_colorQuadMesh;
    std::shared_ptr<Mesh> m_softMaskSegmentMesh;
    std::shared_ptr<Mesh> m_screenMesh;
    std::vector<uint32_t> m_instanceData;  // Packed coverage or color/smudge stamp words.
    
    // Helper to get or load a brush texture
    std::shared_ptr<Texture2D> getBrushTexture(const std::string& path);
    
    // Load texture from URI (resources://, file://, uid://)
    void loadTextureFromURI(const std::string& uri, bool isMask);

    void updateUBO();

    // Refactored helpers
    float emitStamp(glm::vec2 position, float pressure, float speed, float tiltMag, float distance, float strokeAngle, const StrokePoint* sourcePoint);
    float getInputValue(InputSource src, float pressure, float speed, float tiltMag) const;
    bool usesColorScratch() const;
    bool samplesCanvasColor() const;
    bool usesSweptSoftMask() const;
    bool ensureScratchFormat(bool storesColor);
    bool ensureSmudgeStateTargets();
    void clearSmudgeStateTargets();
    void updateMyPaintSmudgeBucket(const uint32_t* instanceWords);
    
    void renderBrushInstances(const uint32_t* instanceWords, std::size_t wordCount, int instanceCount, const glm::mat4& projection);
    void renderSoftMaskSegments(const uint32_t* instanceWords, std::size_t wordCount, int instanceCount, const glm::mat4& projection);
    void compositeToCanvas(int scX, int scY, int scW, int scH);
    void compositeScratchOverLive(int scX, int scY, int scW, int scH);
    void clearScratchRect(int scX, int scY, int scW, int scH);
};

} // namespace AnimationAPP
