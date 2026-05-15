#include <cmath>
#include <utility>
#include <algorithm>
#include <fstream>
#include <limits>
#include <gtc/matrix_transform.hpp>
#include <gtc/type_ptr.hpp>
#include <stb_image.h>
#include <cstdlib>
#include <cstring>

#include "platform/log.h"
#include "io/png_io.h"
#include "rendering/canvas.h"
#include "rendering/render_debug.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"
#include "brush_engine/brush_preset.h"
#include "brush_engine/brush_runtime_resources.h"
#include "brush_engine/stamp_packing.h"
#include "brush_engine/stroke_pipeline.h"
#include "core/constants.h"

namespace AnimationAPP {

    namespace {
        float srgbByteToLinearFloat(unsigned char value)
        {
            const float c = static_cast<float>(value) / 255.0f;
            return c <= 0.04045f
                ? c / 12.92f
                : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }

        unsigned char linearFloatToSrgbByte(float value)
        {
            const float c = std::clamp(value, 0.0f, 1.0f);
            const float encoded = c <= 0.0031308f
                ? c * 12.92f
                : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
            return static_cast<unsigned char>(
                std::clamp(std::lround(encoded * 255.0f), 0l, 255l));
        }

        std::vector<float> srgbBytesToLinearFloats(const unsigned char* pixels, int width, int height)
        {
            std::vector<float> linear(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            for (std::size_t i = 0; i < linear.size(); i += 4) {
                linear[i + 0] = srgbByteToLinearFloat(pixels[i + 0]);
                linear[i + 1] = srgbByteToLinearFloat(pixels[i + 1]);
                linear[i + 2] = srgbByteToLinearFloat(pixels[i + 2]);
                linear[i + 3] = static_cast<float>(pixels[i + 3]) / 255.0f;
            }
            return linear;
        }

        std::vector<unsigned char> linearFloatsToSrgbBytes(const float* pixels, int width, int height)
        {
            std::vector<unsigned char> srgb(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            for (std::size_t i = 0; i < srgb.size(); i += 4) {
                srgb[i + 0] = linearFloatToSrgbByte(pixels[i + 0]);
                srgb[i + 1] = linearFloatToSrgbByte(pixels[i + 1]);
                srgb[i + 2] = linearFloatToSrgbByte(pixels[i + 2]);
                srgb[i + 3] = static_cast<unsigned char>(
                    std::clamp(std::lround(std::clamp(pixels[i + 3], 0.0f, 1.0f) * 255.0f), 0l, 255l));
            }
            return srgb;
        }

        std::vector<float> readLinearCanvasPixels(const Framebuffer* source, int width, int height)
        {
            std::vector<float> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
            source->bind(false, GL_READ_FRAMEBUFFER);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, width, height, GL_RGBA, GL_FLOAT, pixels.data());
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            Framebuffer::bindDefault();

            if (glGetError() != GL_NO_ERROR) {
                pixels.clear();
            }
            return pixels;
        }

        void flip_rows_rgba8(std::vector<std::uint8_t>* pixels, int width, int height)
        {
            if (!pixels || width <= 0 || height <= 1) {
                return;
            }
            const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
            std::vector<std::uint8_t> temp(row_bytes);
            for (int y = 0; y < height / 2; ++y) {
                const std::size_t top = static_cast<std::size_t>(y) * row_bytes;
                const std::size_t bottom =
                    static_cast<std::size_t>(height - 1 - y) * row_bytes;
                std::memcpy(temp.data(), pixels->data() + top, row_bytes);
                std::memcpy(pixels->data() + top, pixels->data() + bottom, row_bytes);
                std::memcpy(pixels->data() + bottom, temp.data(), row_bytes);
            }
        }
    }

    #pragma region Constructors Destructors
    Canvas::Canvas()
        : m_isDrawing(false)
        , m_width(0)
        , m_height(0)
    {
        m_strokeState.runtimeResources = &m_brushRuntimeResources;
    }

