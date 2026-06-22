#include <cmath>
#include <algorithm>
#include <limits>
#include <utility>
#include <chrono>
#include <gtc/matrix_transform.hpp>
#include <gtc/packing.hpp>
#include <gtc/type_ptr.hpp>
#include <cstdlib>
#include <cstring>

#include "common/brush_settings_utils.h"
#include "common/log.h"
#include "rendering/color_space.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/renderer.h"
#include "common/utilities.h"
#include "brush_engine/brush_runtime_resources.h"
#include "brush_engine/stamp_packing.h"
#include "brush_engine/stroke_pipeline.h"
#include "common/constants.h"
#include "rendering/raster/paint_layer_pixel_io.h"
#include "brush_engine/stamp_extents.h"
#include "rendering/raster/bucket_fill.h"

namespace AnimationAPP {

    namespace {

    const std::uint16_t* pixels_in_gl_row_order(
        const std::uint16_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom,
        std::vector<std::uint16_t>* scratch)
    {
        if (!pixels || !scratch || width <= 0 || height <= 0 || !pixels_top_to_bottom) {
            return pixels;
        }
        const std::size_t row_words = static_cast<std::size_t>(width) * 4u;
        scratch->resize(row_words * static_cast<std::size_t>(height));
        for (int y = 0; y < height; ++y) {
            const std::size_t src_offset = static_cast<std::size_t>(y) * row_words;
            const std::size_t dst_offset =
                static_cast<std::size_t>(height - 1 - y) * row_words;
            std::memcpy(
                scratch->data() + dst_offset,
                pixels + src_offset,
                row_words * sizeof(std::uint16_t));
        }
        return scratch->data();
    }

    std::uint64_t framebuffer_bytes(const Framebuffer& framebuffer)
    {
        const Texture* texture = framebuffer.getColorTexture();
        return (texture && texture->isValid()) ? texture->getApproximateMemorySize() : 0u;
    }

    } // namespace

    #pragma region Constructors Destructors
    PaintLayerRuntime::PaintLayerRuntime()
        : m_isDrawing(false)
        , m_width(0)
        , m_height(0)
    {
        m_ownedBrushToolState = std::make_unique<BrushToolState>();
        m_brushToolState = m_ownedBrushToolState.get();
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        bindHelperDependencies();
    }

    PaintLayerRuntime::PaintLayerRuntime(PaintLayerRuntime&& other) noexcept
        : m_paintTargets(std::move(other.m_paintTargets))
        , m_brushPrograms(std::move(other.m_brushPrograms))
        , m_brushDrawCache(other.m_brushDrawCache)
        , m_rasterPaintPass(std::move(other.m_rasterPaintPass))
        , m_brushSettingsUBO(std::exchange(other.m_brushSettingsUBO, nullptr))
        , m_ownedBrushToolState(std::move(other.m_ownedBrushToolState))
        , m_brushToolState(other.m_brushToolState)
        , m_canvasSampleUnderlay(std::exchange(other.m_canvasSampleUnderlay, nullptr))
        , m_canvasSampleCacheValid(std::exchange(other.m_canvasSampleCacheValid, false))
        , m_backupPixels(std::move(other.m_backupPixels))
        , m_backupValid(std::exchange(other.m_backupValid, false))
        , m_strokeState(std::move(other.m_strokeState))
        , m_preStrokeVelocity(std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f)))
        , m_lastHoverPos(std::exchange(other.m_lastHoverPos, glm::vec2(0.0f)))
        , m_lastHoverTime(std::exchange(other.m_lastHoverTime, 0.0))
        , m_hasPreStrokeVelocity(std::exchange(other.m_hasPreStrokeVelocity, false))
        , m_sourceDrivenRealtimeQuality(
            std::exchange(other.m_sourceDrivenRealtimeQuality, 0.0f))
        , m_isDrawing(std::exchange(other.m_isDrawing, false))
        , m_width(std::exchange(other.m_width, 0))
        , m_height(std::exchange(other.m_height, 0))
        , m_projection(other.m_projection)
        , m_workspaceWindow(std::move(other.m_workspaceWindow))
        , m_strokeTileHistory(std::move(other.m_strokeTileHistory))
        , m_instanceData(std::move(other.m_instanceData))
    {
        if (!m_brushToolState) {
            m_ownedBrushToolState = std::make_unique<BrushToolState>();
            m_brushToolState = m_ownedBrushToolState.get();
        }
        bindHelperDependencies();
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.setBrushRuntimeResources(&m_brushToolState->resources());
        initializeRasterPaintPassResources();
        other.m_strokeState.runtimeResources = nullptr;
        other.m_brushToolState = nullptr;
        other.m_rasterPaintPass.shutdown();
    }

    PaintLayerRuntime& PaintLayerRuntime::operator=(PaintLayerRuntime&& other) noexcept
    {
        if (this != &other) {
            shutdown();

            m_paintTargets = std::move(other.m_paintTargets);
            m_brushPrograms = std::move(other.m_brushPrograms);
            m_brushDrawCache = other.m_brushDrawCache;
            m_rasterPaintPass = std::move(other.m_rasterPaintPass);
            m_brushSettingsUBO = std::exchange(other.m_brushSettingsUBO, nullptr);
            m_ownedBrushToolState = std::move(other.m_ownedBrushToolState);
            m_brushToolState = other.m_brushToolState;
            m_canvasSampleUnderlay = std::exchange(other.m_canvasSampleUnderlay, nullptr);
            m_canvasSampleCacheValid = std::exchange(other.m_canvasSampleCacheValid, false);
            m_backupPixels = std::move(other.m_backupPixels);
            m_backupValid = std::exchange(other.m_backupValid, false);
            m_strokeState = std::move(other.m_strokeState);
            m_preStrokeVelocity = std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f));
            m_lastHoverPos = std::exchange(other.m_lastHoverPos, glm::vec2(0.0f));
            m_lastHoverTime = std::exchange(other.m_lastHoverTime, 0.0);
            m_hasPreStrokeVelocity = std::exchange(other.m_hasPreStrokeVelocity, false);
            m_sourceDrivenRealtimeQuality =
                std::exchange(other.m_sourceDrivenRealtimeQuality, 0.0f);
            m_isDrawing = std::exchange(other.m_isDrawing, false);
            m_width = std::exchange(other.m_width, 0);
            m_height = std::exchange(other.m_height, 0);
            m_projection = other.m_projection;
            m_workspaceWindow = std::move(other.m_workspaceWindow);
            m_strokeTileHistory = std::move(other.m_strokeTileHistory);
            m_instanceData = std::move(other.m_instanceData);

            if (!m_brushToolState) {
                m_ownedBrushToolState = std::make_unique<BrushToolState>();
                m_brushToolState = m_ownedBrushToolState.get();
            }
            bindHelperDependencies();
            m_strokeState.runtimeResources = &m_brushToolState->resources();
            m_brushDrawCache.invalidate();
            m_rasterPaintPass.setBrushRuntimeResources(&m_brushToolState->resources());
            initializeRasterPaintPassResources();
            other.m_strokeState.runtimeResources = nullptr;
            other.m_brushToolState = nullptr;
            other.m_rasterPaintPass.shutdown();
        }
        return *this;
    }

    PaintLayerRuntime::~PaintLayerRuntime()
    {
        shutdown();
    }

    std::uint64_t PaintLayerRuntime::approximateResidentBytes() const
    {
        std::uint64_t total = 0u;
        total += framebuffer_bytes(m_paintTargets.coverage_scratch_storage);
        total += framebuffer_bytes(m_paintTargets.color_scratch_storage);
        total += framebuffer_bytes(m_paintTargets.buffer_a_storage);
        total += framebuffer_bytes(m_paintTargets.buffer_b_storage);
        total += framebuffer_bytes(m_paintTargets.canvas_sample_storage);
        total += framebuffer_bytes(m_paintTargets.live_next_storage);
        total += framebuffer_bytes(m_paintTargets.filter_scratch_storage);
        total += static_cast<std::uint64_t>(m_backupPixels.size()) *
                 static_cast<std::uint64_t>(sizeof(std::uint16_t));
        return total;
    }

    #pragma region Initializers

    bool PaintLayerRuntime::initialize(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Invalid dimensions: %dx%d", width, height);
            return false;
        }
        shutdown();
        m_workspaceWindow.setBounded(false);
        m_workspaceWindow.setLayerSize(width, height);
        m_strokeTileHistory.setLayerSize(width, height);

        m_width = width;
        m_height = height;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        if (!m_paintTargets.initialize(width, height)) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to initialize raster paint targets");
            return false;
        }

        clear();

        if (!initializeSharedResources() || !initializeRasterPaintPassResources()) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to initialize raster paint pass");
            return false;
        }

        if (!refreshBrushToolState()) {
            ENGINE_LOG("PaintLayerRuntime::initialize - Failed to bind brush tool state");
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime initialized: %dx%d (Instanced Rendering Enabled)", width, height);
        }
        return true;
    }

    bool PaintLayerRuntime::initializeLayerWorkspace(int width, int height)
    {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "PaintLayerRuntime::initializeLayerWorkspace - begin size=%dx%d brushState=%p",
                width,
                height,
                static_cast<void*>(m_brushToolState));
        }
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::initializeLayerWorkspace - Invalid dimensions: %dx%d", width, height);
            return false;
        }
        shutdown();
        m_workspaceWindow.setBounded(true);
        m_workspaceWindow.setLayerSize(width, height);
        m_strokeTileHistory.setLayerSize(width, height);
        m_width = 0;
        m_height = 0;
        if (!initializeSharedResources()) {
            ENGINE_LOG_ERROR(
                "PaintLayerRuntime::initializeLayerWorkspace - shared resource init failed size=%dx%d",
                width,
                height);
            return false;
        }
        reset_stroke_state(m_strokeState, width, height);
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime layer workspace initialized: %dx%d", width, height);
        }
        return true;
    }

    bool PaintLayerRuntime::resize(int width, int height)
    {
        if (usesBoundedWorkspace()) {
            return initializeLayerWorkspace(width, height);
        }
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("PaintLayerRuntime::resize - Invalid dimensions: %dx%d", width, height);
            return false;
        }

        if (width == m_width && height == m_height) {
            return true;
        }

        if (!isValid()) {
            return initialize(width, height);
        }

        if (!m_paintTargets.resize(width, height)) {
            ENGINE_LOG("PaintLayerRuntime::resize - Failed to resize raster paint targets");
            return false;
        }
        m_width = width;
        m_height = height;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        m_isDrawing = false;
        m_strokeState.currentStroke.clear();
        m_strokeState.inputHistory.clear();
        m_instanceData.clear();
        reset_stroke_state(m_strokeState, m_width, m_height);
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = false;
        m_backupValid = false;

        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        GlHelpers::bindDefaultFramebuffer();

        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime resized: %dx%d", width, height);
        }
        return true;
    }

    void PaintLayerRuntime::shutdown()
    {
        m_brushSettingsUBO.reset();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.shutdown();
        m_width = 0;
        m_height = 0;
        m_workspaceWindow.reset();
        m_strokeTileHistory.beginStroke();
        m_strokeTileHistory.clearCommitted();
    }

    bool PaintLayerRuntime::initializeSharedResources()
    {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "PaintLayerRuntime::initializeSharedResources - begin brushState=%p ownedBrushState=%p",
                static_cast<void*>(m_brushToolState),
                static_cast<void*>(m_ownedBrushToolState.get()));
        }
        if (!m_brushPrograms.initialize()) {
            ENGINE_LOG("PaintLayerRuntime::initializeSharedResources - Failed to initialize brush programs");
            return false;
        }

        createBrushUBO();

        checkGLError("PaintLayerRuntime::initializeSharedResources - After resource creation");

        bindHelperDependencies();

        if (!refreshBrushToolState()) {
            ENGINE_LOG("PaintLayerRuntime::initializeSharedResources - Failed to bind brush tool state");
            return false;
        }
        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime::initializeSharedResources - success");
        }
        return true;
    }

    bool PaintLayerRuntime::reloadBrushRuntimeResources()
    {
        if (m_brushToolState == m_ownedBrushToolState.get() &&
            !m_brushToolState->reloadResources()) {
            return false;
        }
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        return true;
    }

    bool PaintLayerRuntime::initializeRasterPaintPassResources()
    {
        if (m_width <= 0 || m_height <= 0 || !m_brushSettingsUBO || !m_brushPrograms.quadMesh() ||
            !m_brushPrograms.colorQuadMesh() || !m_brushPrograms.colorMixQuadMesh() ||
            !m_brushPrograms.blurQuadMesh() || !m_brushPrograms.smudgeQuadMesh() ||
            !m_brushPrograms.softMaskSegmentMesh() ||
            !m_brushToolState->resources().noiseMap ||
            !m_paintTargets.scratch || !m_paintTargets.buffer_a ||
            !m_paintTargets.buffer_b || !m_brushPrograms.composite_shader.isValid() ||
            !m_brushPrograms.filter_apply_shader.isValid() ||
            !m_brushPrograms.source_over_shader.isValid()) {
            return false;
        }

        return m_rasterPaintPass.initialize(
            &m_brushPrograms,
            &m_paintTargets,
            &m_brushDrawCache,
            m_brushSettingsUBO.get(),
            &m_brushToolState->resources(),
            m_brushToolState->resources().noiseMap.get(),
            m_brushPrograms.quadMesh(),
            m_brushPrograms.colorQuadMesh(),
            m_brushPrograms.colorMixQuadMesh(),
            m_brushPrograms.blurQuadMesh(),
            m_brushPrograms.smudgeQuadMesh(),
            m_brushPrograms.softMaskSegmentMesh());
    }

    std::vector<PaintStrokeTileChange> PaintLayerRuntime::consumeCommittedStrokeTileChanges()
    {
        return m_strokeTileHistory.consumeCommitted();
    }

    void PaintLayerRuntime::setCanonicalRuntime(TiledRasterRuntime* runtime)
    {
        m_workspaceWindow.setCanonicalRuntime(runtime);
        m_strokeTileHistory.setCanonicalRuntime(runtime);
    }

    bool PaintLayerRuntime::refreshWorkspaceFromCanonical()
    {
        return m_workspaceWindow.refreshFromCanonical();
    }

    bool PaintLayerRuntime::rebuildWorkspaceWindowTargets()
    {
        m_rasterPaintPass.shutdown();
        m_canvasSampleCacheValid = false;
        m_width = m_workspaceWindow.targetWidth();
        m_height = m_workspaceWindow.targetHeight();
        m_projection = glm::ortho(
            0.0f,
            static_cast<float>(m_width),
            static_cast<float>(m_height),
            0.0f,
            -1.0f,
            1.0f);
        if (!initializeRasterPaintPassResources()) {
            return false;
        }
        if (!m_paintTargets.selectScratchFormat(
                brush_uses_color_scratch(m_brushToolState->settings()))) {
            return false;
        }
        if (brush_samples_layer_color(m_brushToolState->settings()) &&
            !m_paintTargets.ensureLiveSamplingTargets()) {
            return false;
        }
        return true;
    }

    void PaintLayerRuntime::bindHelperDependencies()
    {
        TiledRasterRuntime* canonical = m_workspaceWindow.canonicalRuntime();
        m_workspaceWindow.bind(
            &m_paintTargets,
            canonical,
            [this]() { return rebuildWorkspaceWindowTargets(); });
        m_strokeTileHistory.setLayerSize(getLayerWidth(), getLayerHeight());
        m_strokeTileHistory.setCanonicalRuntime(canonical);
    }

    void PaintLayerRuntime::createBrushUBO()
    {
        m_brushSettingsUBO = std::make_unique<UniformBuffer<BrushSettingsLayout>>();
        m_brushSettingsUBO->setName("BrushSettingsUBO");
    }

    #pragma endregion

    void PaintLayerRuntime::updateUBO()
    {
        m_brushSettingsUBO->update(make_brush_settings_layout(m_brushToolState->settings()));
    }

    static float calculateSpeed(const StrokePoint& p1, const StrokePoint& p2) {
        float dist = glm::distance(p1.position, p2.position);
        double dt = p2.timestamp - p1.timestamp;
        if (dt <= 0.0001) return 0.0f;
        return dist / static_cast<float>(dt);
    }

    static float normalizeSpeed(float speed) {
        return speed / (speed + SPEED_NORMALIZE_FACTOR);
    }

    float PaintLayerRuntime::computeApproximateStampSpacingPx(
        const BrushSettings& settings,
        float pressure,
        float speed,
        float tiltMagnitude)
    {
        const float sizeInput = getInputValue(settings.size.source, pressure, speed, tiltMagnitude);
        const float actualSize = settings.size.compute(sizeInput);
        const float spacingInput = getInputValue(settings.spacing.source, pressure, speed, 0.0f);
        const float spacingValue = settings.spacing.compute(spacingInput);

        float spacing = std::numeric_limits<float>::infinity();
        if (spacingValue > 0.0f) {
            spacing = std::min(spacing, std::max(1.0f, actualSize * spacingValue));
        }
        if (settings.dabsPerBasicRadius > 0.0f) {
            spacing = std::min(
                spacing,
                std::max(
                    1.0f,
                    (settings.size.baseValue * 0.5f) / settings.dabsPerBasicRadius));
        }
        if (settings.dabsPerActualRadius > 0.0f) {
            spacing = std::min(
                spacing,
                std::max(
                    1.0f,
                    (actualSize * 0.5f) / settings.dabsPerActualRadius));
        }
        if (!std::isfinite(spacing)) {
            spacing = std::max(1.0f, actualSize * std::max(spacingValue, 0.01f));
        }

        if (settings.type == BrushType::Blur ||
            settings.type == BrushType::Smudge ||
            settings.type == BrushType::Liquify) {
            const bool usesBlurFloor =
                settings.type == BrushType::Blur ||
                settings.type == BrushType::Liquify;
            const float spacingFactor = usesBlurFloor ? 0.08f : 0.025f;
            const float minSpacingFloor = usesBlurFloor ? 1.5f : 1.25f;
            const float spacingFloor = std::clamp(
                std::max(1.0f, std::abs(actualSize)) * spacingFactor,
                minSpacingFloor,
                6.0f);
            spacing = std::max(spacing, spacingFloor);
        }

        return spacing;
    }

    // Phase 3: Internal split of update() and endStroke deduplication

    void PaintLayerRuntime::buildPendingStampInstances(bool applyFadeOutOverride)
    {
        m_instanceData.clear();

        if (applyFadeOutOverride) {
            const std::size_t reserveWordsPerStamp = packed_words_per_brush_stamp(
                m_brushToolState->settings(),
                m_strokeState.usesSweptSoftMask,
                m_paintTargets.scratch_stores_color);
            m_instanceData.reserve(m_strokeState.strokeStamps.size() * reserveWordsPerStamp);

            bool needsSizeFade = m_brushToolState->settings().sizeFade.forceFadeOut &&
                                  std::abs(m_brushToolState->settings().sizeFade.end - 1.0f) > 0.001f;
            bool needsOpacityFade = m_brushToolState->settings().opacityFade.forceFadeOut &&
                                     std::abs(m_brushToolState->settings().opacityFade.end - 1.0f) > 0.001f;
            float totalDistance = m_strokeState.strokeTotalDistance;
            float brushBaseSize = m_brushToolState->settings().size.baseValue;
            bool hasPreviousSoftSegment = false;
            glm::vec2 previousSoftPos(0.0f);
            float previousSoftSize = 1.0f;
            float previousSoftOpacity = 1.0f;
            float previousSoftFlow = 1.0f;
            const bool sweptSoftMask = m_strokeState.usesSweptSoftMask;

            for (const auto& stamp : m_strokeState.strokeStamps) {
                float sizeFadeMult = needsSizeFade
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, m_brushToolState->settings().sizeFade, brushBaseSize)
                    : 1.0f;
                float opacityFadeMult = needsOpacityFade
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, m_brushToolState->settings().opacityFade, brushBaseSize)
                    : 1.0f;
                const float fadedSize = stamp.size * sizeFadeMult;
                const float fadedOpacity = stamp.opacity * opacityFadeMult;

                if (sweptSoftMask) {
                    append_packed_soft_segment(
                        m_instanceData,
                        hasPreviousSoftSegment ? previousSoftPos : stamp.position,
                        stamp.position,
                        hasPreviousSoftSegment ? previousSoftSize : fadedSize,
                        fadedSize,
                        hasPreviousSoftSegment ? previousSoftOpacity : fadedOpacity,
                        hasPreviousSoftSegment ? previousSoftFlow : stamp.flow,
                        fadedOpacity,
                        stamp.flow);
                    previousSoftPos = stamp.position;
                    previousSoftSize = fadedSize;
                    previousSoftOpacity = fadedOpacity;
                    previousSoftFlow = stamp.flow;
                    hasPreviousSoftSegment = true;
                } else if (m_paintTargets.scratch_stores_color) {
                    append_packed_brush_stamp_for_settings(
                        m_instanceData,
                        m_brushToolState->settings(),
                        stamp,
                        fadedSize,
                        fadedOpacity);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        stamp.position, fadedSize,
                        stamp.rotation, stamp.maskRotation,
                        fadedOpacity, stamp.flow,
                        stamp.aspect, stamp.maskScale,
                        stamp.layerIndex, stamp.maskLayerIndex,
                        stamp.flipH, stamp.flipV,
                        stamp.hardness, stamp.softness, stamp.sharpness,
                        stamp.maskOpacity, stamp.maskFlow, stamp.maskRatio,
                        stamp.maskScatter, stamp.maskFlipH, stamp.maskFlipV,
                        stamp.seed);
                }
            }
            return;
        }

        // === Airbrush Mode: Emit extra stamps when stationary ===
        if ((m_brushToolState->settings().airbrush.enabled || m_brushToolState->settings().dabsPerSecond > 0.0f) &&
            m_strokeState.currentStroke.size() > 0) {
            emit_timed_dab_if_due(
                m_brushToolState->settings(),
                m_strokeState,
                m_strokeState.lastStrokePoint.timestamp,
                m_instanceData);
        }

        // First point stamp handling
        if (m_strokeState.lastDrawnIndex == 0 && !m_strokeState.currentStroke.empty()) {
            if (m_strokeState.firstStampDeferred) {
                // Wait for 3+ points to get accurate direction using Catmull-Rom tangent
                if (m_strokeState.currentStroke.size() >= 3) {
                    const auto& p0 = m_strokeState.currentStroke[0];
                    const auto& p2 = m_strokeState.currentStroke[1];
                    glm::vec2 tangent = 0.5f * (p2.position - p0.position);
                    if (glm::length(tangent) < 0.5f) {
                        tangent = p2.position - p0.position;
                    }
                    if (glm::length(tangent) > 0.5f) {
                        float strokeAngle = std::atan2(tangent.y, tangent.x);
                        float currentSpeed = 0.0f;
                        if (m_strokeState.currentStroke.size() > 1) {
                            currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                        }
                        emit_brush_stamp(
                            m_brushToolState->settings(),
                            m_strokeState,
                            m_instanceData,
                            m_strokeState.deferredFirstPoint.position,
                            m_strokeState.deferredFirstPoint.pressure,
                            currentSpeed,
                            glm::length(m_strokeState.deferredFirstPoint.tilt),
                            0.0f,
                            strokeAngle,
                            &m_strokeState.deferredFirstPoint);
                        m_strokeState.firstStampDeferred = false;
                    }
                }
                else if (m_strokeState.currentStroke.size() >= 2) {
                    glm::vec2 direction = m_strokeState.currentStroke[1].position - m_strokeState.currentStroke[0].position;
                    float dist = glm::length(direction);
                    if (dist > 5.0f) {
                        float strokeAngle = std::atan2(direction.y, direction.x);
                        float currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                        emit_brush_stamp(
                            m_brushToolState->settings(),
                            m_strokeState,
                            m_instanceData,
                            m_strokeState.deferredFirstPoint.position,
                            m_strokeState.deferredFirstPoint.pressure,
                            currentSpeed,
                            glm::length(m_strokeState.deferredFirstPoint.tilt),
                            0.0f,
                            strokeAngle,
                            &m_strokeState.deferredFirstPoint);
                        m_strokeState.firstStampDeferred = false;
                    }
                }
                if (m_strokeState.firstStampDeferred && m_strokeState.finishingStroke) {
                    glm::vec2 direction(1.0f, 0.0f);
                    float currentSpeed = 0.0f;
                    if (m_strokeState.currentStroke.size() >= 2) {
                        direction = m_strokeState.currentStroke[1].position - m_strokeState.currentStroke[0].position;
                        currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                    }
                    if (glm::length(direction) < 0.5f) {
                        direction = glm::vec2(1.0f, 0.0f);
                    }
                    float strokeAngle = std::atan2(direction.y, direction.x);
                    emit_brush_stamp(
                        m_brushToolState->settings(),
                        m_strokeState,
                        m_instanceData,
                        m_strokeState.deferredFirstPoint.position,
                        m_strokeState.deferredFirstPoint.pressure,
                        currentSpeed,
                        glm::length(m_strokeState.deferredFirstPoint.tilt),
                        0.0f,
                        strokeAngle,
                        &m_strokeState.deferredFirstPoint);
                    m_strokeState.firstStampDeferred = false;
                }
            } else {
                const auto& p = m_strokeState.currentStroke[0];
                float currentSpeed = 0.0f;
                if (m_strokeState.currentStroke.size() > 1) {
                    currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                }
                emit_brush_stamp(
                    m_brushToolState->settings(),
                    m_strokeState,
                    m_instanceData,
                    p.position,
                    p.pressure,
                    currentSpeed,
                    glm::length(p.tilt),
                    0.0f,
                    0.0f,
                    &p);
            }
        }

        size_t strokeSize = m_strokeState.currentStroke.size();
        // Re-sample the previous anchor segment when new points arrive.
        // Catmull-Rom segment i depends on points i-1..i+2, so starting at
        // lastDrawnIndex skips the bridge between update batches.
        size_t startIndex =
            (m_strokeState.lastDrawnIndex == 0) ? 0 : m_strokeState.lastDrawnIndex - 1;

        size_t limit = strokeSize - 1;
        if (m_isDrawing && !m_strokeState.finishingStroke && strokeSize > 2) {
            limit = strokeSize - 2;
        }

        // The 2->3 point transition is the only live stroke case that replays a
        // segment which was already sampled in the prior update. Preserve the
        // carry-over behavior for real extension, but suppress it when the newest
        // point is still inside one stamp spacing so tiny pointer jitter does not
        // publish duplicate paint.
        if (!m_strokeState.finishingStroke &&
            m_strokeState.lastDrawnIndex == 1 &&
            strokeSize == 3 &&
            startIndex == 0 &&
            limit == 1) {
            const auto& p0 = m_strokeState.currentStroke[0];
            const auto& p1 = m_strokeState.currentStroke[1];
            const float bridgeSpeed = normalizeSpeed(calculateSpeed(p0, p1));
            const float spacingPx = computeApproximateStampSpacingPx(
                m_brushToolState->settings(),
                p1.pressure,
                bridgeSpeed,
                glm::length(p1.tilt));
            if (m_strokeState.lastRawInputDistance + 0.0001f < spacingPx) {
                startIndex = limit;
            }
        }

        if (limit > startIndex) {
            for (size_t i = startIndex; i < limit; ++i) {
                size_t i0 = (i > 0) ? i - 1 : 0;
                size_t i1 = i;
                size_t i2 = i + 1;
                size_t i3 = (i + 2 < strokeSize) ? i + 2 : strokeSize - 1;

                const auto& p0 = m_strokeState.currentStroke[i0];
                const auto& p1 = m_strokeState.currentStroke[i1];
                const auto& p2 = m_strokeState.currentStroke[i2];
                const auto& p3 = m_strokeState.currentStroke[i3];
                sample_stroke_segment_catmull_rom(
                    m_brushToolState->settings(),
                    m_strokeState,
                    p0, p1, p2, p3,
                    m_instanceData);
            }
        }

        // === Fade-out mode: Generate packed instance data from strokeStamps ===
        if (m_strokeState.needsFadeOut &&
            m_strokeState.lastRenderedStamp < m_strokeState.strokeStamps.size()) {
            for (size_t i = m_strokeState.lastRenderedStamp;
                 i < m_strokeState.strokeStamps.size();
                 ++i) {
                const auto& s = m_strokeState.strokeStamps[i];
                if (m_strokeState.usesSweptSoftMask) {
                    const auto& start = (i > 0) ? m_strokeState.strokeStamps[i - 1] : s;
                    append_packed_soft_segment(
                        m_instanceData,
                        start.position,
                        s.position,
                        start.size,
                        s.size,
                        start.opacity,
                        start.flow,
                        s.opacity,
                        s.flow);
                } else if (m_paintTargets.scratch_stores_color) {
                    append_packed_brush_stamp_for_settings(
                        m_instanceData,
                        m_brushToolState->settings(),
                        s,
                        s.size,
                        s.opacity);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        s.position, s.size,
                        s.rotation, s.maskRotation,
                        s.opacity, s.flow,
                        s.aspect, s.maskScale,
                        s.layerIndex, s.maskLayerIndex,
                        s.flipH, s.flipV,
                        s.hardness, s.softness, s.sharpness,
                        s.maskOpacity, s.maskFlow, s.maskRatio,
                        s.maskScatter, s.maskFlipH, s.maskFlipV,
                        s.seed);
                }
            }
            m_strokeState.lastRenderedStamp = m_strokeState.strokeStamps.size();
        }
    }

    RasterIntRect PaintLayerRuntime::computeLayerDirtyRect(std::size_t wordsPerStamp, bool sweptSoftMask) const
    {
        RasterIntRect layer_dirty = rect_from_packed_instances(
            m_instanceData,
            wordsPerStamp,
            sweptSoftMask,
            m_brushToolState->settings(),
            getLayerWidth(),
            getLayerHeight());
        if (raster_rect_empty(layer_dirty)) {
            layer_dirty = rect_from_float_bounds(
                m_strokeState.dirtyMin,
                m_strokeState.dirtyMax,
                getLayerWidth(),
                getLayerHeight());
        }
        return layer_dirty;
    }

    bool PaintLayerRuntime::renderFilterStampsSequentially(
        int totalInstances,
        std::size_t wordsPerStamp,
        glm::vec2 instanceTranslation,
        PaintLayerUpdateResult& result)
    {
        (void)result;
        const bool sourceDrivenFilterBrush =
            m_brushToolState->settings().type == BrushType::Smudge ||
            m_brushToolState->settings().type == BrushType::Blur ||
            m_brushToolState->settings().type == BrushType::Liquify;
        const bool liveCanvasSampleBrush =
            m_brushToolState->settings().type == BrushType::Smudge ||
            m_brushToolState->settings().type == BrushType::Blur;
        const RasterIntRect workspace_bounds{0, 0, m_width, m_height};
        const RasterIntRect workspace_rect = getWorkspaceRect();
        const std::uint32_t* draw_words = m_instanceData.data();

        if (sourceDrivenFilterBrush) {
            float previewQuality = 0.0f;
            if (!m_strokeState.finishingStroke &&
                m_strokeState.currentStroke.size() >= 2u) {
                const StrokePoint& previous =
                    m_strokeState.currentStroke[m_strokeState.currentStroke.size() - 2u];
                const StrokePoint& last = m_strokeState.currentStroke.back();
                const float normalizedSpeed =
                    normalizeSpeed(calculateSpeed(previous, last));
                constexpr float kFastPreviewEnterSpeed = 0.53f;
                constexpr float kFastPreviewExitSpeed = 0.40f;
                const bool wasFastPreview = m_sourceDrivenRealtimeQuality > 0.5f;
                const bool useFastPreview = wasFastPreview
                    ? normalizedSpeed > kFastPreviewExitSpeed
                    : normalizedSpeed > kFastPreviewEnterSpeed;
                previewQuality = useFastPreview ? 1.0f : 0.0f;
            }
            m_sourceDrivenRealtimeQuality = previewQuality;
            m_rasterPaintPass.setSourceDrivenRealtimeQuality(previewQuality);
            if (liveCanvasSampleBrush && !m_canvasSampleCacheValid) {
                const int workspaceOffsetX =
                    usesBoundedWorkspace() ? workspace_rect.x : 0;
                const int workspaceOffsetY =
                    usesBoundedWorkspace() ? workspace_rect.y : 0;
                render_debug_log_gl_state(
                    "PaintLayerRuntime::renderFilterStampsSequentially before initial canvas sample");
                m_rasterPaintPass.composeCanvasSampleRect(
                    m_canvasSampleUnderlay,
                    0, 0, m_width, m_height,
                    workspaceOffsetX, workspaceOffsetY);
                render_debug_log_gl_state(
                    "PaintLayerRuntime::renderFilterStampsSequentially after initial canvas sample");
                m_canvasSampleCacheValid = true;
            }
            updateUBO();
        } else {
            m_sourceDrivenRealtimeQuality = 0.0f;
            m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
        }

        for (int i = 0; i < totalInstances; ++i) {
            const uint32_t* stampData =
                draw_words + static_cast<std::size_t>(i) * wordsPerStamp;
            float stampX = 0.0f;
            float stampY = 0.0f;
            float stampSize = 0.0f;
            const glm::vec2 stampPos = Utilities::unpackFixed13_3s(stampData[0]);
            stampX = stampPos.x - instanceTranslation.x;
            stampY = stampPos.y - instanceTranslation.y;
            std::memcpy(&stampSize, stampData + packed_stamp::kSizeWord, sizeof(float));

            const float stampRadius = stamp_write_radius_px(
                m_brushToolState->settings(), stampData, stampSize);
            const int stampScX = std::max(0, static_cast<int>(std::floor(stampX - stampRadius)));
            const int stampScY = std::max(0, static_cast<int>(std::floor(stampY - stampRadius)));
            const int stampScMaxX = std::min(m_width, static_cast<int>(std::ceil(stampX + stampRadius)));
            const int stampScMaxY = std::min(m_height, static_cast<int>(std::ceil(stampY + stampRadius)));
            const int stampScW = stampScMaxX - stampScX;
            const int stampScH = stampScMaxY - stampScY;
            if (stampScW <= 0 || stampScH <= 0) {
                continue;
            }

            if (!sourceDrivenFilterBrush) {
                m_rasterPaintPass.clearScratchRect(
                    stampScX, stampScY, stampScW, stampScH);
            }
            if (sourceDrivenFilterBrush) {
                m_rasterPaintPass.clearFilterScratchRect(
                    stampScX, stampScY, stampScW, stampScH);
                GlHelpers::bindFramebuffer(
                    m_paintTargets.filter_scratch_storage);
            }
            if (!sourceDrivenFilterBrush) {
                updateUBO();
            }
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintLayerRuntime::renderFilterStampsSequentially stamp=%d/%d "
                    "sc=(%d,%d %dx%d) source_driven=%d live_canvas_sample=%d canvas_cache=%d",
                    i + 1,
                    totalInstances,
                    stampScX,
                    stampScY,
                    stampScW,
                    stampScH,
                    sourceDrivenFilterBrush ? 1 : 0,
                    liveCanvasSampleBrush ? 1 : 0,
                    m_canvasSampleCacheValid ? 1 : 0);
                render_debug_log_gl_state(
                    "PaintLayerRuntime::renderFilterStampsSequentially before stamp draw");
            }
            m_rasterPaintPass.renderBrushInstances(
                stampData, wordsPerStamp, 1, m_projection, m_brushToolState->settings());
            render_debug_log_gl_state(
                "PaintLayerRuntime::renderFilterStampsSequentially after stamp draw");
            render_debug_log_texture_summary(
                "scratch after stamp",
                m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                    ? m_paintTargets.scratch->getColorTexture()->getID()
                    : 0,
                m_width, m_height);
            if (sourceDrivenFilterBrush) {
                m_rasterPaintPass.applyFilterScratchToWorkViaTemp(
                    stampScX, stampScY, stampScW, stampScH, m_brushToolState->settings());
                render_debug_log_gl_state(
                    "PaintLayerRuntime::renderFilterStampsSequentially after filter apply");
                render_debug_log_texture_summary(
                    "live_next after source-driven composite",
                    m_paintTargets.live_next && m_paintTargets.live_next->getColorTexture()
                        ? m_paintTargets.live_next->getColorTexture()->getID()
                        : 0,
                    m_width, m_height);
                if (liveCanvasSampleBrush) {
                    const int workspaceOffsetX =
                        usesBoundedWorkspace() ? workspace_rect.x : 0;
                    const int workspaceOffsetY =
                        usesBoundedWorkspace() ? workspace_rect.y : 0;
                    RasterIntRect refreshLocal = raster_rect_intersection(
                        RasterIntRect{stampScX, stampScY, stampScW, stampScH},
                        workspace_bounds);
                    if (!raster_rect_empty(refreshLocal)) {
                        m_rasterPaintPass.composeCanvasSampleRect(
                            m_canvasSampleUnderlay,
                            refreshLocal.x, refreshLocal.y,
                            refreshLocal.width, refreshLocal.height,
                            refreshLocal.x + workspaceOffsetX,
                            refreshLocal.y + workspaceOffsetY);
                        render_debug_log_gl_state(
                            "PaintLayerRuntime::renderFilterStampsSequentially after canvas sample refresh");
                    }
                }
            } else {
                m_rasterPaintPass.compositeToCanvas(
                    stampScX, stampScY, stampScW, stampScH, m_brushToolState->settings());
                render_debug_log_texture_summary(
                    "work_dest after color-mix composite",
                    m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                        ? m_paintTargets.work_dest->getColorTexture()->getID()
                        : 0,
                    m_width, m_height);
            }
        }
        return true;
    }

    void PaintLayerRuntime::renderBatchedStamps(
        int totalInstances,
        std::size_t wordsPerStamp,
        RasterIntRect sc_rect,
        bool sweptSoftMask)
    {
        const std::uint32_t* draw_words = m_instanceData.data();

        if (sweptSoftMask) {
            updateUBO();
            m_rasterPaintPass.renderSoftMaskSegments(
                draw_words,
                m_instanceData.size(),
                totalInstances,
                m_projection,
                m_brushToolState->settings());
        } else {
            updateUBO();
            m_rasterPaintPass.renderBrushInstances(
                draw_words,
                m_instanceData.size(),
                totalInstances,
                m_projection,
                m_brushToolState->settings());
        }
        render_debug_log_texture_summary(
            "scratch after batched stamp",
            m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                ? m_paintTargets.scratch->getColorTexture()->getID()
                : 0,
            m_width, m_height);
        m_rasterPaintPass.compositeToCanvas(
            sc_rect.x, sc_rect.y, sc_rect.width, sc_rect.height,
            m_brushToolState->settings());
        render_debug_log_texture_summary(
            "work_dest after batched composite",
            m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                ? m_paintTargets.work_dest->getColorTexture()->getID()
                : 0,
            m_width, m_height);
    }

    bool PaintLayerRuntime::applyEndFadeRerender(RasterIntRect& fade_dirty)
    {
        bool needsSizeFade = m_brushToolState->settings().sizeFade.forceFadeOut &&
                              std::abs(m_brushToolState->settings().sizeFade.end - 1.0f) > 0.001f;
        bool needsOpacityFade = m_brushToolState->settings().opacityFade.forceFadeOut &&
                                 std::abs(m_brushToolState->settings().opacityFade.end - 1.0f) > 0.001f;

        if ((!needsSizeFade && !needsOpacityFade) ||
            m_strokeState.strokeStamps.empty()) {
            return true;
        }

        if (usesBoundedWorkspace() &&
            !m_workspaceWindow.ensureForWriteRect(
                fade_dirty,
                m_brushToolState->settings(),
                brush_samples_layer_color(m_brushToolState->settings()))) {
            ENGINE_LOG("PaintLayerRuntime::endStroke - failed to prepare fade workspace");
            return false;
        }

        GlHelpers::clearFramebuffer(*m_paintTargets.scratch, 0, 0, 0, 0);
        GlHelpers::bindFramebuffer(*m_paintTargets.scratch);

        // Rebuild packed instance data with end fade applied
        buildPendingStampInstances(true);

        const bool sweptSoftMask = m_strokeState.usesSweptSoftMask;
        const std::size_t wordsPerStamp = packed_words_per_brush_stamp(
            m_brushToolState->settings(),
            sweptSoftMask,
            m_paintTargets.scratch_stores_color);
        int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

        if (totalInstances > 0) {
            const RasterIntRect workspace_rect = getWorkspaceRect();
            const glm::vec2 instance_translation = m_workspaceWindow.instanceTranslation();
            m_rasterPaintPass.setInstanceTranslation(instance_translation);

            if (sweptSoftMask) {
                updateUBO();
                m_rasterPaintPass.renderSoftMaskSegments(
                    m_instanceData.data(),
                    m_instanceData.size(),
                    totalInstances,
                    m_projection,
                    m_brushToolState->settings());
            } else {
                updateUBO();
                m_rasterPaintPass.renderBrushInstances(
                    m_instanceData.data(),
                    m_instanceData.size(),
                    totalInstances,
                    m_projection,
                    m_brushToolState->settings());
            }

            const int sc_x = fade_dirty.x - (usesBoundedWorkspace() ? workspace_rect.x : 0);
            const int sc_y = fade_dirty.y - (usesBoundedWorkspace() ? workspace_rect.y : 0);
            m_rasterPaintPass.compositeToCanvas(
                sc_x, sc_y,
                fade_dirty.width, fade_dirty.height,
                m_brushToolState->settings());

            if (usesBoundedWorkspace()) {
                PaintLayerUpdateResult ignored;
                (void)m_workspaceWindow.flushDirtyRect(
                    fade_dirty, &m_strokeTileHistory, &ignored);
            }
        }
        return true;
    }

    #pragma region Math

    float PaintLayerRuntime::getInputValue(InputSource src, float pressure, float speed, float tiltMag) const
    {
        switch (src) {
        case InputSource::Pressure: return pressure;
        case InputSource::Speed: return speed;
        case InputSource::Tilt: return tiltMag / 90.0f;
        case InputSource::Random: return Utilities::randomFloat();
        case InputSource::Constant: return 1.0f;
        default: return 0.0f;
        }
    }

    bool PaintLayerRuntime::updateHoverPosition(glm::vec2 position, double timestamp)
    {
        const bool had_hover_position = m_lastHoverTime > 0.0;
        const glm::vec2 previous_position = m_lastHoverPos;

        // Calculate velocity from hover movement (for pre-stroke direction)
        if (had_hover_position) {
            double dt = timestamp - m_lastHoverTime;
            if (dt > 0.001 && dt < 0.5) { // Valid time delta (not too small, not stale)
                glm::vec2 delta = position - m_lastHoverPos;
                float distance = glm::length(delta);
                if (distance > 2.0f) { // Minimum movement threshold
                    m_preStrokeVelocity = delta / static_cast<float>(dt);
                    m_hasPreStrokeVelocity = true;
                }
            }
        }
        m_lastHoverPos = position;
        m_lastHoverTime = timestamp;
        if (!had_hover_position) {
            return true;
        }
        if (!std::isfinite(position.x) ||
            !std::isfinite(position.y) ||
            !std::isfinite(previous_position.x) ||
            !std::isfinite(previous_position.y)) {
            return true;
        }
        constexpr float kHoverPreviewPositionEpsilon = 0.001f;
        return glm::length(position - previous_position) > kHoverPreviewPositionEpsilon;
    }

    bool PaintLayerRuntime::buildBrushTipPreview(
        const EnginePointerEvent& event,
        const PaintEditSessionContext& context,
        BrushTipPreview* out_preview)
    {
        (void)context;
        if (!out_preview || getLayerWidth() <= 0 || getLayerHeight() <= 0) {
            return false;
        }
        if (event.phase == ENGINE_POINTER_CANCEL) {
            return false;
        }

        glm::vec2 position(event.x, event.y);
        float pressure = event.pressure > 0.0f ? event.pressure : 1.0f;
        glm::vec2 tilt(event.tilt_x, event.tilt_y);
        double timestamp = event.timestamp_seconds;
        float speed = 0.0f;
        float strokeAngle = m_strokeState.hasSmoothedStrokeAngle
            ? m_strokeState.smoothedStrokeAngle
            : 0.0f;

        if (m_isDrawing && !m_strokeState.currentStroke.empty()) {
            const StrokePoint& last = m_strokeState.currentStroke.back();
            position = last.position;
            pressure = last.pressure;
            tilt = last.tilt;
            timestamp = last.timestamp;
            if (m_strokeState.currentStroke.size() >= 2u) {
                const StrokePoint& previous =
                    m_strokeState.currentStroke[m_strokeState.currentStroke.size() - 2u];
                const glm::vec2 direction = last.position - previous.position;
                if (glm::length(direction) > 0.001f) {
                    strokeAngle = std::atan2(direction.y, direction.x);
                }
                speed = normalizeSpeed(calculateSpeed(previous, last));
            } else if (m_hasPreStrokeVelocity) {
                const float rawSpeed = glm::length(m_preStrokeVelocity);
                speed = normalizeSpeed(rawSpeed);
                if (rawSpeed > 0.001f) {
                    strokeAngle = std::atan2(m_preStrokeVelocity.y, m_preStrokeVelocity.x);
                }
            }
        } else if (m_hasPreStrokeVelocity) {
            const float rawSpeed = glm::length(m_preStrokeVelocity);
            speed = normalizeSpeed(rawSpeed);
            if (rawSpeed > 0.001f) {
                strokeAngle = std::atan2(m_preStrokeVelocity.y, m_preStrokeVelocity.x);
            }
        }

        StrokePoint source_point(
            position,
            pressure,
            tilt,
            event.orientation_radians,
            event.tilt_radians,
            event.input_flags,
            timestamp);

        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = brush_uses_swept_soft_mask(
            m_brushToolState->settings(),
            m_paintTargets.scratch_stores_color,
            m_brushToolState->resources().brushTexture || m_brushToolState->resources().brushTextureArray);

        const BrushStampShape shape = compute_brush_stamp_shape(
            m_brushToolState->settings(),
            &m_strokeState,
            position,
            pressure,
            speed,
            glm::length(tilt),
            m_strokeState.strokeTotalDistance,
            strokeAngle,
            &source_point,
            false);

        BrushTipPreview preview;
        preview.visible = true;
        preview.layer_position = shape.position;
        preview.output_position = shape.position;
        preview.output_size = std::max(1.0f, shape.size);
        preview.aspect = std::max(0.05f, shape.aspect);
        preview.rotation = shape.rotation;
        preview.layer_index = shape.layerIndex;

        if (m_brushToolState->resources().brushTipOutlineTextureArray &&
            m_brushToolState->resources().brushTipOutlineTextureArray->isValid()) {
            preview.outline_texture_array =
                m_brushToolState->resources().brushTipOutlineTextureArray->getID();
            preview.tip_width = m_brushToolState->resources().brushTipOutlineTextureArray->getWidth();
            preview.tip_height = m_brushToolState->resources().brushTipOutlineTextureArray->getHeight();
            preview.tip_layers =
                m_brushToolState->resources().brushTipOutlineTextureArray->getLayerCount();
        } else if (m_brushToolState->resources().brushTipOutlineTexture &&
                   m_brushToolState->resources().brushTipOutlineTexture->isValid()) {
            preview.outline_texture = m_brushToolState->resources().brushTipOutlineTexture->getID();
            preview.tip_width = m_brushToolState->resources().brushTipOutlineTexture->getWidth();
            preview.tip_height = m_brushToolState->resources().brushTipOutlineTexture->getHeight();
            preview.tip_layers = 1;
        }

        *out_preview = preview;
        return true;
    }