    Canvas::Canvas(Canvas&& other) noexcept
        : m_paintTargets(std::move(other.m_paintTargets))
        , m_brushPrograms(std::move(other.m_brushPrograms))
        , m_brushDrawCache(other.m_brushDrawCache)
        , m_rasterPaintPass(std::move(other.m_rasterPaintPass))
        , m_brushSettingsUBO(std::exchange(other.m_brushSettingsUBO, nullptr))
        , m_noiseMap(std::move(other.m_noiseMap))
        , m_brushSettings(other.m_brushSettings)
        , m_brushRuntimeResources(std::move(other.m_brushRuntimeResources))
        , m_backupPixels(std::move(other.m_backupPixels))
        , m_backupValid(std::exchange(other.m_backupValid, false))
        , m_strokeState(std::move(other.m_strokeState))
        , m_preStrokeVelocity(std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f)))
        , m_lastHoverPos(std::exchange(other.m_lastHoverPos, glm::vec2(0.0f)))
        , m_lastHoverTime(std::exchange(other.m_lastHoverTime, 0.0))
        , m_hasPreStrokeVelocity(std::exchange(other.m_hasPreStrokeVelocity, false))
        , m_isDrawing(std::exchange(other.m_isDrawing, false))
        , m_width(std::exchange(other.m_width, 0))
        , m_height(std::exchange(other.m_height, 0))
        , m_projection(other.m_projection)
        , m_quadMesh(std::move(other.m_quadMesh))
        , m_colorQuadMesh(std::move(other.m_colorQuadMesh))
        , m_softMaskSegmentMesh(std::move(other.m_softMaskSegmentMesh))
        , m_instanceData(std::move(other.m_instanceData))
    {
        m_strokeState.runtimeResources = &m_brushRuntimeResources;
        m_brushDrawCache.invalidate();
        other.m_strokeState.runtimeResources = nullptr;
        other.m_rasterPaintPass.shutdown();
        initializeRasterPaintPassResources();
    }

    Canvas& Canvas::operator=(Canvas&& other) noexcept
    {
        if (this != &other) {
            shutdown();

            m_paintTargets = std::move(other.m_paintTargets);
            m_brushPrograms = std::move(other.m_brushPrograms);
            m_brushDrawCache = other.m_brushDrawCache;
            m_rasterPaintPass = std::move(other.m_rasterPaintPass);
            m_brushSettingsUBO = std::exchange(other.m_brushSettingsUBO, nullptr);
            m_noiseMap = std::move(other.m_noiseMap);
            m_brushSettings = other.m_brushSettings;
            m_brushRuntimeResources = std::move(other.m_brushRuntimeResources);
            m_backupPixels = std::move(other.m_backupPixels);
            m_backupValid = std::exchange(other.m_backupValid, false);
            m_strokeState = std::move(other.m_strokeState);
            m_preStrokeVelocity = std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f));
            m_lastHoverPos = std::exchange(other.m_lastHoverPos, glm::vec2(0.0f));
            m_lastHoverTime = std::exchange(other.m_lastHoverTime, 0.0);
            m_hasPreStrokeVelocity = std::exchange(other.m_hasPreStrokeVelocity, false);
            m_isDrawing = std::exchange(other.m_isDrawing, false);
            m_width = std::exchange(other.m_width, 0);
            m_height = std::exchange(other.m_height, 0);
            m_projection = other.m_projection;
            m_quadMesh = std::move(other.m_quadMesh);
            m_colorQuadMesh = std::move(other.m_colorQuadMesh);
            m_softMaskSegmentMesh = std::move(other.m_softMaskSegmentMesh);
            m_instanceData = std::move(other.m_instanceData);

            m_strokeState.runtimeResources = &m_brushRuntimeResources;
            m_brushDrawCache.invalidate();
            other.m_strokeState.runtimeResources = nullptr;
            other.m_rasterPaintPass.shutdown();
            initializeRasterPaintPassResources();
        }
        return *this;
    }

    Canvas::~Canvas()
    {
        shutdown();
    }

    #pragma region Initializers

    bool Canvas::initialize(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("Canvas::initialize - Invalid dimensions: %dx%d", width, height);
            return false;
        }

        m_width = width;
        m_height = height;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        if (!m_paintTargets.initialize(width, height)) {
            ENGINE_LOG("Canvas::initialize - Failed to initialize raster paint targets");
            return false;
        }

        if (!m_brushPrograms.initialize()) {
            ENGINE_LOG("Canvas::initialize - Failed to initialize brush programs");
            return false;
        }

        // Set up GL state for brush rendering
        setupBrushBlendState();

        // Create instanced rendering resources
        createMesh();
        createBrushUBO();

        clear(1.0f, 1.0f, 1.0f, 1.0f);

        checkGLError("Canvas::initialize - After resource creation");

        if (!loadNoiseMap()) {
            ENGINE_LOG("Canvas initialization FAILED: could not load \"assets/textures/noise.png\"");
            return false;
        }

        if (!initializeRasterPaintPassResources()) {
            ENGINE_LOG("Canvas::initialize - Failed to initialize raster paint pass");
            return false;
        }

        ENGINE_LOG("Canvas initialized: %dx%d (Instanced Rendering Enabled)", width, height);
        createDefaultBrushes();
        return true;
    }

    bool Canvas::resize(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG("Canvas::resize - Invalid dimensions: %dx%d", width, height);
            return false;
        }

        if (width == m_width && height == m_height) {
            return true;
        }

        if (!isValid()) {
            return initialize(width, height);
        }

        if (!m_paintTargets.resize(width, height)) {
            ENGINE_LOG("Canvas::resize - Failed to resize raster paint targets");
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
        m_strokeState.runtimeResources = &m_brushRuntimeResources;
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = false;
        m_backupValid = false;

        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();
        setupBrushBlendState();
        Framebuffer::bindDefault();

        ENGINE_LOG("Canvas resized: %dx%d", width, height);
        return true;
    }

    void Canvas::shutdown()
    {
        m_quadMesh.reset();
        m_colorQuadMesh.reset();
        m_softMaskSegmentMesh.reset();
        m_brushSettingsUBO.reset();
        m_noiseMap.reset();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.shutdown();
    }

    bool Canvas::loadNoiseMap()
    {
        std::vector<std::uint8_t> file_data;
        if (!Utilities::LoadFile("assets/textures/noise.png", file_data)) {
            return false;
        }

        int width = 0;
        int height = 0;
        int channels = 0;
        std::uint8_t* pixels = stbi_load_from_memory(
            file_data.data(),
            static_cast<int>(file_data.size()),
            &width,
            &height,
            &channels,
            3);
        if (!pixels) {
            return false;
        }

        auto noise_map = std::make_unique<Texture2D>();
        const bool created = noise_map->create(
            "NoiseMap",
            width,
            height,
            pixels,
            GL_RGB8,
            GL_RGB,
            GL_UNSIGNED_BYTE,
            true);
        stbi_image_free(pixels);
        if (!created) {
            return false;
        }

        noise_map->setParameters(GL_NEAREST, GL_NEAREST, GL_REPEAT, GL_REPEAT);
        m_noiseMap = std::move(noise_map);
        return true;
    }

    bool Canvas::reloadBrushRuntimeResources()
    {
        BrushRuntimeResources rebuilt;
        if (!load_main_brush_runtime_resources(m_brushSettings, rebuilt)) {
            return false;
        }
        if (!load_mask_brush_runtime_resources(m_brushSettings, rebuilt)) {
            return false;
        }
        m_brushRuntimeResources = std::move(rebuilt);
        m_strokeState.runtimeResources = &m_brushRuntimeResources;
        return true;
    }

    bool Canvas::initializeRasterPaintPassResources()
    {
        if (m_width <= 0 || m_height <= 0 || !m_brushSettingsUBO || !m_quadMesh ||
            !m_colorQuadMesh || !m_softMaskSegmentMesh || !m_noiseMap ||
            !m_paintTargets.scratch || !m_paintTargets.buffer_a ||
            !m_paintTargets.buffer_b || !m_brushPrograms.composite_shader.isValid()) {
            return false;
        }

        return m_rasterPaintPass.initialize(
            &m_brushPrograms,
            &m_paintTargets,
            &m_brushDrawCache,
            m_brushSettingsUBO.get(),
            &m_brushRuntimeResources,
            m_noiseMap.get(),
            m_quadMesh.get(),
            m_colorQuadMesh.get(),
            m_softMaskSegmentMesh.get());
    }

    void Canvas::setupBrushBlendState()
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glBlendEquation(GL_FUNC_ADD);
    }

    bool Canvas::usesColorScratch() const
    {
        return m_brushSettings.type == BrushType::Smudge ||
               m_brushSettings.type == BrushType::Blur ||
               !m_brushSettings.colorDynamics.isDefault() ||
               !m_brushSettings.colorMix.isDefault();
    }

    bool Canvas::samplesCanvasColor() const
    {
        return m_brushSettings.type == BrushType::Smudge ||
               m_brushSettings.type == BrushType::Blur ||
               !m_brushSettings.colorMix.isDefault();
    }

    bool Canvas::usesSweptSoftMask() const
    {
        return m_brushSettings.accumulationMode == AccumulationMode::SweptSoftMask &&
               !m_paintTargets.scratch_stores_color &&
               m_brushSettings.type == BrushType::Standard &&
               m_brushSettings.dabShape == DabShape::Ellipse &&
               !m_brushSettings.maskingBrush.enabled &&
               !m_brushRuntimeResources.brushTexture &&
               !m_brushRuntimeResources.brushTextureArray &&
               m_brushSettings.colorDynamics.isDefault() &&
               m_brushSettings.colorMix.isDefault();
    }

    void Canvas::createMesh()
    {
        m_quadMesh = std::make_unique<Mesh>();
        m_quadMesh->setName("BrushMesh");
        m_colorQuadMesh = std::make_unique<Mesh>();
        m_colorQuadMesh->setName("BrushColorMesh");
        m_softMaskSegmentMesh = std::make_unique<Mesh>();
        m_softMaskSegmentMesh->setName("SoftMaskSegmentMesh");
        
        // ============================================================================
        // PACKED INSTANCE BUFFER (56 bytes / 14 uint32_t per instance)
        // ============================================================================
        // Layout:
        //   [0-1]  Position.xy         (vec2 as 2 floats)
        //   [2]    Size                (float)
        //   [3]    RotationPacked      (mainRot[16] | maskRot[16])
        //   [4]    OpacityFlow         (opacity[16] | flow[16])
        //   [5]    AspectMaskScale     (aspect[16] | maskScale[16])
        //   [6]    PackedFlags         (layerIdx[8] | maskLayerIdx[8] | seed[14] | flipH[1] | flipV[1])
        //   [7]    PaintColor          (RGBA8)
        //   [8]    MixDarken           (mix[16] | darken[16])
        //   [9]    SmudgePickupLength  (pickup[16] | length[16])
        //   [10]   SmudgeRadiusBlend   (radius[16] | colorBlend[16])
        //   [11]   StrokeDirection     (snorm16 x/y)
        //   [12]   PreviousDabOffset   (snorm16 x/y, normalized by stamp size)
        //   [13]   SmudgeAlphaBucket   (transparency[16] | bucket[16])
        // ============================================================================

        constexpr std::size_t coverageStride = PACKED_COVERAGE_STAMP_SIZE * sizeof(uint32_t);  // 28 bytes
        std::vector<VertexAttribute> coverageAttribs{
            {0, 2, GL_FLOAT, GL_FALSE, (GLsizei)coverageStride, (void*)0, 1},
            {1, 1, GL_FLOAT, GL_FALSE, (GLsizei)coverageStride, (void*)(2 * sizeof(uint32_t)), 1},
            {2, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverageStride, (void*)(3 * sizeof(uint32_t)), 1},
            {3, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverageStride, (void*)(4 * sizeof(uint32_t)), 1},
            {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverageStride, (void*)(5 * sizeof(uint32_t)), 1},
            {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverageStride, (void*)(6 * sizeof(uint32_t)), 1}
        };

        constexpr std::size_t softSegmentStride = PACKED_SOFT_SEGMENT_SIZE * sizeof(uint32_t);  // 32 bytes
        std::vector<VertexAttribute> softSegmentAttribs{
            {0, 2, GL_FLOAT, GL_FALSE, (GLsizei)softSegmentStride, (void*)0, 1},
            {1, 2, GL_FLOAT, GL_FALSE, (GLsizei)softSegmentStride, (void*)(2 * sizeof(uint32_t)), 1},
            {2, 1, GL_FLOAT, GL_FALSE, (GLsizei)softSegmentStride, (void*)(4 * sizeof(uint32_t)), 1},
            {3, 1, GL_FLOAT, GL_FALSE, (GLsizei)softSegmentStride, (void*)(5 * sizeof(uint32_t)), 1},
            {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)softSegmentStride, (void*)(6 * sizeof(uint32_t)), 1},
            {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)softSegmentStride, (void*)(7 * sizeof(uint32_t)), 1}
        };

        constexpr std::size_t stride = PACKED_STAMP_SIZE * sizeof(uint32_t);  // 56 bytes
        std::vector<VertexAttribute> instanceAttribs{
            // Position (vec2 as 2 floats) - loc 0
            {0, 2, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)0, 1},
            // Size (float) - loc 1
            {1, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride, (void*)(2 * sizeof(uint32_t)), 1},
            // RotationPacked (uint) - loc 2
            {2, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(3 * sizeof(uint32_t)), 1},
            // OpacityFlow (uint) - loc 3
            {3, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(4 * sizeof(uint32_t)), 1},
            // AspectMaskScale (uint) - loc 4
            {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(5 * sizeof(uint32_t)), 1},
            // PackedFlags (uint) - loc 5
            {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(6 * sizeof(uint32_t)), 1},
            // PaintColor (uint RGBA8) - loc 6
            {6, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(7 * sizeof(uint32_t)), 1},
            // MixDarken (uint unorm16 pair) - loc 7
            {7, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(8 * sizeof(uint32_t)), 1},
            // SmudgePickupLength (uint unorm16 pair) - loc 8
            {8, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(9 * sizeof(uint32_t)), 1},
            // SmudgeRadiusBlend (uint unorm16 pair) - loc 9
            {9, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(10 * sizeof(uint32_t)), 1},
            // StrokeDirection (uint snorm16 pair) - loc 10
            {10, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(11 * sizeof(uint32_t)), 1},
            // PreviousDabOffset (uint snorm16 pair) - loc 11
            {11, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(12 * sizeof(uint32_t)), 1},
            // SmudgeAlphaBucket (uint unorm16 pair) - loc 12
            {12, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)(13 * sizeof(uint32_t)), 1}
		};
        
        // Initialize with empty capacity
        m_quadMesh->setInstanceData(nullptr, 0, coverageAttribs, GL_STREAM_DRAW);
        m_colorQuadMesh->setInstanceData(nullptr, 0, instanceAttribs, GL_STREAM_DRAW);
        m_softMaskSegmentMesh->setInstanceData(nullptr, 0, softSegmentAttribs, GL_STREAM_DRAW);
    }

    void Canvas::createBrushUBO()
    {
        m_brushSettingsUBO = std::make_unique<TypedUniformBuffer<BrushSettingsLayout>>();
        m_brushSettingsUBO->setName("BrushSettingsUBO");
    }

    #pragma endregion

    void Canvas::updateUBO()
    {
        BrushSettingsLayout settings{};
        settings.bufferUniformColor = m_brushSettings.color;
        settings.bufferUniformStrokeOpacity = 1.0f;
        settings.bufferUniformSharpness = m_brushSettings.sharpness.baseValue;
        settings.bufferUniformHardness = m_brushSettings.hardness.baseValue;
        settings.bufferUniformMode = (int)m_brushSettings.blendMode;
        settings.bufferUniformAccumulationMode = (int)m_brushSettings.accumulationMode;

        // Extended parameters
        settings.bufferUniformSoftness = m_brushSettings.softness.baseValue;
        settings.bufferUniformSharpnessThreshold = m_brushSettings.sharpnessThreshold;
        settings.bufferUniformDarken = m_brushSettings.colorMix.darken.baseValue;
        settings.bufferUniformMix = m_brushSettings.colorMix.mix.baseValue;
        settings.bufferUniformAntiAliasing = m_brushSettings.precision.antiAliasing;
        settings.bufferUniformHSVShift = glm::vec3(
            m_brushSettings.colorDynamics.hue.baseValue,
            m_brushSettings.colorDynamics.saturation.baseValue,
            m_brushSettings.colorDynamics.value.baseValue
        );
        settings.bufferUniformTipShape0 = glm::vec4(
            m_brushSettings.hfade,
            m_brushSettings.vfade,
            m_brushSettings.density,
            m_brushSettings.randomness);
        settings.bufferUniformTipShape1 = glm::vec4(
            m_brushSettings.superellipsePower,
            m_brushSettings.spikeCount,
            m_brushSettings.spikeDepth,
            static_cast<float>(m_brushSettings.dabShape));

        // TypedUniformBuffer handles caching and dirty range tracking automatically
        m_brushSettingsUBO->update(settings);
    }

    #pragma region Math

    float Canvas::getInputValue(InputSource src, float pressure, float speed, float tiltMag) const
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

    void Canvas::updateHoverPosition(glm::vec2 position, double timestamp)
    {
        // Calculate velocity from hover movement (for pre-stroke direction)
        if (m_lastHoverTime > 0.0) {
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

#pragma endregion

    void Canvas::clear(float r, float g, float b, float a)
    {
        glDisable(GL_FRAMEBUFFER_SRGB);
        m_paintTargets.scratch->bind();
        m_paintTargets.scratch->clear(0, 0, 0, 0);
        glEnable(GL_FRAMEBUFFER_SRGB);
        m_paintTargets.buffer_a->bind();
        m_paintTargets.buffer_a->clear(r, g, b, a);
        m_paintTargets.buffer_b->bind();
        m_paintTargets.buffer_b->clear(r, g, b, a);
        glDisable(GL_FRAMEBUFFER_SRGB);
    }

    void Canvas::resetStroke()
    {
        reset_stroke_state(m_strokeState, m_width, m_height);
        m_strokeState.runtimeResources = &m_brushRuntimeResources;
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();
        m_strokeState.currentStroke.clear();
        m_strokeState.inputHistory.clear();
        m_paintTargets.scratch->bind();
        m_paintTargets.scratch->clear(0, 0, 0, 0);
    }

    void Canvas::beginStroke(const StrokePoint& point)
    {
        resetStroke();

        if (!m_paintTargets.ensureScratchFormat(usesColorScratch())) {
            ENGINE_LOG("Canvas::beginStroke - Scratch framebuffer format setup failed");
            return;
        }
        if (m_brushSettings.type == BrushType::Smudge &&
            m_brushSettings.smudge.mode == SmudgeMode::MyPaintClassic) {
            if (!m_paintTargets.ensureSmudgeStateTargets()) {
                ENGINE_LOG("Canvas::beginStroke - Smudge state setup failed");
                return;
            }
            m_paintTargets.clearSmudgeStateTargets();
        }
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();
        m_strokeState.hasPreviousSmudgeDab = false;
        m_strokeState.previousSmudgeDabPos = point.position;

        m_paintTargets.clean_source->bind(false, GL_READ_FRAMEBUFFER);
        m_paintTargets.work_dest->bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(0, 0, m_width, m_height,
            0, 0, m_width, m_height,
            GL_COLOR_BUFFER_BIT, GL_NEAREST);
        Framebuffer::bindDefault();

        m_strokeState.filteredPos = point.position;

        m_strokeState.currentStroke.push_back(point);
        m_strokeState.lastStrokePoint = point;
        m_isDrawing = true;
        if (m_brushSettings.dabsPerSecond > 0.0f) {
            m_strokeState.nextTimedDabTime =
                point.timestamp + (1.0 / static_cast<double>(m_brushSettings.dabsPerSecond));
        }

        // Force-fade rerender works only when per-stamp color does not depend on
        // live canvas sampling.
        const bool hasColorMixSampling =
            std::abs(m_brushSettings.colorMix.darken.baseValue) > 0.001f ||
            std::abs(m_brushSettings.colorMix.mix.baseValue) > 0.001f ||
            m_brushSettings.colorMix.pressureDarken ||
            m_brushSettings.colorMix.pressureMix;
        const bool hasLiveCanvasSampling =
            m_brushSettings.type == BrushType::Smudge ||
            m_brushSettings.type == BrushType::Blur;
        const bool allowsFadeRerender = !hasColorMixSampling && !hasLiveCanvasSampling;

        // Cache fade-out need for Conditional Single Storage optimization.
        m_strokeState.needsFadeOut = allowsFadeRerender &&
                                     ((m_brushSettings.sizeFade.forceFadeOut &&
                                       std::abs(m_brushSettings.sizeFade.end - 1.0f) > 0.001f) ||
                                      (m_brushSettings.opacityFade.forceFadeOut &&
                                       std::abs(m_brushSettings.opacityFade.end - 1.0f) > 0.001f));
        
        // For direction-driven rotation modes: defer first stamp until a tangent exists.
        if (m_brushSettings.rotationMode == RotationMode::StrokeDirection ||
            m_brushSettings.rotationMode == RotationMode::DrawingAngle) {
            m_strokeState.firstStampDeferred = true;
            m_strokeState.deferredFirstPoint = point;
        } else {
            m_strokeState.firstStampDeferred = false;
        }
    }

    void Canvas::continueStroke(const StrokePoint& point, float dt)
    {
        if (!m_isDrawing) {
            return;
        }

        if (m_brushSettings.precision.useWeightedSmoothing) {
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
            float smoothFactor = glm::clamp(m_brushSettings.smoothing, 0.0f, 0.95f);
            float baseAlpha = 1.0f - smoothFactor;

            if (dt <= 0.0001f) dt = 1.0f / TARGET_SMOOTHING_FPS;

            float targetDt = 1.0f / TARGET_SMOOTHING_FPS;
            float adjustedAlpha = 1.0f - std::pow(1.0f - baseAlpha, dt / targetDt);
            const float brushSize = std::max(
                1.0f,
                m_brushSettings.size.compute(
                    getInputValue(m_brushSettings.size.source, point.pressure, 0.0f, glm::length(point.tilt))));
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
        if (m_brushSettings.precision.maxPressureDelta < 1.0f && !m_strokeState.currentStroke.empty()) {
            float lastPressure = m_strokeState.currentStroke.back().pressure;
            float delta = p.pressure - lastPressure;
            float maxDelta = m_brushSettings.precision.maxPressureDelta;
            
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

    void Canvas::update()
    {
        if (!m_isDrawing || m_strokeState.currentStroke.empty() || !isValid()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] Canvas::update skipped drawing=%d stroke_points=%zu valid=%d",
                    m_isDrawing ? 1 : 0,
                    m_strokeState.currentStroke.size(),
                    isValid() ? 1 : 0);
            }
            return;
        }

        m_strokeState.runtimeResources = &m_brushRuntimeResources;
        m_strokeState.scratchStoresColor = m_paintTargets.scratch_stores_color;
        m_strokeState.usesSweptSoftMask = usesSweptSoftMask();

        // Reserve memory to prevent stuttering from reallocations
        // Packed coverage or color/smudge stamp words, typical stroke = 200 stamps.
        constexpr size_t TYPICAL_STROKE_STAMPS = 200;
        const std::size_t reserveWordsPerStamp = m_strokeState.usesSweptSoftMask
            ? PACKED_SOFT_SEGMENT_SIZE
            : (m_paintTargets.scratch_stores_color ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
        if (m_instanceData.capacity() < TYPICAL_STROKE_STAMPS * reserveWordsPerStamp) {
            m_instanceData.reserve(TYPICAL_STROKE_STAMPS * reserveWordsPerStamp);
        }

        if (m_strokeState.lastDrawnIndex >= m_strokeState.currentStroke.size()) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] Canvas::update skipped no-new-points last_drawn=%zu stroke_points=%zu",
                    m_strokeState.lastDrawnIndex,
                    m_strokeState.currentStroke.size());
            }
            return;
        }

        m_instanceData.clear();

        // === Airbrush Mode: Emit extra stamps when stationary ===
        if ((m_brushSettings.airbrush.enabled || m_brushSettings.dabsPerSecond > 0.0f) &&
            m_strokeState.currentStroke.size() > 0) {
            emit_timed_dab_if_due(
                m_brushSettings,
                m_strokeState,
                m_strokeState.lastStrokePoint.timestamp,
                m_instanceData);
        }

        // First point stamp handling
        if (m_strokeState.lastDrawnIndex == 0 && !m_strokeState.currentStroke.empty()) {
            if (m_strokeState.firstStampDeferred) {
                // Wait for 3+ points to get accurate direction using Catmull-Rom tangent
                // This matches how subsequent stamps calculate their direction
                if (m_strokeState.currentStroke.size() >= 3) {
                    // Use Catmull-Rom tangent at t=0 for consistency with rest of stroke
                    const auto& p0 = m_strokeState.currentStroke[0];
                    const auto& p2 = m_strokeState.currentStroke[1];
                    glm::vec2 tangent = 0.5f * (p2.position - p0.position);
                    
                    // If tangent is too small, use direction to next point as fallback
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
                            m_brushSettings,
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
                    // Fallback for 2 points: check if we have enough distance
                    glm::vec2 direction = m_strokeState.currentStroke[1].position - m_strokeState.currentStroke[0].position;
                    float dist = glm::length(direction);
                    // Require more distance for accuracy when we only have 2 points
                    if (dist > 5.0f) {
                        float strokeAngle = std::atan2(direction.y, direction.x);
                        
                        float currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));

                        emit_brush_stamp(
                            m_brushSettings,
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
                        m_brushSettings,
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
                // Not deferred - render immediately (non-StrokeDirection modes)
                const auto& p = m_strokeState.currentStroke[0];
                float currentSpeed = 0.0f;
                if (m_strokeState.currentStroke.size() > 1) {
                    currentSpeed = normalizeSpeed(calculateSpeed(m_strokeState.currentStroke[0], m_strokeState.currentStroke[1]));
                }
                emit_brush_stamp(
                    m_brushSettings,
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
        size_t startIndex = (m_strokeState.lastDrawnIndex == 0) ? 0 : m_strokeState.lastDrawnIndex - 1;

        size_t limit = strokeSize - 1;
        if (m_isDrawing && !m_strokeState.finishingStroke && strokeSize > 2) {
            limit = strokeSize - 2;
        }

        bool skipSegments = false;
        if (limit <= startIndex) {
            const bool hasPendingStampData =
                !m_instanceData.empty() ||
                (m_strokeState.needsFadeOut &&
                 m_strokeState.lastRenderedStamp < m_strokeState.strokeStamps.size());
            if (!hasPendingStampData) {
                if (render_debug_enabled()) {
                    ENGINE_LOG(
                        "[render.debug] Canvas::update skipped no-pending-stamps start=%zu limit=%zu stroke_points=%zu first_deferred=%d finishing=%d",
                        startIndex,
                        limit,
                        m_strokeState.currentStroke.size(),
                        m_strokeState.firstStampDeferred ? 1 : 0,
                        m_strokeState.finishingStroke ? 1 : 0);
                }
                return;
            }
            skipSegments = true;
        }

        if (!skipSegments) {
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
                m_brushSettings,
                m_strokeState,
                p0,
                p1,
                p2,
                p3,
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
                    append_packed_stamp(m_instanceData,
                        s.position, s.size,
                        s.rotation, s.maskRotation,
                        s.opacity, s.flow,
                        s.aspect, s.maskScale,
                        s.layerIndex, s.maskLayerIndex,
                        s.flipH, s.flipV,
                        s.paintColor,
                        s.mixAmount, s.darkenAmount,
                        s.smudgePickup, s.smudgeLength,
                        s.smudgeRadius, s.smudgeColorBlend,
                        s.strokeDirection,
                        s.previousDabOffset,
                        s.smudgeTransparency, s.smudgeBucket,
                        s.seed);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        s.position, s.size,
                        s.rotation, s.maskRotation,
                        s.opacity, s.flow,
                        s.aspect, s.maskScale,
                        s.layerIndex, s.maskLayerIndex,
                        s.flipH, s.flipV,
                        s.seed);
                }
            }
            m_strokeState.lastRenderedStamp = m_strokeState.strokeStamps.size();
        }

        const bool sweptSoftMask = m_strokeState.usesSweptSoftMask;
        const std::size_t wordsPerStamp = sweptSoftMask
            ? PACKED_SOFT_SEGMENT_SIZE
            : (m_paintTargets.scratch_stores_color ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
        int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Canvas::update stamps instances=%d words=%zu words_per_stamp=%zu stroke_points=%zu "
                "last_drawn=%zu start=%zu limit=%zu dirty=(%.1f,%.1f)-(%.1f,%.1f) scratch_color=%d swept=%d brush='%s'",
                totalInstances,
                m_instanceData.size(),
                wordsPerStamp,
                m_strokeState.currentStroke.size(),
                m_strokeState.lastDrawnIndex,
                startIndex,
                limit,
                m_strokeState.dirtyMin.x,
                m_strokeState.dirtyMin.y,
                m_strokeState.dirtyMax.x,
                m_strokeState.dirtyMax.y,
                m_paintTargets.scratch_stores_color ? 1 : 0,
                sweptSoftMask ? 1 : 0,
                m_brushSettings.name.c_str());
        }

        if (totalInstances > 0) {
            m_paintTargets.scratch->bind();

            // Use incremental dirty rect (calculated in emitStamp) instead of post-render loop
            int scX = std::max(0, static_cast<int>(std::floor(m_strokeState.dirtyMin.x)));
            int scY = std::max(0, static_cast<int>(std::floor(m_strokeState.dirtyMin.y)));
            int scW = std::min(m_width - scX, static_cast<int>(std::ceil(m_strokeState.dirtyMax.x - m_strokeState.dirtyMin.x)));
            int scH = std::min(m_height - scY, static_cast<int>(std::ceil(m_strokeState.dirtyMax.y - m_strokeState.dirtyMin.y)));

            if (samplesCanvasColor()) {
                const bool liveCanvasSamplingBrush =
                    m_brushSettings.type == BrushType::Smudge ||
                    m_brushSettings.type == BrushType::Blur;
                for (int i = 0; i < totalInstances; ++i) {
                    const uint32_t* stampData =
                        m_instanceData.data() + static_cast<std::size_t>(i) * wordsPerStamp;
                    float stampX = 0.0f;
                    float stampY = 0.0f;
                    float stampSize = 0.0f;
                    std::memcpy(&stampX, stampData, sizeof(float));
                    std::memcpy(&stampY, stampData + 1, sizeof(float));
                    std::memcpy(&stampSize, stampData + 2, sizeof(float));

                    const float stampRadius = stampSize * 0.5f + 10.0f;
                    const int stampScX = std::max(0, static_cast<int>(std::floor(stampX - stampRadius)));
                    const int stampScY = std::max(0, static_cast<int>(std::floor(stampY - stampRadius)));
                    const int stampScMaxX = std::min(m_width, static_cast<int>(std::ceil(stampX + stampRadius)));
                    const int stampScMaxY = std::min(m_height, static_cast<int>(std::ceil(stampY + stampRadius)));
                    const int stampScW = stampScMaxX - stampScX;
                    const int stampScH = stampScMaxY - stampScY;
                    if (stampScW <= 0 || stampScH <= 0) {
                        continue;
                    }

                    m_rasterPaintPass.clearScratchRect(stampScX, stampScY, stampScW, stampScH);
                    if (m_brushSettings.type == BrushType::Smudge &&
                        m_brushSettings.smudge.mode == SmudgeMode::MyPaintClassic) {
                        m_rasterPaintPass.updateMyPaintSmudgeBucket(stampData, m_brushSettings);
                        m_paintTargets.scratch->bind();
                    }
                    updateUBO();
                    m_rasterPaintPass.renderBrushInstances(
                        stampData,
                        wordsPerStamp,
                        1,
                        m_projection,
                        m_brushSettings);
                    if (liveCanvasSamplingBrush) {
                        m_rasterPaintPass.compositeScratchOverLive(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH,
                            m_brushSettings);
                    } else {
                        m_rasterPaintPass.compositeToCanvas(
                            stampScX,
                            stampScY,
                            stampScW,
                            stampScH,
                            m_brushSettings);
                    }
                }
            } else {
                if (sweptSoftMask) {
                    updateUBO();
                    m_rasterPaintPass.renderSoftMaskSegments(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        m_brushSettings);
                } else {
                    updateUBO();
                    m_rasterPaintPass.renderBrushInstances(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        m_brushSettings);
                }
                m_rasterPaintPass.compositeToCanvas(scX, scY, scW, scH, m_brushSettings);
            }

            Framebuffer::bindDefault();
            render_debug_log_gl_errors("Canvas::update paint/composite");
        }

        m_strokeState.lastDrawnIndex = limit + 1;
    }

    void Canvas::endStroke()
    {
        if (!m_isDrawing) return;

        m_strokeState.finishingStroke = true;
        update(); // Process any remaining points
        m_strokeState.finishingStroke = false;

        // Apply retroactive end fade if Force Fade Out is enabled
        bool needsSizeFade = m_brushSettings.sizeFade.forceFadeOut && 
                              std::abs(m_brushSettings.sizeFade.end - 1.0f) > 0.001f;
        bool needsOpacityFade = m_brushSettings.opacityFade.forceFadeOut && 
                                 std::abs(m_brushSettings.opacityFade.end - 1.0f) > 0.001f;

        if (m_strokeState.needsFadeOut &&
            (needsSizeFade || needsOpacityFade) &&
            !m_strokeState.strokeStamps.empty()) {
            float totalDistance = m_strokeState.strokeTotalDistance;

            m_paintTargets.scratch->clear(0, 0, 0, 0);
            m_paintTargets.scratch->bind();

            // Rebuild packed instance data with end fade applied
            m_instanceData.clear();
            const bool sweptSoftMask = usesSweptSoftMask();
            const std::size_t reserveWordsPerStamp = sweptSoftMask
                ? PACKED_SOFT_SEGMENT_SIZE
                : (m_paintTargets.scratch_stores_color ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
            m_instanceData.reserve(m_strokeState.strokeStamps.size() * reserveWordsPerStamp);

            // Use base brush size for proportional fade zone calculation
            float brushBaseSize = m_brushSettings.size.baseValue;
            bool hasPreviousSoftSegment = false;
            glm::vec2 previousSoftPos(0.0f);
            float previousSoftSize = 1.0f;
            float previousSoftOpacity = 1.0f;
            float previousSoftFlow = 1.0f;
            
            for (const auto& stamp : m_strokeState.strokeStamps) {
                // Compute end fade multipliers
                float sizeFadeMult = needsSizeFade 
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, m_brushSettings.sizeFade, brushBaseSize) 
                    : 1.0f;
                float opacityFadeMult = needsOpacityFade 
                    ? compute_end_fade_multiplier(stamp.distance, totalDistance, m_brushSettings.opacityFade, brushBaseSize) 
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
                    append_packed_stamp(m_instanceData,
                        stamp.position, fadedSize,
                        stamp.rotation, stamp.maskRotation,
                        fadedOpacity, stamp.flow,
                        stamp.aspect, stamp.maskScale,
                        stamp.layerIndex, stamp.maskLayerIndex,
                        stamp.flipH, stamp.flipV,
                        stamp.paintColor,
                        stamp.mixAmount, stamp.darkenAmount,
                        stamp.smudgePickup, stamp.smudgeLength,
                        stamp.smudgeRadius, stamp.smudgeColorBlend,
                        stamp.strokeDirection,
                        stamp.previousDabOffset,
                        stamp.smudgeTransparency, stamp.smudgeBucket,
                        stamp.seed);
                } else {
                    append_packed_coverage_stamp(m_instanceData,
                        stamp.position, fadedSize,
                        stamp.rotation, stamp.maskRotation,
                        fadedOpacity, stamp.flow,
                        stamp.aspect, stamp.maskScale,
                        stamp.layerIndex, stamp.maskLayerIndex,
                        stamp.flipH, stamp.flipV,
                        stamp.seed);
                }
            }

            const std::size_t wordsPerStamp = sweptSoftMask
                ? PACKED_SOFT_SEGMENT_SIZE
                : (m_paintTargets.scratch_stores_color ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
            int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

            if (totalInstances > 0) {
                // Ensure proper state for re-rendering from scratch
                setupBrushBlendState();
                glDisable(GL_SCISSOR_TEST);

                if (sweptSoftMask) {
                    updateUBO();
                    m_rasterPaintPass.renderSoftMaskSegments(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        m_brushSettings);
                } else {
                    updateUBO();
                    m_rasterPaintPass.renderBrushInstances(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection,
                        m_brushSettings);
                }

                // Full canvas composite (no scissor)
                m_rasterPaintPass.compositeToCanvas(0, 0, 0, 0, m_brushSettings);
            }
        }

        m_isDrawing = false;

        m_paintTargets.swapCanvasPingPong();

        resetStroke();

        Framebuffer::bindDefault();

#ifdef PLATFORM_ANDROID
        // Proactive backup: On Android, context loss can happen at any time
        // (not just when going to background). Keep a fresh backup after each stroke
        // so we can restore if context is lost unexpectedly.
        backup();
#endif
    }

    void Canvas::onResourcesRecreated()
    {
        ENGINE_LOG("Canvas::onResourcesRecreated - Restoring canvas state after context loss...");

        if (!m_paintTargets.recreate(m_width, m_height)) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Failed to recreate raster paint targets");
            return;
        }
        if (!m_brushPrograms.recreate()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Failed to recreate brush program set");
            return;
        }
        createMesh();
        createBrushUBO();
        if (!loadNoiseMap()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Failed to reload noise map");
            return;
        }
        if (!reloadBrushRuntimeResources()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Failed to reload brush runtime resources");
            return;
        }
        if (!initializeRasterPaintPassResources()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Failed to rewire raster paint pass resources");
            return;
        }

        updateUBO();
        m_brushDrawCache.invalidate();
        m_rasterPaintPass.resetDrawCache();

        // Restore canvas content from backup
        if (m_backupValid && !m_backupPixels.empty()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Restoring content from backup (%zu floats)...", m_backupPixels.size());
            
            if (m_paintTargets.clean_source && m_paintTargets.clean_source->getColorTexture()) {
                m_paintTargets.clean_source->getColorTexture()->update(m_backupPixels.data(), 0, 0, m_width, m_height);
            }
            
            glFinish();
            
            GLenum error = glGetError();
            if (error != GL_NO_ERROR) {
                ENGINE_LOG("Canvas::onResourcesRecreated - WARNING: Error during content restore: 0x%x", error);
                clear(1.0f, 1.0f, 1.0f, 1.0f);
            } else {
                ENGINE_LOG("Canvas::onResourcesRecreated - Content restored successfully");
            }
        } else {
            if (!m_backupPixels.empty()) {
                ENGINE_LOG("Canvas::onResourcesRecreated - Backup exists but marked invalid, clearing canvas");
            } else {
                ENGINE_LOG("Canvas::onResourcesRecreated - No backup available, clearing canvas");
            }
            clear(1.0f, 1.0f, 1.0f, 1.0f);
        }

        // Reset GL State for brush rendering
        setupBrushBlendState();

        ENGINE_LOG("Canvas restoration complete");
    }

    void Canvas::releaseGpuResourcesForContextLoss()
    {
        m_rasterPaintPass.shutdown();
        m_paintTargets.shutdown();
        m_brushPrograms.shutdown();
        m_quadMesh.reset();
        m_colorQuadMesh.reset();
        m_softMaskSegmentMesh.reset();
        m_brushSettingsUBO.reset();
        m_noiseMap.reset();
        clear_main_brush_runtime_resources(m_brushRuntimeResources);
        clear_mask_brush_runtime_resources(m_brushRuntimeResources);
        m_brushDrawCache.invalidate();
    }

    bool Canvas::saveToFile(const std::string& filename)
    {
        if (filename.empty()) {
            return false;
        }
        ImageRgba8 image;
        image.width = m_width;
        image.height = m_height;
        if (!exportSrgbRgba8(&image.pixels)) {
            ENGINE_LOG("Canvas::saveToFile - Failed to export RGBA8 pixels");
            return false;
        }
        if (!write_png_rgba8(filename.c_str(), image)) {
            ENGINE_LOG("Failed to write image to %s", filename.c_str());
            return false;
        }

        ENGINE_LOG("Saved canvas to %s", filename.c_str());
        return true;
    }

    bool Canvas::loadFromFile(const std::string& filename)
    {
        ImageRgba8 image;
        if (!read_png_rgba8(filename.c_str(), &image)) {
            ENGINE_LOG("Failed to load image from %s", filename.c_str());
            return false;
        }
        if (!importSrgbRgba8(
                image.pixels.data(),
                image.width,
                image.height,
                /*pixels_top_to_bottom=*/true)) {
            ENGINE_LOG("Failed to upload image to canvas from %s", filename.c_str());
            return false;
        }
        ENGINE_LOG("Loaded canvas from %s", filename.c_str());
        return true;
    }

    bool Canvas::exportSrgbRgba8(std::vector<std::uint8_t>* out_pixels) const
    {
        if (!out_pixels) {
            return false;
        }
        out_pixels->clear();
        if (!isValid()) {
            return false;
        }
        if (m_width <= 0 || m_height <= 0) {
            return false;
        }

        std::vector<float> linear_pixels =
            readLinearCanvasPixels(m_paintTargets.clean_source, m_width, m_height);
        if (linear_pixels.empty()) {
            return false;
        }

        *out_pixels = linearFloatsToSrgbBytes(linear_pixels.data(), m_width, m_height);
        if (out_pixels->empty()) {
            return false;
        }
        flip_rows_rgba8(out_pixels, m_width, m_height);
        return true;
    }

    bool Canvas::importSrgbRgba8(
        const std::uint8_t* pixels,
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
        const std::size_t total_size = width_size * height_size * 4u;
        std::vector<std::uint8_t> pixel_copy(total_size);
        std::memcpy(pixel_copy.data(), pixels, total_size);
        if (pixels_top_to_bottom) {
            flip_rows_rgba8(&pixel_copy, width, height);
        }

        if (!initialize(width, height)) {
            return false;
        }
        std::vector<float> linear_pixels =
            srgbBytesToLinearFloats(pixel_copy.data(), width, height);
        m_paintTargets.clean_source->getColorTexture()->update(
            linear_pixels.data(),
            0,
            0,
            width,
            height);
        return true;
    }

    bool Canvas::saveBrushPreset(const std::string& filename)
    {
        std::string brushDir = Utilities::getPrefDir("brushes/");
        if (brushDir.empty()) return false;

        std::string finalPath = brushDir + filename + BRUSH_FILE_EXT;
        
        // Check if file already exists
        if (fs::exists(finalPath)) return false;

        // Serialize to compact binary format
        std::vector<uint8_t> data = BrushPreset::serialize(m_brushSettings);
        if (data.empty()) {
            ENGINE_LOG("Failed to serialize brush preset: %s", filename.c_str());
            return false;
        }

        // Write binary data to file
        std::ofstream outFile(finalPath, std::ios::binary);
        if (!outFile.is_open()) {
            ENGINE_LOG("Failed to create brush preset file: %s", finalPath.c_str());
            return false;
        }
        outFile.write(reinterpret_cast<const char*>(data.data()),
                      static_cast<std::streamsize>(data.size()));
        bool writeOk = outFile.good();
        outFile.close();

        if (!writeOk) {
            ENGINE_LOG("Failed to write brush preset: %s", filename.c_str());
            fs::remove(finalPath);
            return false;
        }

        ENGINE_LOG("Saved brush preset: %s (%zu bytes)", filename.c_str(), data.size());
        return true;
    }

    bool Canvas::loadBrushPreset(const std::string& filename)
    {
        std::string brushDir = Utilities::getPrefDir("brushes/");
        if (brushDir.empty()) return false;

        std::string finalPath = brushDir + filename + BRUSH_FILE_EXT;

        // Read binary file
        std::vector<uint8_t> data;
        if (!Utilities::LoadFile(finalPath.c_str(), data)) {
            ENGINE_LOG("Failed to read brush preset: %s", finalPath.c_str());
            return false;
        }

        // Deserialize from compact binary format
        auto brush = BrushPreset::deserialize(data);
        if (!brush) {
            ENGINE_LOG("Failed to deserialize brush preset: %s", filename.c_str());
            return false;
        }

        BrushSettings nextSettings = *brush;
        nextSettings.color = m_brushSettings.color;
        applyBrushSettings(nextSettings);
        ENGINE_LOG("Loaded brush preset: %s (%zu bytes)", m_brushSettings.name.c_str(), data.size());
        return true;
    }

    int Canvas::loadBrushPreset(const char* data, size_t size)
    {
        // Deserialize from compact binary format
        auto brush = BrushPreset::deserialize(std::vector<uint8_t>(data, data + size));
        if (!brush) {
            ENGINE_LOG("Failed to deserialize brush preset");
            return 1;
        }

        BrushSettings nextSettings = *brush;
        nextSettings.color = m_brushSettings.color;
        applyBrushSettings(nextSettings);
        ENGINE_LOG("Loaded brush preset: %s (%zu bytes)", m_brushSettings.name.c_str(), size);
        return 0;
    }

    int Canvas::applyBrushSettings(const BrushSettings& settings)
    {
        const std::string previousBrushTipUri = m_brushSettings.brushTipURI;
        const std::string previousMaskUri = m_brushSettings.maskURI;
        const BrushRuntimeResources previousRuntime = m_brushRuntimeResources;

        m_brushSettings = settings;

        if (m_brushSettings.brushTipURI.empty()) {
            clear_main_brush_runtime_resources(m_brushRuntimeResources);
        } else if (m_brushSettings.brushTipURI == previousBrushTipUri &&
                   (previousRuntime.brushTexture || previousRuntime.brushTextureArray)) {
            m_brushRuntimeResources.brushTexture = previousRuntime.brushTexture;
            m_brushRuntimeResources.brushTextureArray = previousRuntime.brushTextureArray;
            m_brushRuntimeResources.layerSelection = previousRuntime.layerSelection;
            m_brushRuntimeResources.stampCounter = previousRuntime.stampCounter;
            m_brushRuntimeResources.gihDimensions = previousRuntime.gihDimensions;
            m_brushRuntimeResources.dimensionCounters = previousRuntime.dimensionCounters;
            m_brushRuntimeResources.textureLayout = previousRuntime.textureLayout;
        } else if (!load_main_brush_runtime_resources(m_brushSettings, m_brushRuntimeResources)) {
            m_brushRuntimeResources.brushTexture = previousRuntime.brushTexture;
            m_brushRuntimeResources.brushTextureArray = previousRuntime.brushTextureArray;
            m_brushRuntimeResources.layerSelection = previousRuntime.layerSelection;
            m_brushRuntimeResources.stampCounter = previousRuntime.stampCounter;
            m_brushRuntimeResources.gihDimensions = previousRuntime.gihDimensions;
            m_brushRuntimeResources.dimensionCounters = previousRuntime.dimensionCounters;
            m_brushRuntimeResources.textureLayout = previousRuntime.textureLayout;
        }

        if (m_brushSettings.maskURI.empty()) {
            clear_mask_brush_runtime_resources(m_brushRuntimeResources);
        } else if (m_brushSettings.maskURI == previousMaskUri &&
                   (previousRuntime.maskTexture || previousRuntime.maskTextureArray)) {
            m_brushRuntimeResources.maskTexture = previousRuntime.maskTexture;
            m_brushRuntimeResources.maskTextureArray = previousRuntime.maskTextureArray;
            m_brushRuntimeResources.maskLayerSelection =
                m_brushSettings.maskingBrush.maskLayerSelection;
        } else if (!load_mask_brush_runtime_resources(m_brushSettings, m_brushRuntimeResources)) {
            m_brushRuntimeResources.maskTexture = previousRuntime.maskTexture;
            m_brushRuntimeResources.maskTextureArray = previousRuntime.maskTextureArray;
            m_brushRuntimeResources.maskLayerSelection =
                previousRuntime.maskLayerSelection;
        } else {
            m_brushRuntimeResources.maskLayerSelection =
                m_brushSettings.maskingBrush.maskLayerSelection;
        }

        updateUBO();
        return 0;
    }

    void Canvas::createDefaultBrushes() {

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Ink";
        m_brushSettings.size = ParameterSettings(15.0f, InputSource::Speed);
        m_brushSettings.size.minFactor = 0.2f;      // Never go below 20% size
        m_brushSettings.size.curve = ParameterCurve::power(0.8f);     // Slightly faster response
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.9f;
        m_brushSettings.spacing.baseValue = 0.01f;             // Smoother strokes
		m_brushSettings.sizeFade = FadeSettings(0.15f, 0.15f, 3.0f, true); // Size fade over 3x brush size
        saveBrushPreset("Ink");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Hard Round";
        m_brushSettings.size = ParameterSettings(15.0f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.spacing.baseValue = 0.01f;             // Smoother strokes
        saveBrushPreset("HardRound");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Soft Round";
        m_brushSettings.size = ParameterSettings(15.0f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.f;
        m_brushSettings.spacing.baseValue = 0.01f;             // Smoother strokes
        m_brushSettings.accumulationMode = AccumulationMode::SweptSoftMask;
        saveBrushPreset("SoftRound");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Stipple Ink";
        m_brushSettings.size = ParameterSettings(32.0f, InputSource::Constant);
        m_brushSettings.size.minFactor = 0.25f;
        m_brushSettings.size.curve = ParameterCurve::power(0.8f);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.9f;             // Sharp edges
        m_brushSettings.ratio.baseValue = 0.3f;            // Elliptical stamps (key for dashes!)
        m_brushSettings.rotationMode = RotationMode::StrokeDirection; // Orient along stroke
        m_brushSettings.spacing.baseValue = 2.0f;              // Gaps between dashes
        // Note: size jitter removed - use Random input source if needed
        saveBrushPreset("StippleInk");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Airbrush";
        m_brushSettings.type = BrushType::Texture;
        m_brushSettings.size = ParameterSettings(80.0f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(0.9f, InputSource::Pressure);
        m_brushSettings.flow = ParameterSettings(0.8f, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.0f;
        m_brushSettings.spacing.baseValue = 0.15f;
        m_brushSettings.accumulationMode = AccumulationMode::SmoothAdditive;
        saveBrushPreset("Airbrush");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Pencil";
        m_brushSettings.type = BrushType::Texture;
        // Use URI for texture loading
        m_brushSettings.brushTipURI = "assets://brush_resources/graphite_grain.abtt";
        load_main_brush_runtime_resources(m_brushSettings, m_brushRuntimeResources);
        
        // Size settings: pressure-based, linear curve
        m_brushSettings.size = ParameterSettings(60.0f, InputSource::Pressure);
        m_brushSettings.size.minFactor = 0.0f;            // Full pressure range
        m_brushSettings.size.curve = ParameterCurve::linear();
        
        // Opacity settings: custom S-curve from reference
        // Reference points: (0,0) (0.167,0.054) (0.568,0.764) (1,1)
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        m_brushSettings.opacity.minFactor = 0.0f;
        m_brushSettings.opacity.curve.clear();
        m_brushSettings.opacity.curve.addPoint(0.0f, 0.0f);
        m_brushSettings.opacity.curve.addPoint(0.167f, 0.054f);
        m_brushSettings.opacity.curve.addPoint(0.568f, 0.764f);
        m_brushSettings.opacity.curve.addPoint(1.0f, 1.0f);
        
        // Flow settings: nearly linear curve from reference
        // Reference points: (0,0) (0.477,0.477) (1,1)
        m_brushSettings.flow = ParameterSettings(1.0f, InputSource::Pressure);
        m_brushSettings.flow.minFactor = 0.0f;
        m_brushSettings.flow.curve.clear();
        m_brushSettings.flow.curve.addPoint(0.0f, 0.0f);
        m_brushSettings.flow.curve.addPoint(0.477f, 0.477f);
        m_brushSettings.flow.curve.addPoint(1.0f, 1.0f);
        
        m_brushSettings.hardness.baseValue = 0.75f;                  // Moderate hardness for texture visibility
        m_brushSettings.angle = 1.5708f;                  // 90° base angle (perpendicular to stroke)
        m_brushSettings.rotationMode = RotationMode::StrokeDirection;
        m_brushSettings.spacing.baseValue = 0.2f;                   // 20% spacing like reference
        m_brushSettings.density = 0.78f;
        m_brushSettings.randomness = 0.35f;
        m_brushSettings.accumulationMode = AccumulationMode::Normal;
        saveBrushPreset("Pencil");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Calligraphy";
        m_brushSettings.size = ParameterSettings(40.0f, InputSource::Constant);
        m_brushSettings.ratio.baseValue = 0.2f;
        m_brushSettings.angle = 0.785f;              // 45 degrees for pleasing calligraphy
        m_brushSettings.rotationMode = RotationMode::Fixed;
        m_brushSettings.hardness.baseValue = 0.95f;
        m_brushSettings.spacing.baseValue = 0.05f;
        saveBrushPreset("Calligraphy");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Roller";
        m_brushSettings.type = BrushType::Texture;
        m_brushSettings.brushTipURI = "assets://brush_resources/brush_noise.png";
        load_main_brush_runtime_resources(m_brushSettings, m_brushRuntimeResources);
        m_brushSettings.size = ParameterSettings(50.0f, InputSource::Constant);
        m_brushSettings.ratio.baseValue = 0.3f;            // Slightly elongated
        m_brushSettings.angle = 1.5708f;             // 90 degrees (perpendicular to stroke)
        m_brushSettings.rotationMode = RotationMode::StrokeDirection;
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.flow = ParameterSettings(1.0, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.6f;
        m_brushSettings.spacing.baseValue = 0.01f;             // Tight for solid coverage
        m_brushSettings.accumulationMode = AccumulationMode::SmoothAdditive;
        saveBrushPreset("Roller");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Clouds";
        m_brushSettings.type = BrushType::Texture;
        m_brushSettings.brushTipURI = "assets://brush_resources/brush_noise.png";
        load_main_brush_runtime_resources(m_brushSettings, m_brushRuntimeResources);
        m_brushSettings.size = ParameterSettings(100.0f, InputSource::Pressure);
        m_brushSettings.size.minFactor = 0.5f;
        m_brushSettings.opacity = ParameterSettings(0.9f, InputSource::Pressure);
        m_brushSettings.flow = ParameterSettings(0.25f, InputSource::Constant);
        m_brushSettings.hardness.baseValue = 0.2f;
        m_brushSettings.rotationMode = RotationMode::Random;
        // Scatter settings (replaces legacy positionJitter)
        m_brushSettings.scatter.amount.baseValue = 0.6f;
        m_brushSettings.scatter.axisX = true;
        m_brushSettings.scatter.axisY = true;
        m_brushSettings.spacing.baseValue = 0.12f;                  // Denser
        m_brushSettings.accumulationMode = AccumulationMode::SmoothAdditive;
        saveBrushPreset("Clouds");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Simple Marker";
        m_brushSettings.size = ParameterSettings(36.0f, InputSource::Constant); // ~log(2.9) radius
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        m_brushSettings.opacity.minFactor = 0.0f;
        m_brushSettings.opacity.curve = ParameterCurve::linear();
        m_brushSettings.hardness = ParameterSettings(0.75f, InputSource::Constant);
        m_brushSettings.ratio = ParameterSettings(0.24f, InputSource::Constant);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::DrawingAngle;
        m_brushSettings.rotationSmoothingSeconds = 0.14f;
        m_brushSettings.smoothing = 0.55f;
        m_brushSettings.spacing = ParameterSettings(0.0f, InputSource::Constant);
        m_brushSettings.dabsPerActualRadius = 7.5f;
        m_brushSettings.precision.autoSmoothing = true;
        saveBrushPreset("Simple Marker");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Medium Marker";
        m_brushSettings.type = BrushType::Smudge;
        m_brushSettings.size = ParameterSettings(20.2f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.flow = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.flow.minFactor = 0.0f;
        m_brushSettings.flow.curve.clear();
        m_brushSettings.flow.curve.addPoint(0.0f, 0.0f);
        m_brushSettings.flow.curve.addPoint(0.058642f, 0.604167f);
        m_brushSettings.flow.curve.addPoint(1.0f, 1.0f);
        m_brushSettings.hardness = ParameterSettings(0.52f, InputSource::Constant);
        m_brushSettings.ratio = ParameterSettings(0.4f, InputSource::Speed);
        m_brushSettings.ratio.curve.clear();
        m_brushSettings.ratio.curve.addPoint(0.0f, 1.0f);
        m_brushSettings.ratio.curve.addPoint(0.24f, 0.3125f);
        m_brushSettings.ratio.curve.addPoint(1.0f, 0.22f);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::DrawingAngle;
        m_brushSettings.rotationSmoothingSeconds = 0.16f;
        m_brushSettings.smoothing = 0.5f;
        m_brushSettings.spacing = ParameterSettings(0.01f, InputSource::Constant);
        m_brushSettings.dabsPerBasicRadius = 7.0f;
        m_brushSettings.dabsPerSecond = 0.0f;
        m_brushSettings.smudge.pickup = ParameterSettings(0.3f, InputSource::Constant);
        m_brushSettings.smudge.mode = SmudgeMode::Smear;
        m_brushSettings.smudge.length = ParameterSettings(0.5f, InputSource::Constant);
        m_brushSettings.smudge.radius = ParameterSettings(0.5f, InputSource::Constant);
        m_brushSettings.smudge.colorBlend = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.precision.autoSmoothing = true;
        m_brushSettings.precision.antiAliasing = 0.0f;
        saveBrushPreset("Medium Marker");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Dry Marker";
        m_brushSettings.size = ParameterSettings(35.0f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        m_brushSettings.opacity.minFactor = 0.0f;
        m_brushSettings.opacity.curve.clear();
        m_brushSettings.opacity.curve.addPoint(0.0f, 0.0100503f);
        m_brushSettings.opacity.curve.addPoint(0.38191f, 0.140704f);
        m_brushSettings.opacity.curve.addPoint(1.0f, 1.0f);
        m_brushSettings.flow = ParameterSettings(1.0f, InputSource::Pressure);
        m_brushSettings.flow.minFactor = 0.0f;
        m_brushSettings.flow.curve.clear();
        m_brushSettings.flow.curve.addPoint(0.0f, 0.00502513f);
        m_brushSettings.flow.curve.addPoint(0.550725f, 0.221106f);
        m_brushSettings.flow.curve.addPoint(1.0f, 1.0f);
        m_brushSettings.hardness = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.softness = ParameterSettings(0.0f, InputSource::Constant);
        m_brushSettings.sharpnessThreshold = 4.0f;
        m_brushSettings.dabShape = DabShape::Rect;
        m_brushSettings.hfade = 1.0f;
        m_brushSettings.vfade = 1.0f;
        m_brushSettings.ratio = ParameterSettings(0.5f, InputSource::Constant);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::Ascension;
        m_brushSettings.smoothing = 0.35f;
        m_brushSettings.spacing = ParameterSettings(0.06f, InputSource::Constant);
        m_brushSettings.precision.autoSmoothing = true;
        m_brushSettings.precision.antiAliasing = 0.0f;
        m_brushSettings.density = 0.8f;
        m_brushSettings.randomness = 0.0f;
        saveBrushPreset("Dry Marker");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Smudge";
        m_brushSettings.type = BrushType::Smudge;
        m_brushSettings.size = ParameterSettings(42.0f, InputSource::Pressure);
        m_brushSettings.size.minFactor = 0.3f;
        m_brushSettings.opacity = ParameterSettings(0.85f, InputSource::Pressure);
        m_brushSettings.flow = ParameterSettings(0.95f, InputSource::Constant);
        m_brushSettings.hardness = ParameterSettings(0.35f, InputSource::Constant);
        m_brushSettings.spacing = ParameterSettings(0.025f, InputSource::Constant);
        m_brushSettings.smudge.pickup = ParameterSettings(0.82f, InputSource::Pressure);
        m_brushSettings.smudge.mode = SmudgeMode::Blender;
        m_brushSettings.smudge.length = ParameterSettings(0.45f, InputSource::Pressure);
        m_brushSettings.smudge.radius = ParameterSettings(0.5f, InputSource::Constant);
        m_brushSettings.smudge.colorBlend = ParameterSettings(0.9f, InputSource::Constant);
        m_brushSettings.colorMix.mix = ParameterSettings(0.35f, InputSource::Pressure);
        m_brushSettings.colorMix.darken = ParameterSettings(0.12f, InputSource::Pressure);
        saveBrushPreset("Smudge");

        loadBrushPreset("HardRound");
    }

    void Canvas::backup()
    {
        if (!m_paintTargets.clean_source || !m_paintTargets.clean_source->isValid()) {
            ENGINE_LOG("Canvas::backup - No valid source to backup from");
            return;
        }

        const Texture2D* texture = m_paintTargets.clean_source->getColorTexture();
        if (!texture || !texture->isValid()) {
            ENGINE_LOG("Canvas::backup - No valid canvas texture to read");
            return;
        }

        m_backupPixels = readLinearCanvasPixels(m_paintTargets.clean_source, m_width, m_height);
        if (m_backupPixels.empty()) {
            ENGINE_LOG("Canvas::backup - Texture readback failed, backup may be invalid");
            return;
        }

        m_backupValid = true;
        ENGINE_LOG("Canvas backed up to RAM (%zu floats)", m_backupPixels.size());
    }
} // namespace AnimationAPP