#pragma endregion

    void PaintLayerRuntime::clear(float r, float g, float b, float a)
    {
        if (usesBoundedWorkspace() && (!m_paintTargets.buffer_a || !m_paintTargets.buffer_b)) {
            return;
        }
        const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);
        if (m_paintTargets.coverage_scratch) {
            GlHelpers::clearFramebuffer(*m_paintTargets.coverage_scratch, 0, 0, 0, 0);
        }
        if (m_paintTargets.color_scratch) {
            GlHelpers::clearFramebuffer(*m_paintTargets.color_scratch, 0, 0, 0, 0);
        }
        GlHelpers::clearFramebuffer(m_paintTargets.filter_scratch_storage, 0, 0, 0, 0);
        GlHelpers::clearFramebuffer(*m_paintTargets.buffer_a, r, g, b, a);
        GlHelpers::clearFramebuffer(*m_paintTargets.buffer_b, r, g, b, a);
    }

    void PaintLayerRuntime::resetStroke()
    {
        m_canvasSampleCacheValid = false;
        m_sourceDrivenRealtimeQuality = 0.0f;
        m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
        reset_stroke_state(m_strokeState, getLayerWidth(), getLayerHeight());
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = brush_uses_swept_soft_mask(
            m_brushToolState->settings(),
            m_paintTargets.scratch_stores_color,
            m_brushToolState->resources().brushTexture || m_brushToolState->resources().brushTextureArray);
        m_strokeState.currentStroke.clear();
        m_strokeState.inputHistory.clear();
        if (m_paintTargets.scratch) {
            GlHelpers::clearFramebuffer(*m_paintTargets.scratch, 0, 0, 0, 0);
        }
    }

    void PaintLayerRuntime::beginStroke(const StrokePoint& point)
    {
        resetStroke();
        std::uint32_t stroke_seed = 2166136261u;
        const auto mix_seed = [&stroke_seed](std::uint32_t value) {
            stroke_seed ^= value;
            stroke_seed *= 16777619u;
        };
        mix_seed(static_cast<std::uint32_t>(std::lround(point.position.x * 16.0f)));
        mix_seed(static_cast<std::uint32_t>(std::lround(point.position.y * 16.0f)));
        mix_seed(static_cast<std::uint32_t>(std::lround(point.timestamp * 1000000.0)));
        m_strokeState.rngState = stroke_seed == 0u ? 0x6D2B79F5u : stroke_seed;
        m_strokeTileHistory.beginStroke();
        if (usesBoundedWorkspace()) {
            const float radius = std::max(1.0f, m_brushToolState->settings().size.baseValue) * 0.5f + 8.0f;
            const RasterIntRect initial_write = rect_from_float_bounds(
                point.position - glm::vec2(radius),
                point.position + glm::vec2(radius),
                getLayerWidth(),
                getLayerHeight());
            if (!m_workspaceWindow.ensureForWriteRect(
                    initial_write,
                    m_brushToolState->settings(),
                    brush_samples_layer_color(m_brushToolState->settings()))) {
                ENGINE_LOG("PaintLayerRuntime::beginStroke - workspace setup failed");
                return;
            }
        }

        if (!m_paintTargets.selectScratchFormat(
                brush_uses_color_scratch(m_brushToolState->settings()))) {
            ENGINE_LOG("PaintLayerRuntime::beginStroke - Scratch framebuffer format setup failed");
            return;
        }
        const bool sourceDrivenFilterBrush =
            m_brushToolState->settings().type == BrushType::Smudge ||
            m_brushToolState->settings().type == BrushType::Blur ||
            m_brushToolState->settings().type == BrushType::Liquify;
        const bool liveCanvasSampleBrush =
            m_brushToolState->settings().type == BrushType::Smudge ||
            m_brushToolState->settings().type == BrushType::Blur;
        m_sourceDrivenRealtimeQuality = 0.0f;
        m_rasterPaintPass.setSourceDrivenRealtimeQuality(0.0f);
        if (sourceDrivenFilterBrush && !m_paintTargets.ensureLiveSamplingTargets()) {
            ENGINE_LOG("PaintLayerRuntime::beginStroke - Live sampling framebuffer setup failed");
            return;
        }
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = brush_uses_swept_soft_mask(
            m_brushToolState->settings(),
            m_paintTargets.scratch_stores_color,
            m_brushToolState->resources().brushTexture || m_brushToolState->resources().brushTextureArray);
        m_strokeState.hasPreviousSmudgeDab = false;
        m_strokeState.previousSmudgeDabPos = point.position;

        GlHelpers::blitFramebufferColor(
            *m_paintTargets.clean_source,
            0, 0, m_width, m_height,
            *m_paintTargets.work_dest,
            0, 0, m_width, m_height,
            GL_NEAREST);
        if (liveCanvasSampleBrush) {
            const int workspaceOffsetX =
                usesBoundedWorkspace() ? getWorkspaceRect().x : 0;
            const int workspaceOffsetY =
                usesBoundedWorkspace() ? getWorkspaceRect().y : 0;
            render_debug_log_gl_state(
                "PaintLayerRuntime::beginStroke before initial canvas sample");
            m_rasterPaintPass.composeCanvasSampleRect(
                m_canvasSampleUnderlay,
                0,
                0,
                m_width,
                m_height,
                workspaceOffsetX,
                workspaceOffsetY);
            render_debug_log_gl_state(
                "PaintLayerRuntime::beginStroke after initial canvas sample");
            m_canvasSampleCacheValid = true;
        }
        GlHelpers::bindDefaultFramebuffer();

        m_strokeState.filteredPos = point.position;

        m_strokeState.currentStroke.push_back(point);
        m_strokeState.lastStrokePoint = point;
        m_strokeState.lastRawInputPoint = point;
        m_strokeState.lastRawInputDistance = 0.0f;
        m_isDrawing = true;
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] PaintLayerRuntime::beginStroke brush='%s' type=%d smudge_mode=%d pos=(%.2f,%.2f) "
                "scratch_color=%d clean_tex=%u work_tex=%u scratch_tex=%u canvas_sample_tex=%u underlay_fbo=%u underlay_tex=%u",
                m_brushToolState->settings().name.c_str(),
                static_cast<int>(m_brushToolState->settings().type),
                static_cast<int>(m_brushToolState->settings().smudge.mode),
                point.position.x,
                point.position.y,
                m_paintTargets.scratch_stores_color ? 1 : 0,
                m_paintTargets.clean_source && m_paintTargets.clean_source->getColorTexture()
                    ? m_paintTargets.clean_source->getColorTexture()->getID()
                    : 0,
                m_paintTargets.work_dest && m_paintTargets.work_dest->getColorTexture()
                    ? m_paintTargets.work_dest->getColorTexture()->getID()
                    : 0,
                m_paintTargets.scratch && m_paintTargets.scratch->getColorTexture()
                    ? m_paintTargets.scratch->getColorTexture()->getID()
                    : 0,
                m_paintTargets.canvas_sample && m_paintTargets.canvas_sample->getColorTexture()
                    ? m_paintTargets.canvas_sample->getColorTexture()->getID()
                    : 0,
                m_canvasSampleUnderlay ? m_canvasSampleUnderlay->getID() : 0,
                m_canvasSampleUnderlay && m_canvasSampleUnderlay->getColorTexture()
                    ? m_canvasSampleUnderlay->getColorTexture()->getID()
                    : 0);
        }
        if (m_brushToolState->settings().dabsPerSecond > 0.0f) {
            m_strokeState.nextTimedDabTime =
                point.timestamp + (1.0 / static_cast<double>(m_brushToolState->settings().dabsPerSecond));
        }

        // Force-fade rerender works only when per-stamp color does not depend on
        // live PaintLayerRuntime sampling.
        const bool hasColorMixSampling =
            std::abs(m_brushToolState->settings().colorMix.darken.baseValue) > 0.001f ||
            std::abs(m_brushToolState->settings().colorMix.mix.baseValue) > 0.001f ||
            m_brushToolState->settings().colorMix.pressureDarken ||
            m_brushToolState->settings().colorMix.pressureMix;
        const bool hasLivePaintLayerSampling =
            m_brushToolState->settings().type == BrushType::Smudge ||
            m_brushToolState->settings().type == BrushType::Blur ||
            m_brushToolState->settings().type == BrushType::Liquify;
        const bool allowsFadeRerender = !hasColorMixSampling && !hasLivePaintLayerSampling;

        // Cache fade-out need for Conditional Single Storage optimization.
        m_strokeState.needsFadeOut = allowsFadeRerender &&
                                     ((m_brushToolState->settings().sizeFade.forceFadeOut &&
                                       std::abs(m_brushToolState->settings().sizeFade.end - 1.0f) > 0.001f) ||
                                      (m_brushToolState->settings().opacityFade.forceFadeOut &&
                                       std::abs(m_brushToolState->settings().opacityFade.end - 1.0f) > 0.001f));
        
        // For direction-driven rotation modes: defer first stamp until a tangent exists.
        if (m_brushToolState->settings().rotationMode == RotationMode::StrokeDirection ||
            m_brushToolState->settings().rotationMode == RotationMode::DrawingAngle) {
            m_strokeState.firstStampDeferred = true;
            m_strokeState.deferredFirstPoint = point;
        } else {
            m_strokeState.firstStampDeferred = false;
        }
    }

    void PaintLayerRuntime::continueStroke(const StrokePoint& point, float dt)
    {
        if (!m_isDrawing) {
            return;
        }

        if (!m_strokeState.currentStroke.empty()) {
            m_strokeState.lastRawInputDistance = glm::distance(
                m_strokeState.lastRawInputPoint.position,
                point.position);
        } else {
            m_strokeState.lastRawInputDistance = 0.0f;
        }
        m_strokeState.lastRawInputPoint = point;

        if (m_brushToolState->settings().precision.useWeightedSmoothing) {
            // Weighted Moving Average (WMA) Stabilizer
            m_strokeState.inputHistory.push_back(point);
            if (m_strokeState.inputHistory.size() > 10) { // Keep last 10 points
                m_strokeState.inputHistory.pop_front();
            }

            glm::vec2 weightedPos(0.0f);
            float totalWeight = 0.0f;
            float currentWeight = 1.0f;
            float decay = 0.8f; // Tunable decay factor

            // Iterate backwards (most recent points have highest weight)
            for (auto it = m_strokeState.inputHistory.rbegin(); it != m_strokeState.inputHistory.rend(); ++it) {
                weightedPos += it->position * currentWeight;
                totalWeight += currentWeight;
                currentWeight *= decay;
            }

            m_strokeState.filteredPos = weightedPos / totalWeight;
        } 
        else {
            // Simple Exponential Smoothing (Legacy/Fast)
            float smoothFactor = glm::clamp(m_brushToolState->settings().smoothing, 0.0f, 0.95f);
            float baseAlpha = 1.0f - smoothFactor;

            if (dt <= 0.0001f) dt = 1.0f / TARGET_SMOOTHING_FPS;

            float targetDt = 1.0f / TARGET_SMOOTHING_FPS;
            float adjustedAlpha = 1.0f - std::pow(1.0f - baseAlpha, dt / targetDt);
            const float brushSize = std::max(
                1.0f,
                m_brushToolState->settings().size.compute(
                    getInputValue(m_brushToolState->settings().size.source, point.pressure, 0.0f, glm::length(point.tilt))));
            const float sampleDistance = glm::distance(m_strokeState.filteredPos, point.position);
            const float denseDistance = std::max(1.0f, brushSize * 0.20f);
            const float sparseDistance = std::max(denseDistance + 1.0f, brushSize * 1.25f);
            const float sparseT = glm::clamp(
                (sampleDistance - denseDistance) / (sparseDistance - denseDistance),
                0.0f,
                1.0f);
            const float spacingAlphaLimit = glm::mix(1.0f, 0.42f, sparseT);
            adjustedAlpha = std::min(adjustedAlpha, spacingAlphaLimit);

            m_strokeState.filteredPos = glm::mix(m_strokeState.filteredPos, point.position, adjustedAlpha);
        }

        StrokePoint p = point;
        p.position = m_strokeState.filteredPos;

        // === Precision: Limit Pressure Delta ===
        if (m_brushToolState->settings().precision.maxPressureDelta < 1.0f && !m_strokeState.currentStroke.empty()) {
            float lastPressure = m_strokeState.currentStroke.back().pressure;
            float delta = p.pressure - lastPressure;
            float maxDelta = m_brushToolState->settings().precision.maxPressureDelta;
            
            // Allow larger jumps if maxDelta is high, smooth more if low
            // Here we clamp per-event change
            if (std::abs(delta) > maxDelta) {
                p.pressure = lastPressure + glm::clamp(delta, -maxDelta, maxDelta);
            }
        }

        if (!m_strokeState.currentStroke.empty()) {
            const float moveDistance = glm::distance(m_strokeState.currentStroke.back().position, p.position);
            if (moveDistance > 0.01f) {
                m_strokeState.hasMovementSinceTimedDab = true;
            }
        }
        m_strokeState.currentStroke.push_back(p);

        // Store for airbrush mode
        m_strokeState.lastStrokePoint = p;
    }

    PaintLayerUpdateResult PaintLayerRuntime::update()
    {
        PaintLayerUpdateResult result;
        m_lastDirtyRect = RasterIntRect{};
        result.stroke_active = m_isDrawing;

        if (!m_isDrawing || m_strokeState.currentStroke.empty() || !isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintLayerRuntime::update skipped drawing=%d stroke_points=%zu valid=%d",
                    m_isDrawing ? 1 : 0,
                    m_strokeState.currentStroke.size(),
                    isValid() ? 1 : 0);
            }
            return result;
        }

        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = brush_uses_swept_soft_mask(
            m_brushToolState->settings(),
            m_paintTargets.scratch_stores_color,
            m_brushToolState->resources().brushTexture || m_brushToolState->resources().brushTextureArray);

        // Reserve memory to prevent stuttering from reallocations
        constexpr size_t TYPICAL_STROKE_STAMPS = 200;
        const std::size_t reserveWordsPerStamp = packed_words_per_brush_stamp(
            m_brushToolState->settings(),
            m_strokeState.usesSweptSoftMask,
            m_paintTargets.scratch_stores_color);
        if (m_instanceData.capacity() < TYPICAL_STROKE_STAMPS * reserveWordsPerStamp) {
            m_instanceData.reserve(TYPICAL_STROKE_STAMPS * reserveWordsPerStamp);
        }

        if (m_strokeState.lastDrawnIndex >= m_strokeState.currentStroke.size()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] PaintLayerRuntime::update skipped no-new-points last_drawn=%zu stroke_points=%zu",
                    m_strokeState.lastDrawnIndex,
                    m_strokeState.currentStroke.size());
            }
            return result;
        }

        // Build all pending stamp instances from current stroke state
        buildPendingStampInstances(false);

        const bool sweptSoftMask = m_strokeState.usesSweptSoftMask;
        const std::size_t wordsPerStamp = packed_words_per_brush_stamp(
            m_brushToolState->settings(),
            sweptSoftMask,
            m_paintTargets.scratch_stores_color);
        int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

        {
            size_t strokeSize = m_strokeState.currentStroke.size();
            size_t startIndex = (m_strokeState.lastDrawnIndex == 0) ? 0 : m_strokeState.lastDrawnIndex - 1;
            size_t limit = strokeSize - 1;
            if (m_isDrawing && !m_strokeState.finishingStroke && strokeSize > 2) {
                limit = strokeSize - 2;
            }

            const bool hasPendingStamps = totalInstances > 0 ||
                (m_strokeState.needsFadeOut &&
                 m_strokeState.lastRenderedStamp < m_strokeState.strokeStamps.size());
            if (!hasPendingStamps) {
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] PaintLayerRuntime::update skipped no-pending-stamps start=%zu limit=%zu stroke_points=%zu first_deferred=%d finishing=%d",
                        startIndex, limit, m_strokeState.currentStroke.size(),
                        m_strokeState.firstStampDeferred ? 1 : 0,
                        m_strokeState.finishingStroke ? 1 : 0);
                }
                return result;
            }
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] PaintLayerRuntime::update stamps instances=%d words=%zu words_per_stamp=%zu stroke_points=%zu "
                "last_drawn=%zu dirty=(%.1f,%.1f)-(%.1f,%.1f) scratch_color=%d swept=%d brush='%s'",
                totalInstances, m_instanceData.size(), wordsPerStamp,
                m_strokeState.currentStroke.size(), m_strokeState.lastDrawnIndex,
                m_strokeState.dirtyMin.x, m_strokeState.dirtyMin.y,
                m_strokeState.dirtyMax.x, m_strokeState.dirtyMax.y,
                m_paintTargets.scratch_stores_color ? 1 : 0,
                sweptSoftMask ? 1 : 0,
                m_brushToolState->settings().name.c_str());
        }

        if (totalInstances > 0) {
            RasterIntRect layer_dirty = computeLayerDirtyRect(wordsPerStamp, sweptSoftMask);

            if (usesBoundedWorkspace()) {
                RasterIntRect workspace_rect = layer_dirty;
                if (brush_samples_layer_color(m_brushToolState->settings())) {
                    const RasterIntRect source_sampling_rect =
                        source_sampling_rect_from_packed_instances(
                            m_instanceData, wordsPerStamp, sweptSoftMask, m_brushToolState->settings(),
                            getLayerWidth(), getLayerHeight());
                    if (!raster_rect_empty(source_sampling_rect)) {
                        workspace_rect = source_sampling_rect;
                    }
                }
                if (!m_workspaceWindow.ensureForWriteRect(
                        workspace_rect, m_brushToolState->settings(),
                        brush_samples_layer_color(m_brushToolState->settings()))) {
                    ENGINE_LOG("PaintLayerRuntime::update - failed to prepare bounded workspace");
                    return result;
                }
            }

            if (!m_paintTargets.scratch) {
                ENGINE_LOG("PaintLayerRuntime::update - missing scratch target");
                return result;
            }

            GlHelpers::bindFramebuffer(*m_paintTargets.scratch);
            const RasterIntRect workspace_rect = getWorkspaceRect();
            const glm::vec2 instance_translation = m_workspaceWindow.instanceTranslation();
            m_rasterPaintPass.setInstanceTranslation(instance_translation);

            int scX = layer_dirty.x - (usesBoundedWorkspace() ? workspace_rect.x : 0);
            int scY = layer_dirty.y - (usesBoundedWorkspace() ? workspace_rect.y : 0);
            result.dirty_rect = layer_dirty;
            result.changed_tiles =
                raster_tiles_for_rect(result.dirty_rect, getLayerWidth(), getLayerHeight());

            if (brush_samples_layer_color(m_brushToolState->settings())) {
                renderFilterStampsSequentially(
                    totalInstances, wordsPerStamp, instance_translation, result);
            } else {
                RasterIntRect sc_rect{scX, scY, layer_dirty.width, layer_dirty.height};
                renderBatchedStamps(totalInstances, wordsPerStamp, sc_rect, sweptSoftMask);
            }

            GlHelpers::bindDefaultFramebuffer();
            render_debug_log_gl_errors("PaintLayerRuntime::update paint/composite");
            const bool needs_size_fade_rerender =
                m_brushToolState->settings().sizeFade.forceFadeOut &&
                std::abs(m_brushToolState->settings().sizeFade.end - 1.0f) > 0.001f;
            const bool needs_opacity_fade_rerender =
                m_brushToolState->settings().opacityFade.forceFadeOut &&
                std::abs(m_brushToolState->settings().opacityFade.end - 1.0f) > 0.001f;
            const bool defer_bounded_flush_for_end_fade =
                usesBoundedWorkspace() &&
                m_strokeState.finishingStroke &&
                m_strokeState.needsFadeOut &&
                !m_strokeState.strokeStamps.empty() &&
                (needs_size_fade_rerender || needs_opacity_fade_rerender);
            if (usesBoundedWorkspace() &&
                !defer_bounded_flush_for_end_fade &&
                !m_workspaceWindow.flushDirtyRect(layer_dirty, &m_strokeTileHistory, &result)) {
                ENGINE_LOG("PaintLayerRuntime::update - failed to flush bounded workspace");
                return result;
            }
            result.painted = true;
            m_lastDirtyRect = result.dirty_rect;
        }

        m_strokeState.lastDrawnIndex = m_strokeState.currentStroke.size() - 1;
        return result;
    }

    void PaintLayerRuntime::endStroke()
    {
        if (!m_isDrawing) return;

        m_strokeState.finishingStroke = true;
        update();
        m_strokeState.finishingStroke = false;

        // Apply retroactive end fade if Force Fade Out is enabled
        if (m_strokeState.needsFadeOut) {
            RasterIntRect fade_dirty = rect_from_float_bounds(
                m_strokeState.dirtyMin,
                m_strokeState.dirtyMax,
                getLayerWidth(),
                getLayerHeight());
            const auto t_fade_begin = std::chrono::steady_clock::now();
            if (!applyEndFadeRerender(fade_dirty)) {
                m_isDrawing = false;
                resetStroke();
                return;
            }
        }

        m_paintTargets.swapCanvasPingPong();
        const auto t_finalize_begin = std::chrono::steady_clock::now();
        if (!m_strokeTileHistory.finalize()) {
            ENGINE_LOG("PaintLayerRuntime::endStroke - failed to finalize tile undo history");
        }

        m_isDrawing = false;
        resetStroke();
        GlHelpers::bindDefaultFramebuffer();

#ifdef PLATFORM_ANDROID
        backup();
#endif
    }

    bool PaintLayerRuntime::floodFill(
        int seed_x,
        int seed_y,
        float tolerance,
        bool contiguous)
    {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[bucket.fill] PaintLayerRuntime::floodFill enter seed=(%d,%d) "
                "tolerance=%.3f contiguous=%d",
                seed_x, seed_y, tolerance, contiguous ? 1 : 0);
        }
        if (!isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("[bucket.fill] PaintLayerRuntime::floodFill reject=invalid");
            }
            return false;
        }
        const int layer_w = getLayerWidth();
        const int layer_h = getLayerHeight();
        if (layer_w <= 0 || layer_h <= 0) {
            if (render_debug_enabled()) {
                ENGINE_LOG("[bucket.fill] PaintLayerRuntime::floodFill reject=empty-layer");
            }
            return false;
        }
        if (seed_x < 0 || seed_x >= layer_w ||
            seed_y < 0 || seed_y >= layer_h) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[bucket.fill] PaintLayerRuntime::floodFill reject=seed-out-of-bounds "
                    "seed=(%d,%d) layer=%dx%d",
                    seed_x, seed_y, layer_w, layer_h);
            }
            return false;
        }

        // Snapshot the current clean surface into CPU memory.
        std::vector<std::uint16_t> pixels;
        if (!exportLinearRgba16(&pixels)) {
            return false;
        }

        const BrushSettings& brush = getBrushSettings();
        const float color_r = brush.color.x;
        const float color_g = brush.color.y;
        const float color_b = brush.color.z;
        const float color_a = brush.color.w;
        const std::uint16_t fill_r = glm::packHalf1x16(color_r);
        const std::uint16_t fill_g = glm::packHalf1x16(color_g);
        const std::uint16_t fill_b = glm::packHalf1x16(color_b);
        const std::uint16_t fill_a = glm::packHalf1x16(color_a);

        // Match threshold = (tolerance^2) * 4, applied to the sum of
        // squared per-channel RGBA differences (each channel 0..1).
        const float clamped_tolerance = std::clamp(tolerance, 0.0f, 1.0f);
        const float tolerance_threshold = clamped_tolerance * clamped_tolerance * 4.0f;

        const RasterIntRect changed_bounds = run_bucket_fill_scanline(
            pixels,
            layer_w,
            layer_h,
            seed_x,
            seed_y,
            tolerance_threshold,
            contiguous,
            fill_r,
            fill_g,
            fill_b,
            fill_a);
        if (raster_rect_empty(changed_bounds)) {
            // Nothing matched the seed color; leave the layer untouched and
            // skip the stroke commit so undo history is not polluted.
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[bucket.fill] PaintLayerRuntime::floodFill no-match "
                    "seed=(%d,%d) layer=%dx%d tolerance=%.3f contiguous=%d",
                    seed_x, seed_y, layer_w, layer_h, clamped_tolerance,
                    contiguous ? 1 : 0);
            }
            return true;
        }
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[bucket.fill] PaintLayerRuntime::floodFill replaced "
                "seed=(%d,%d) layer=%dx%d bounds=(%d,%d %dx%d) "
                "fill_rgba=(0x%04x,0x%04x,0x%04x,0x%04x)",
                seed_x, seed_y, layer_w, layer_h,
                changed_bounds.x, changed_bounds.y,
                changed_bounds.width, changed_bounds.height,
                static_cast<unsigned>(fill_r), static_cast<unsigned>(fill_g),
                static_cast<unsigned>(fill_b), static_cast<unsigned>(fill_a));
        }

        // Write the modified pixels back to both clean_source and
        // work_dest so the live display already shows the fill.
        TiledRasterRuntime* canonical = m_workspaceWindow.canonicalRuntime();
        const bool has_canonical = canonical && canonical->isInitialized();
        const bool bounded = usesBoundedWorkspace();

        if (bounded) {
            // Bounded workspace: m_paintTargets is sized to the workspace
            // rect, not the full layer, so it cannot hold the full-layer
            // fill pixels. The compositing path reads from canonical tiles
            // (not the bounded workspace) in this mode, so commit the
            // modified full layer directly to canonical via the
            // rect-preserving import. importLinearRgba16Rect only writes
            // to tiles that intersect the rect, preserving canonical
            // contents elsewhere. If canonical does not exist yet, the
            // fill is dropped (matches the no-canonical branch below).
            //
            // The bounded workspace's clean_source/work_dest are a
            // snapshot of the canonical at the time the workspace was
            // built, so a brush stroke performed after the fill would
            // otherwise sample stale pixels for the fill area. Re-hydrate
            // the workspace from the just-updated canonical so subsequent
            // strokes blend against the new pixels.
            if (has_canonical) {
                if (!canonical->importLinearRgba16Rect(
                        pixels.data(), layer_w, layer_h,
                        /*pixels_top_to_bottom=*/false,
                        RasterIntRect{0, 0, layer_w, layer_h})) {
                    if (render_debug_enabled()) {
                        ENGINE_LOG(
                            "[bucket.fill] PaintLayerRuntime::floodFill reject="
                            "import-to-canonical-failed bounds=(%d,%d %dx%d)",
                            changed_bounds.x, changed_bounds.y,
                            changed_bounds.width, changed_bounds.height);
                    }
                    return false;
                }
                if (!m_workspaceWindow.refreshFromCanonical()) {
                    if (render_debug_enabled()) {
                        ENGINE_LOG(
                            "[bucket.fill] PaintLayerRuntime::floodFill warn="
                            "workspace-refresh-failed");
                    }
                }
            }
        } else {
            if (!importLinearRgba16(
                    pixels.data(), layer_w, layer_h,
                    /*pixels_top_to_bottom=*/false)) {
                return false;
            }
        }

        m_lastDirtyRect = changed_bounds;

        // Populate the brush stroke tile history so finalizeCommittedBrushStroke
        // treats this click as a single undoable stroke. We need the canonical
        // tiled runtime to exist for the before-framebuffer snapshot to be
        // meaningful; if it doesn't exist yet, the first fill simply won't be
        // undoable (subsequent fills will be, mirroring the brush pipeline
        // behavior for the very first stroke on a fresh layer).
        if (!has_canonical) {
            return true;
        }

        m_strokeTileHistory.beginStroke();
        const std::vector<RasterTileCoord> tiles =
            raster_tiles_for_rect(changed_bounds, layer_w, layer_h);
        for (RasterTileCoord coord : tiles) {
            if (!m_strokeTileHistory.recordBefore(coord)) {
                ENGINE_LOG(
                    "PaintLayerRuntime::floodFill - recordBefore failed for tile (%d,%d)",
                    coord.x,
                    coord.y);
            }
        }
        if (!bounded) {
            // In unbounded mode the modified pixels live in clean_source;
            // copy that rect into canonical tiles so the after-framebuffer
            // snapshot reflects the post-fill state. The fill rect may not
            // be tile-aligned, so copy the aligned rect that contains every
            // affected tile. Bounded mode already wrote to canonical above.
            const RasterIntRect aligned_bounds =
                align_rect_to_tiles(changed_bounds, layer_w, layer_h);
            if (!raster_rect_empty(aligned_bounds)) {
                const Framebuffer* clean_source = m_paintTargets.clean_source;
                if (clean_source && clean_source->isValid()) {
                    if (!canonical->copyFramebufferRectToTiles(
                            *clean_source,
                            aligned_bounds,
                            aligned_bounds)) {
                        ENGINE_LOG(
                            "PaintLayerRuntime::floodFill - failed to copy fill rect to canonical tiles");
                    }
                }
            }
        }
        for (RasterTileCoord coord : tiles) {
            if (!m_strokeTileHistory.recordAfter(coord)) {
                ENGINE_LOG(
                    "PaintLayerRuntime::floodFill - recordAfter failed for tile (%d,%d)",
                    coord.x,
                    coord.y);
            }
        }
        if (!m_strokeTileHistory.finalize()) {
            ENGINE_LOG("PaintLayerRuntime::floodFill - stroke tile history finalize failed");
        }
        return true;
    }

    void PaintLayerRuntime::onResourcesRecreated()
    {
        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Restoring PaintLayerRuntime state after context loss...");
        }

        if (usesBoundedWorkspace()) {
            TiledRasterRuntime* canonical = m_workspaceWindow.canonicalRuntime();
            const int layer_width = getLayerWidth();
            const int layer_height = getLayerHeight();
            if (!initializeLayerWorkspace(layer_width, layer_height)) {
                if (render_debug_enabled()) {
                    ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate bounded workspace resources");
                }
            }
            setCanonicalRuntime(canonical);
            return;
        }

        if (!m_paintTargets.recreate(m_width, m_height)) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate raster paint targets");
            }
            return;
        }
        if (!m_brushPrograms.recreate()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to recreate brush program set");
            }
            return;
        }
        createBrushUBO();
        bindHelperDependencies();
        if (!reloadBrushRuntimeResources()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to reload brush runtime resources");
            }
            return;
        }
        if (!initializeRasterPaintPassResources()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Failed to rewire raster paint pass resources");
            }
            return;
        }

        updateUBO();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();

        // Restore PaintLayerRuntime content from backup
        if (m_backupValid && !m_backupPixels.empty()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Restoring content from backup (%zu half words)...", m_backupPixels.size());
            }
            
            if (m_paintTargets.clean_source && m_paintTargets.clean_source->getColorTexture()) {
                (void)GlHelpers::uploadTextureHalfFloatRgbaRect(
                    *m_paintTargets.clean_source->getColorTexture(),
                    0,
                    0,
                    m_width,
                    m_height,
                    m_backupPixels.data());
            }
            
            if (render_debug_enabled()) {
                render_debug_log_gl_errors("PaintLayerRuntime::onResourcesRecreated content restore");
            }
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Content restored successfully");
            }
        } else {
            if (!m_backupPixels.empty()) {
                if (render_debug_enabled()) {
                    ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - Backup exists but marked invalid, clearing PaintLayerRuntime");
                }
            } else {
                if (render_debug_enabled()) {
                    ENGINE_LOG("PaintLayerRuntime::onResourcesRecreated - No backup available, clearing PaintLayerRuntime");
                }
            }
            clear();
        }
        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime restoration complete");
        }
    }

    void PaintLayerRuntime::releaseGpuResourcesForContextLoss()
    {
        m_rasterPaintPass.shutdown();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_brushSettingsUBO.reset();
        if (m_brushToolState == m_ownedBrushToolState.get()) {
            m_brushToolState->releaseGpuResourcesForContextLoss();
        }
        m_brushDrawCache.invalidate();
    }

    bool PaintLayerRuntime::exportLinearRgba16(std::vector<std::uint16_t>* out_pixels) const
    {
        if (!out_pixels) {
            return false;
        }
        out_pixels->clear();
        if (usesBoundedWorkspace() && m_workspaceWindow.canonicalRuntime()) {
            return m_workspaceWindow.canonicalRuntime()->exportLinearRgba16(out_pixels);
        }
        if (!isValid()) {
            return false;
        }
        if (m_width <= 0 || m_height <= 0) {
            return false;
        }

        out_pixels->resize(
            static_cast<std::size_t>(m_width) *
            static_cast<std::size_t>(m_height) *
            4u);
        if (!GlHelpers::readFramebufferHalfFloatRgbaRect(
                *m_paintTargets.clean_source,
                0,
                0,
                m_width,
                m_height,
                out_pixels->data())) {
            out_pixels->clear();
            return false;
        }
        return true;
    }

    bool PaintLayerRuntime::importLinearRgba16(
        const std::uint16_t* pixels,
        int width,
        int height,
        bool pixels_top_to_bottom)
    {
        if (!pixels || width <= 0 || height <= 0) {
            return false;
        }

        const std::size_t width_size = static_cast<std::size_t>(width);
        const std::size_t height_size = static_cast<std::size_t>(height);
        if (width_size > (std::numeric_limits<std::size_t>::max() / 4u)) {
            return false;
        }

        if (!initialize(width, height)) {
            return false;
        }
        std::vector<std::uint16_t> upload_storage;
        const std::uint16_t* upload_pixels = pixels_in_gl_row_order(
            pixels,
            width,
            height,
            pixels_top_to_bottom,
            &upload_storage);
        if (!GlHelpers::uploadTextureHalfFloatRgbaRect(
                *m_paintTargets.clean_source->getColorTexture(),
                0,
                0,
                width,
                height,
                upload_pixels)) {
            return false;
        }
        if (!GlHelpers::uploadTextureHalfFloatRgbaRect(
                *m_paintTargets.work_dest->getColorTexture(),
                0,
                0,
                width,
                height,
                upload_pixels)) {
            return false;
        }
        return true;
    }

    int PaintLayerRuntime::applyBrushSettings(const BrushSettings& settings)
    {
        const int status = m_brushToolState->applySettings(settings);
        if (status != 0) {
            return status;
        }
        return refreshBrushToolState() ? 0 : 2;
    }

    bool PaintLayerRuntime::setBrushToolState(BrushToolState* brush_tool_state)
    {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "PaintLayerRuntime::setBrushToolState - requested=%p current=%p",
                static_cast<void*>(brush_tool_state),
                static_cast<void*>(m_brushToolState));
        }
        if (!brush_tool_state) {
            if (!m_ownedBrushToolState) {
                m_ownedBrushToolState = std::make_unique<BrushToolState>();
            }
            brush_tool_state = m_ownedBrushToolState.get();
        }
        m_brushToolState = brush_tool_state;
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_rasterPaintPass.setBrushRuntimeResources(&m_brushToolState->resources());
        const bool ok = refreshBrushToolState();
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "PaintLayerRuntime::setBrushToolState - result=%d bound=%p",
                ok ? 1 : 0,
                static_cast<void*>(m_brushToolState));
        }
        return ok;
    }

    bool PaintLayerRuntime::refreshBrushToolState()
    {
        if (!m_brushToolState) {
            ENGINE_LOG_WARN("PaintLayerRuntime::refreshBrushToolState - missing brush state, creating owned state");
            return setBrushToolState(nullptr);
        }
        m_strokeState.runtimeResources = &m_brushToolState->resources();
        m_rasterPaintPass.setBrushRuntimeResources(&m_brushToolState->resources());
        BrushBakeContext bake_context{
            &m_brushPrograms,
            m_brushSettingsUBO.get(),
            m_brushPrograms.quadMesh(),
        };
        if (!m_brushToolState->prepareDerivedGpuResources(&bake_context)) {
            ENGINE_LOG_ERROR(
                "PaintLayerRuntime::refreshBrushToolState - prepareDerivedGpuResources failed brushState=%p ubo=%p quad=%p noise=%p brushTex=%p brushArray=%p maskTex=%p maskArray=%p",
                static_cast<void*>(m_brushToolState),
                static_cast<void*>(m_brushSettingsUBO.get()),
                static_cast<void*>(m_brushPrograms.quadMesh()),
                static_cast<void*>(m_brushToolState->resources().noiseMap.get()),
                static_cast<void*>(m_brushToolState->resources().brushTexture.get()),
                static_cast<void*>(m_brushToolState->resources().brushTextureArray.get()),
                static_cast<void*>(m_brushToolState->resources().maskTexture.get()),
                static_cast<void*>(m_brushToolState->resources().maskTextureArray.get()));
            return false;
        }
        if (m_brushSettingsUBO) {
            updateUBO();
        }
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        return true;
    }

    void PaintLayerRuntime::setCanvasSampleUnderlay(const Framebuffer* underlay)
    {
        m_canvasSampleUnderlay = underlay;
        m_canvasSampleCacheValid = false;
    }

    void PaintLayerRuntime::clearCanvasSampleUnderlay()
    {
        m_canvasSampleUnderlay = nullptr;
        m_canvasSampleCacheValid = false;
    }

    void PaintLayerRuntime::backup()
    {
        if (!m_paintTargets.clean_source || !m_paintTargets.clean_source->isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::backup - No valid source to backup from");
            }
            return;
        }

        const Texture* texture = m_paintTargets.clean_source->getColorTexture();
        if (!texture || !texture->isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::backup - No valid PaintLayerRuntime texture to read");
            }
            return;
        }

        m_backupPixels.resize(
            static_cast<std::size_t>(m_width) *
            static_cast<std::size_t>(m_height) *
            4u);
        if (!GlHelpers::readFramebufferHalfFloatRgbaRect(
                *m_paintTargets.clean_source,
                0,
                0,
                m_width,
                m_height,
                m_backupPixels.data())) {
            m_backupPixels.clear();
            if (render_debug_enabled()) {
                ENGINE_LOG("PaintLayerRuntime::backup - Texture readback failed, backup may be invalid");
            }
            return;
        }

        m_backupValid = true;
        if (render_debug_enabled()) {
            ENGINE_LOG("PaintLayerRuntime backed up to RAM (%zu half words)", m_backupPixels.size());
        }
    }
} // namespace AnimationAPP
