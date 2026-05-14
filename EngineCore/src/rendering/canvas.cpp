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
#include "rendering/canvas.h"
#include "rendering/renderer.h"
#include "rendering/gl/texture_array.h"
#include "io/animated_brush_tip_loader.h"
#include "utils/utilities.h"
#include "assets/asset_resolver.h"
#include "brush_engine/brush_preset.h"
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
    }

    #pragma region Constructors Destructors
    Canvas::Canvas()
        : m_isDrawing(false)
        , m_width(0)
        , m_height(0)
        , m_filteredPos(0.0f, 0.0f)
    {
    }

    Canvas::Canvas(Canvas&& other) noexcept
        : m_scratch(std::move(other.m_scratch))
        , m_bufferA(std::move(other.m_bufferA))
        , m_bufferB(std::move(other.m_bufferB))
        , m_cleanSource(std::exchange(other.m_cleanSource, nullptr))
        , m_workDest(std::exchange(other.m_workDest, nullptr))
        , m_brushSettingsUBO(std::exchange(other.m_brushSettingsUBO, nullptr))
        , m_noiseMap(std::move(other.m_noiseMap))
        , m_smudgeStateA(std::move(other.m_smudgeStateA))
        , m_smudgeStateB(std::move(other.m_smudgeStateB))
        , m_smudgeStateRead(std::exchange(other.m_smudgeStateRead, nullptr))
        , m_smudgeStateWrite(std::exchange(other.m_smudgeStateWrite, nullptr))
        , m_brushSettings(other.m_brushSettings)
        , m_brushShaders(std::move(other.m_brushShaders))
        , m_compositeShader(std::move(other.m_compositeShader))
        , m_smudgeStateShader(std::move(other.m_smudgeStateShader))
        , m_currentStroke(std::move(other.m_currentStroke))
        , m_backupPixels(std::move(other.m_backupPixels))
        , m_backupValid(std::exchange(other.m_backupValid, false))
        , m_filteredPos(std::exchange(other.m_filteredPos, glm::vec2(0, 0)))
        , m_lastDrawnIndex(std::exchange(other.m_lastDrawnIndex, 0))
        , m_distanceRemainder(std::exchange(other.m_distanceRemainder, 0.0f))
        , m_smoothedSpeed(std::exchange(other.m_smoothedSpeed, 0.0f))
        , m_smoothedStrokeAngle(std::exchange(other.m_smoothedStrokeAngle, 0.0f))
        , m_hasSmoothedStrokeAngle(std::exchange(other.m_hasSmoothedStrokeAngle, false))
        , m_lastRotationSampleTime(std::exchange(other.m_lastRotationSampleTime, 0.0))
        , m_strokeTotalDistance(std::exchange(other.m_strokeTotalDistance, 0.0f))
        , m_strokeStamps(std::move(other.m_strokeStamps))
        , m_scratchStoresColor(std::exchange(other.m_scratchStoresColor, false))
        , m_preStrokeVelocity(std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f)))
        , m_lastHoverPos(std::exchange(other.m_lastHoverPos, glm::vec2(0.0f)))
        , m_lastHoverTime(std::exchange(other.m_lastHoverTime, 0.0))
        , m_hasPreStrokeVelocity(std::exchange(other.m_hasPreStrokeVelocity, false))
        , m_firstStampDeferred(std::exchange(other.m_firstStampDeferred, false))
        , m_deferredFirstPoint(other.m_deferredFirstPoint)
        , m_finishingStroke(std::exchange(other.m_finishingStroke, false))
        , m_nextTimedDabTime(std::exchange(other.m_nextTimedDabTime, 0.0))
        , m_hasMovementSinceTimedDab(std::exchange(other.m_hasMovementSinceTimedDab, false))
        , m_previousSmudgeDabPos(std::exchange(other.m_previousSmudgeDabPos, glm::vec2(0.0f)))
        , m_hasPreviousSmudgeDab(std::exchange(other.m_hasPreviousSmudgeDab, false))
        , m_hasPreviousSoftMaskDab(std::exchange(other.m_hasPreviousSoftMaskDab, false))
        , m_previousSoftMaskPos(std::exchange(other.m_previousSoftMaskPos, glm::vec2(0.0f)))
        , m_previousSoftMaskSize(std::exchange(other.m_previousSoftMaskSize, 1.0f))
        , m_previousSoftMaskOpacity(std::exchange(other.m_previousSoftMaskOpacity, 1.0f))
        , m_previousSoftMaskFlow(std::exchange(other.m_previousSoftMaskFlow, 1.0f))
        , m_lastBrushDrawShader(std::exchange(other.m_lastBrushDrawShader, nullptr))
        , m_cachedBrushWidth(std::exchange(other.m_cachedBrushWidth, -1))
        , m_cachedBrushHeight(std::exchange(other.m_cachedBrushHeight, -1))
        , m_cachedScratchStoresColor(std::exchange(other.m_cachedScratchStoresColor, -1))
        , m_cachedUseTexture(std::exchange(other.m_cachedUseTexture, -1))
        , m_cachedUseTextureArray(std::exchange(other.m_cachedUseTextureArray, -1))
        , m_cachedLayerCount(std::exchange(other.m_cachedLayerCount, -1))
        , m_cachedMaskingEnabled(std::exchange(other.m_cachedMaskingEnabled, -1))
        , m_cachedMaskUseTexture(std::exchange(other.m_cachedMaskUseTexture, -1))
        , m_cachedMaskUseTextureArray(std::exchange(other.m_cachedMaskUseTextureArray, -1))
        , m_cachedMaskLayerCount(std::exchange(other.m_cachedMaskLayerCount, -1))
        , m_cachedMaskCompositeOp(std::exchange(other.m_cachedMaskCompositeOp, -1))
        , m_isDrawing(std::exchange(other.m_isDrawing, false))
        , m_width(std::exchange(other.m_width, 0))
        , m_height(std::exchange(other.m_height, 0))
        , m_projection(other.m_projection)
        , m_quadMesh(std::move(other.m_quadMesh))
        , m_colorQuadMesh(std::move(other.m_colorQuadMesh))
        , m_softMaskSegmentMesh(std::move(other.m_softMaskSegmentMesh))
        , m_screenMesh(std::move(other.m_screenMesh))
        , m_instanceData(std::move(other.m_instanceData))
    {
    }

    Canvas& Canvas::operator=(Canvas&& other) noexcept
    {
        if (this != &other) {
            shutdown();

            m_scratch = std::move(other.m_scratch);
            m_bufferA = std::move(other.m_bufferA);
            m_bufferB = std::move(other.m_bufferB);
            m_cleanSource = std::exchange(other.m_cleanSource, nullptr);
            m_workDest = std::exchange(other.m_workDest, nullptr);
            m_brushSettingsUBO = std::exchange(other.m_brushSettingsUBO, nullptr);
            m_noiseMap = std::move(other.m_noiseMap);
            m_smudgeStateA = std::move(other.m_smudgeStateA);
            m_smudgeStateB = std::move(other.m_smudgeStateB);
            m_smudgeStateRead = std::exchange(other.m_smudgeStateRead, nullptr);
            m_smudgeStateWrite = std::exchange(other.m_smudgeStateWrite, nullptr);
            m_brushSettings = other.m_brushSettings;
            m_brushShaders = std::move(other.m_brushShaders);
            m_compositeShader = std::move(other.m_compositeShader);
            m_smudgeStateShader = std::move(other.m_smudgeStateShader);
            m_currentStroke = std::move(other.m_currentStroke);
            m_backupPixels = std::move(other.m_backupPixels);
            m_backupValid = std::exchange(other.m_backupValid, false);
            m_filteredPos = std::exchange(other.m_filteredPos, glm::vec2(0, 0));
            m_lastDrawnIndex = std::exchange(other.m_lastDrawnIndex, 0);
            m_distanceRemainder = std::exchange(other.m_distanceRemainder, 0.0f);
            m_smoothedSpeed = std::exchange(other.m_smoothedSpeed, 0.0f);
            m_smoothedStrokeAngle = std::exchange(other.m_smoothedStrokeAngle, 0.0f);
            m_hasSmoothedStrokeAngle = std::exchange(other.m_hasSmoothedStrokeAngle, false);
            m_lastRotationSampleTime = std::exchange(other.m_lastRotationSampleTime, 0.0);
            m_strokeTotalDistance = std::exchange(other.m_strokeTotalDistance, 0.0f);
            m_strokeStamps = std::move(other.m_strokeStamps);
            m_scratchStoresColor = std::exchange(other.m_scratchStoresColor, false);
            m_preStrokeVelocity = std::exchange(other.m_preStrokeVelocity, glm::vec2(0.0f));
            m_lastHoverPos = std::exchange(other.m_lastHoverPos, glm::vec2(0.0f));
            m_lastHoverTime = std::exchange(other.m_lastHoverTime, 0.0);
            m_hasPreStrokeVelocity = std::exchange(other.m_hasPreStrokeVelocity, false);
            m_firstStampDeferred = std::exchange(other.m_firstStampDeferred, false);
            m_deferredFirstPoint = other.m_deferredFirstPoint;
            m_finishingStroke = std::exchange(other.m_finishingStroke, false);
            m_nextTimedDabTime = std::exchange(other.m_nextTimedDabTime, 0.0);
            m_hasMovementSinceTimedDab = std::exchange(other.m_hasMovementSinceTimedDab, false);
            m_previousSmudgeDabPos = std::exchange(other.m_previousSmudgeDabPos, glm::vec2(0.0f));
            m_hasPreviousSmudgeDab = std::exchange(other.m_hasPreviousSmudgeDab, false);
            m_hasPreviousSoftMaskDab = std::exchange(other.m_hasPreviousSoftMaskDab, false);
            m_previousSoftMaskPos = std::exchange(other.m_previousSoftMaskPos, glm::vec2(0.0f));
            m_previousSoftMaskSize = std::exchange(other.m_previousSoftMaskSize, 1.0f);
            m_previousSoftMaskOpacity = std::exchange(other.m_previousSoftMaskOpacity, 1.0f);
            m_previousSoftMaskFlow = std::exchange(other.m_previousSoftMaskFlow, 1.0f);
            m_lastBrushDrawShader = std::exchange(other.m_lastBrushDrawShader, nullptr);
            m_cachedBrushWidth = std::exchange(other.m_cachedBrushWidth, -1);
            m_cachedBrushHeight = std::exchange(other.m_cachedBrushHeight, -1);
            m_cachedScratchStoresColor = std::exchange(other.m_cachedScratchStoresColor, -1);
            m_cachedUseTexture = std::exchange(other.m_cachedUseTexture, -1);
            m_cachedUseTextureArray = std::exchange(other.m_cachedUseTextureArray, -1);
            m_cachedLayerCount = std::exchange(other.m_cachedLayerCount, -1);
            m_cachedMaskingEnabled = std::exchange(other.m_cachedMaskingEnabled, -1);
            m_cachedMaskUseTexture = std::exchange(other.m_cachedMaskUseTexture, -1);
            m_cachedMaskUseTextureArray = std::exchange(other.m_cachedMaskUseTextureArray, -1);
            m_cachedMaskLayerCount = std::exchange(other.m_cachedMaskLayerCount, -1);
            m_cachedMaskCompositeOp = std::exchange(other.m_cachedMaskCompositeOp, -1);
            m_isDrawing = std::exchange(other.m_isDrawing, false);
            m_width = std::exchange(other.m_width, 0);
            m_height = std::exchange(other.m_height, 0);
            m_projection = other.m_projection;
            m_quadMesh = std::move(other.m_quadMesh);
            m_colorQuadMesh = std::move(other.m_colorQuadMesh);
            m_softMaskSegmentMesh = std::move(other.m_softMaskSegmentMesh);
            m_screenMesh = std::move(other.m_screenMesh);
            m_instanceData = std::move(other.m_instanceData);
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

        // Create framebuffers as shared_ptr and register with GLResourceManager
        m_scratch = std::make_shared<Framebuffer>();
        m_scratchStoresColor = false;
        if (!m_scratch->create("ScratchFBO", width, height, false, GL_R16F, GL_RED, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::initialize - Failed to create scratch framebuffer");
            return false;
        }

        m_bufferA = std::make_shared<Framebuffer>();
        if (!m_bufferA->create("Ping", width, height, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::initialize - Failed to create ping framebuffer");
            return false;
        }

        m_bufferB = std::make_shared<Framebuffer>();
        if (!m_bufferB->create("Pong", width, height, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::initialize - Failed to create pong framebuffer");
            return false;
        }

        if (!initializeShaders()) {
            ENGINE_LOG("Canvas::initialize - Failed to initialize shaders");
            return false;
        }

        // Set up GL state for brush rendering
        setupBrushBlendState();

        // Create instanced rendering resources
        createMesh();
        createBrushUBO();
        bindShaderUBOs();

        // Initialize ping-pong buffer pointers
        m_cleanSource = m_bufferA.get();
        m_workDest = m_bufferB.get();

        clear(1.0f, 1.0f, 1.0f, 1.0f);

        checkGLError("Canvas::initialize - After resource creation");

        // Load noise map texture
        std::vector<std::uint8_t> out;
        if (Utilities::LoadFile("assets/textures/noise.png", out))
        {
            m_noiseMap = std::make_shared<Texture2D>();

            int w, h, channels;
            std::uint8_t* data = stbi_load_from_memory(out.data(), out.size(), &w, &h, &channels, 3);

            if (m_noiseMap->create("NoiseMap", w, h, data, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, true))
            {
                m_noiseMap->setParameters(GL_NEAREST, GL_NEAREST, GL_REPEAT, GL_REPEAT);
                stbi_image_free(data);
                
                ENGINE_LOG("Canvas initialized: %dx%d (Instanced Rendering Enabled)", width, height);

                createDefaultBrushes();

                return true;
            }
            stbi_image_free(data);
        }

        ENGINE_LOG("Canvas initialization FAILED: could not load \"assets/textures/noise.png\"");
        return false;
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

        Framebuffer* oldDisplay = m_isDrawing ? m_workDest : m_cleanSource;
        const int oldWidth = m_width;
        const int oldHeight = m_height;

        auto newScratch = std::make_shared<Framebuffer>();
        if (!newScratch->create("ScratchFBO", width, height, false, GL_R16F, GL_RED, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::resize - Failed to create scratch framebuffer");
            return false;
        }

        auto newBufferA = std::make_shared<Framebuffer>();
        if (!newBufferA->create("Ping", width, height, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::resize - Failed to create ping framebuffer");
            return false;
        }

        auto newBufferB = std::make_shared<Framebuffer>();
        if (!newBufferB->create("Pong", width, height, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::resize - Failed to create pong framebuffer");
            return false;
        }

        newScratch->clear(0, 0, 0, 0);
        newBufferA->clear(1, 1, 1, 1);
        newBufferB->clear(1, 1, 1, 1);

        if (oldDisplay && oldDisplay->isValid()) {
            oldDisplay->bind(false, GL_READ_FRAMEBUFFER);
            newBufferA->bind(false, GL_DRAW_FRAMEBUFFER);
            glBlitFramebuffer(
                0, 0, oldWidth, oldHeight,
                0, 0, width, height,
                GL_COLOR_BUFFER_BIT,
                GL_LINEAR);
        }

        m_scratch = std::move(newScratch);
        m_bufferA = std::move(newBufferA);
        m_bufferB = std::move(newBufferB);
        m_cleanSource = m_bufferA.get();
        m_workDest = m_bufferB.get();
        m_scratchStoresColor = false;
        m_smudgeStateA.reset();
        m_smudgeStateB.reset();
        m_smudgeStateRead = nullptr;
        m_smudgeStateWrite = nullptr;
        m_width = width;
        m_height = height;
        m_lastBrushDrawShader = nullptr;
        m_projection = glm::ortho(0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, -1.0f, 1.0f);

        m_isDrawing = false;
        m_currentStroke.clear();
        m_inputHistory.clear();
        m_instanceData.clear();
        m_strokeStamps.clear();
        m_lastDrawnIndex = 0;
        m_lastRenderedStamp = 0;
        m_distanceRemainder = 0.0f;
        m_strokeTotalDistance = 0.0f;
        m_dirtyMin = glm::vec2(static_cast<float>(m_width), static_cast<float>(m_height));
        m_dirtyMax = glm::vec2(0.0f, 0.0f);
        m_backupValid = false;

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
        m_screenMesh.reset();
        m_brushSettingsUBO.reset();
        m_scratch.reset();
        m_bufferA.reset();
        m_bufferB.reset();
        m_noiseMap.reset();
        m_smudgeStateA.reset();
        m_smudgeStateB.reset();
        for (auto& shader : m_brushShaders) {
            shader.reset();
        }
        m_compositeShader.reset();
        m_smudgeStateShader.reset();

        m_cleanSource = nullptr;
        m_workDest = nullptr;
        m_smudgeStateRead = nullptr;
        m_smudgeStateWrite = nullptr;
        m_lastBrushDrawShader = nullptr;
    }

    bool Canvas::initializeShaders()
    {
        m_compositeShader = std::make_shared<Shader>();
        m_smudgeStateShader = std::make_shared<Shader>();

        m_compositeShader->setName("CompositeShader");
        m_smudgeStateShader->setName("SmudgeStateShader");

        std::string compositeVertSrc, brushVertSrc, compositeFragSrc, brushFragSrc, smudgeStateFragSrc;

        if (!Utilities::LoadString("assets/shaders/composite.vert", compositeVertSrc) ||
            !Utilities::LoadString("assets/shaders/composite.frag", compositeFragSrc) ||
            !Utilities::LoadString("assets/shaders/brush.vert", brushVertSrc) ||
            !Utilities::LoadString("assets/shaders/brush.frag", brushFragSrc) ||
            !Utilities::LoadString("assets/shaders/smudge_state.frag", smudgeStateFragSrc))
        {
            ENGINE_LOG("Failed to load shader source files");
            return false;
        }

        for (auto& shader : m_brushShaders) {
            shader.reset();
        }
        m_lastBrushDrawShader = nullptr;
        for (int i = 0; i < kBrushShaderVariantCount; ++i) {
            if (!loadBrushShaderVariant(
                    static_cast<BrushShaderVariant>(i),
                    brushVertSrc,
                    brushFragSrc)) {
                ENGINE_LOG("Failed to compile brush shader variant %d", i);
                return false;
            }
        }

        if (!m_compositeShader->loadFromSource(compositeVertSrc, compositeFragSrc)) {
            ENGINE_LOG("Failed to compile COMPOSITE shader");
            return false;
        }

        if (!m_smudgeStateShader->loadFromSource(compositeVertSrc, smudgeStateFragSrc)) {
            ENGINE_LOG("Failed to compile SMUDGE STATE shader");
            return false;
        }

        GLuint compositeBlockIndex = glGetUniformBlockIndex(m_compositeShader->getID(), "bufferBrushSettings");
        if (compositeBlockIndex != GL_INVALID_INDEX) {
            glUniformBlockBinding(m_compositeShader->getID(), compositeBlockIndex, 0);
        }

        m_smudgeStateShader->use();
        m_smudgeStateShader->setInt("uPreviousSmudgeState", 7);
        m_smudgeStateShader->setInt("uCanvasState", 6);

        return true;
    }

    bool Canvas::loadBrushShaderVariant(
        BrushShaderVariant variant,
        const std::string& vertexSource,
        const std::string& fragmentSource)
    {
        const int variantIndex = static_cast<int>(variant);
        if (variantIndex < 0 || variantIndex >= kBrushShaderVariantCount) {
            return false;
        }

        int outputColor = 0;
        int samplesCanvas = 0;
        int tool = 0;
        int smudgeMode = 0;
        const char* name = "BrushCoverage";

        switch (variant) {
        case BrushShaderVariant::Coverage:
            name = "BrushCoverage";
            break;
        case BrushShaderVariant::Color:
            name = "BrushColor";
            outputColor = 1;
            break;
        case BrushShaderVariant::ColorMix:
            name = "BrushColorMix";
            outputColor = 1;
            samplesCanvas = 1;
            break;
        case BrushShaderVariant::SmudgeSmear:
            name = "BrushSmudgeSmear";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 0;
            break;
        case BrushShaderVariant::SmudgeDull:
            name = "BrushSmudgeDull";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 1;
            break;
        case BrushShaderVariant::SmudgeBlender:
            name = "BrushSmudgeBlender";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 2;
            break;
        case BrushShaderVariant::SmudgeKritaSmear:
            name = "BrushSmudgeKritaSmear";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 3;
            break;
        case BrushShaderVariant::SmudgeKritaDull:
            name = "BrushSmudgeKritaDull";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 4;
            break;
        case BrushShaderVariant::SmudgeMyPaintClassic:
            name = "BrushSmudgeMyPaintClassic";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 1;
            smudgeMode = 5;
            break;
        case BrushShaderVariant::Blur:
            name = "BrushBlur";
            outputColor = 1;
            samplesCanvas = 1;
            tool = 2;
            break;
        case BrushShaderVariant::SoftMaskSegment:
            name = "BrushSoftMaskSegment";
            break;
        case BrushShaderVariant::Count:
            return false;
        }

        const std::size_t versionEnd = fragmentSource.find('\n');
        if (versionEnd == std::string::npos) {
            return false;
        }

        std::string defines;
        defines.reserve(256);
        defines += "#define BRUSH_STATIC 1\n";
        defines += "#define BRUSH_OUTPUT_COLOR ";
        defines += std::to_string(outputColor);
        defines += "\n#define BRUSH_SAMPLES_CANVAS ";
        defines += std::to_string(samplesCanvas);
        defines += "\n#define BRUSH_TOOL ";
        defines += std::to_string(tool);
        defines += "\n#define BRUSH_SMUDGE_MODE ";
        defines += std::to_string(smudgeMode);
        defines += "\n#define BRUSH_CANVAS_LINEAR 1\n";
        defines += "#define BRUSH_SOFT_SEGMENT ";
        defines += variant == BrushShaderVariant::SoftMaskSegment ? "1\n" : "0\n";

        std::string variantVertexSource;
        variantVertexSource.reserve(vertexSource.size() + defines.size());
        const std::size_t vertexVersionEnd = vertexSource.find('\n');
        if (vertexVersionEnd == std::string::npos) {
            return false;
        }
        variantVertexSource.append(vertexSource, 0, vertexVersionEnd + 1);
        variantVertexSource += defines;
        variantVertexSource.append(vertexSource, vertexVersionEnd + 1, std::string::npos);

        std::string variantFragmentSource;
        variantFragmentSource.reserve(fragmentSource.size() + defines.size());
        variantFragmentSource.append(fragmentSource, 0, versionEnd + 1);
        variantFragmentSource += defines;
        variantFragmentSource.append(fragmentSource, versionEnd + 1, std::string::npos);

        auto shader = std::make_shared<Shader>();
        shader->setName(name);
        if (!shader->loadFromSource(variantVertexSource, variantFragmentSource)) {
            return false;
        }

        bindBrushShaderStaticUniforms(*shader);
        m_brushShaders[variantIndex] = std::move(shader);
        return true;
    }

    void Canvas::bindBrushShaderStaticUniforms(Shader& shader)
    {
        GLuint blockIndex = glGetUniformBlockIndex(shader.getID(), "bufferBrushSettings");
        if (blockIndex != GL_INVALID_INDEX) {
            glUniformBlockBinding(shader.getID(), blockIndex, 0);
        }

        shader.use();
        auto setSampler = [&](const char* name, int unit) {
            const GLint location = glGetUniformLocation(shader.getID(), name);
            if (location >= 0) {
                glUniform1i(location, unit);
            }
        };
        setSampler("uBrushTip", 0);
        setSampler("uBrushTipArray", 1);
        setSampler("uMaskBrushTip", 2);
        setSampler("uMaskBrushTipArray", 3);
        setSampler("uCanvasState", 6);
        setSampler("uSmudgeState", 7);
    }

    Shader* Canvas::currentBrushShader() const
    {
        BrushShaderVariant variant = BrushShaderVariant::Coverage;
        if (m_brushSettings.type == BrushType::Blur) {
            variant = BrushShaderVariant::Blur;
        } else if (m_brushSettings.type == BrushType::Smudge) {
            switch (m_brushSettings.smudge.mode) {
            case SmudgeMode::Dull:
                variant = BrushShaderVariant::SmudgeDull;
                break;
            case SmudgeMode::Blender:
                variant = BrushShaderVariant::SmudgeBlender;
                break;
            case SmudgeMode::KritaSmear:
                variant = BrushShaderVariant::SmudgeKritaSmear;
                break;
            case SmudgeMode::KritaDull:
                variant = BrushShaderVariant::SmudgeKritaDull;
                break;
            case SmudgeMode::MyPaintClassic:
                variant = BrushShaderVariant::SmudgeMyPaintClassic;
                break;
            case SmudgeMode::Smear:
            default:
                variant = BrushShaderVariant::SmudgeSmear;
                break;
            }
        } else if (samplesCanvasColor()) {
            variant = BrushShaderVariant::ColorMix;
        } else if (m_scratchStoresColor) {
            variant = BrushShaderVariant::Color;
        }

        const int index = static_cast<int>(variant);
        return m_brushShaders[index].get();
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
               !m_scratchStoresColor &&
               m_brushSettings.type == BrushType::Standard &&
               m_brushSettings.dabShape == DabShape::Ellipse &&
               !m_brushSettings.maskingBrush.enabled &&
               !m_brushSettings.brushTexture &&
               !m_brushSettings.brushTextureArray &&
               m_brushSettings.colorDynamics.isDefault() &&
               m_brushSettings.colorMix.isDefault();
    }

    bool Canvas::ensureScratchFormat(bool storesColor)
    {
        if (m_scratch && m_scratch->isValid() && m_scratchStoresColor == storesColor) {
            return true;
        }

        const GLint internalFormat = storesColor ? GL_RGBA16F : GL_R16F;
        const GLenum format = storesColor ? GL_RGBA : GL_RED;
        if (!m_scratch) {
            m_scratch = std::make_shared<Framebuffer>();
        }

        if (!m_scratch->create(
                "ScratchFBO",
                m_width,
                m_height,
                false,
                internalFormat,
                format,
                GL_FLOAT,
                GL_NEAREST,
                GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::ensureScratchFormat - Failed to create scratch framebuffer");
            return false;
        }

        m_scratchStoresColor = storesColor;
        m_scratch->clear(0, 0, 0, 0);
        return true;
    }

    bool Canvas::ensureSmudgeStateTargets()
    {
        if (m_smudgeStateA && m_smudgeStateA->isValid() &&
            m_smudgeStateB && m_smudgeStateB->isValid()) {
            return true;
        }

        m_smudgeStateA = std::make_shared<Framebuffer>();
        m_smudgeStateB = std::make_shared<Framebuffer>();
        if (!m_smudgeStateA->create("SmudgeStateA", 256, 1, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE) ||
            !m_smudgeStateB->create("SmudgeStateB", 256, 1, false, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG("Canvas::ensureSmudgeStateTargets - Failed to create smudge state targets");
            m_smudgeStateA.reset();
            m_smudgeStateB.reset();
            m_smudgeStateRead = nullptr;
            m_smudgeStateWrite = nullptr;
            return false;
        }

        m_smudgeStateRead = m_smudgeStateA.get();
        m_smudgeStateWrite = m_smudgeStateB.get();
        clearSmudgeStateTargets();
        return true;
    }

    void Canvas::clearSmudgeStateTargets()
    {
        if (m_smudgeStateA && m_smudgeStateA->isValid()) {
            m_smudgeStateA->clear(0.0f, 0.0f, 0.0f, 0.0f);
        }
        if (m_smudgeStateB && m_smudgeStateB->isValid()) {
            m_smudgeStateB->clear(0.0f, 0.0f, 0.0f, 0.0f);
        }
        m_smudgeStateRead = m_smudgeStateA.get();
        m_smudgeStateWrite = m_smudgeStateB.get();
    }

    void Canvas::updateMyPaintSmudgeBucket(const uint32_t* instanceWords)
    {
        if (!instanceWords || !ensureSmudgeStateTargets() || !m_smudgeStateShader ||
            !m_smudgeStateRead || !m_smudgeStateWrite || !m_screenMesh) {
            return;
        }

        float stampX = 0.0f;
        float stampY = 0.0f;
        float stampSize = 0.0f;
        std::memcpy(&stampX, instanceWords, sizeof(float));
        std::memcpy(&stampY, instanceWords + 1, sizeof(float));
        std::memcpy(&stampSize, instanceWords + 2, sizeof(float));

        const uint32_t pickupLength = instanceWords[9];
        const uint32_t radiusBlend = instanceWords[10];
        const uint32_t transparencyBucket = instanceWords[13];
        const float smudgeLength = static_cast<float>(pickupLength & 0xFFFFu) / 65535.0f;
        const float smudgeRadius = static_cast<float>((radiusBlend >> 16u) & 0xFFFFu) / 65535.0f;
        const float smudgeTransparency =
            (static_cast<float>((transparencyBucket >> 16u) & 0xFFFFu) / 65535.0f) * 2.0f - 1.0f;
        const int smudgeBucket = std::clamp(
            static_cast<int>(std::round((static_cast<float>(transparencyBucket & 0xFFFFu) / 65535.0f) * 255.0f)),
            0,
            255);

        m_smudgeStateWrite->bind();
        glDisable(GL_BLEND);

        m_smudgeStateShader->use();
        m_smudgeStateShader->setVec2(
            "uCanvasTexelSize",
            m_width > 0 ? 1.0f / static_cast<float>(m_width) : 0.0f,
            m_height > 0 ? 1.0f / static_cast<float>(m_height) : 0.0f);
        m_smudgeStateShader->setVec2("uStampCenter", stampX, stampY);
        m_smudgeStateShader->setFloat("uStampSize", stampSize);
        m_smudgeStateShader->setFloat("uSmudgeLength", smudgeLength);
        m_smudgeStateShader->setFloat("uSmudgeRadius", smudgeRadius);
        m_smudgeStateShader->setFloat("uSmudgeTransparency", smudgeTransparency);
        m_smudgeStateShader->setInt("uBucketIndex", smudgeBucket);

        glActiveTexture(GL_TEXTURE6);
        m_workDest->getColorTexture()->bind(6);
        glActiveTexture(GL_TEXTURE7);
        m_smudgeStateRead->getColorTexture()->bind(7);

        m_screenMesh->draw(GL_TRIANGLE_STRIP, 4);

        setupBrushBlendState();
        std::swap(m_smudgeStateRead, m_smudgeStateWrite);
    }

    void Canvas::createMesh()
    {
        m_quadMesh = std::make_shared<Mesh>();
        m_quadMesh->setName("BrushMesh");
        m_colorQuadMesh = std::make_shared<Mesh>();
        m_colorQuadMesh->setName("BrushColorMesh");
        m_softMaskSegmentMesh = std::make_shared<Mesh>();
        m_softMaskSegmentMesh->setName("SoftMaskSegmentMesh");
        
        m_screenMesh = std::make_shared<Mesh>();
        m_screenMesh->setName("ScreenMesh");
        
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
        m_brushSettingsUBO = std::make_shared<TypedUniformBuffer<BrushSettingsLayout>>();
        m_brushSettingsUBO->setName("BrushSettingsUBO");
    }

    #pragma endregion

    void Canvas::bindShaderUBOs()
    {
        for (auto& shader : m_brushShaders) {
            if (shader) {
                bindBrushShaderStaticUniforms(*shader);
            }
        }
        if (m_compositeShader) {
            GLuint blockIndex = glGetUniformBlockIndex(m_compositeShader->getID(), "bufferBrushSettings");
            if (blockIndex != GL_INVALID_INDEX) {
                glUniformBlockBinding(m_compositeShader->getID(), blockIndex, 0);
            }
            m_compositeShader->use();
            m_compositeShader->setInt("uCanvas", 0);
            m_compositeShader->setInt("uScratch", 1);
            m_compositeShader->setInt("uNoiseMap", 2);
            m_compositeShader->setInt("uOutputScratchOnly", 0);
        }
    }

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

    static float filterAngleRadians(float previous, float current, float alpha) {
        const float wrappedDelta = std::remainder(
            current - previous,
            static_cast<float>(TWO_PI));
        return previous + wrappedDelta * glm::clamp(alpha, 0.0f, 1.0f);
    }

    static float computeMovementSpacingPx(
        float legacySpacingValue,
        float baseSizePx,
        float actualSizePx,
        float dabsPerBasicRadius,
        float dabsPerActualRadius,
        float curvatureSpacingFactor) {
        float spacing = std::numeric_limits<float>::infinity();

        if (legacySpacingValue > 0.0f) {
            spacing = std::min(
                spacing,
                std::max(1.0f, actualSizePx * legacySpacingValue));
        }
        if (dabsPerBasicRadius > 0.0f) {
            spacing = std::min(
                spacing,
                std::max(1.0f, (baseSizePx * 0.5f) / dabsPerBasicRadius));
        }
        if (dabsPerActualRadius > 0.0f) {
            spacing = std::min(
                spacing,
                std::max(1.0f, (actualSizePx * 0.5f) / dabsPerActualRadius));
        }

        if (!std::isfinite(spacing)) {
            spacing = std::max(1.0f, actualSizePx * std::max(legacySpacingValue, 0.01f));
        }

        return spacing * glm::clamp(curvatureSpacingFactor, 0.1f, 1.0f);
    }

    static float computeSampleSpacingAlpha(float baseAlpha, float sampleDistance, float brushSize) {
        // Dense input should stay crisp. Sparse canvas-space input is usually
        // produced by zoomed-out drawing or very fast pointer movement, where
        // raw samples otherwise form visible stair steps in the committed
        // stroke.
        const float denseDistance = std::max(1.0f, brushSize * 0.20f);
        const float sparseDistance = std::max(denseDistance + 1.0f, brushSize * 1.25f);
        const float sparseT = glm::clamp(
            (sampleDistance - denseDistance) / (sparseDistance - denseDistance),
            0.0f,
            1.0f);
        const float spacingAlphaLimit = glm::mix(1.0f, 0.42f, sparseT);
        return std::min(baseAlpha, spacingAlphaLimit);
    }

    static float computeStartFadeMultiplier(float distanceFromStart, const FadeSettings& fade, float brushSize) {
        if (fade.fadeDistance <= 0.0f || std::abs(fade.start - 1.0f) < 0.001f) {
            return fade.start; // No fade or start is already 1.0
        }

        float actualFadeDistance = fade.fadeDistance * brushSize;
        float t = glm::clamp(distanceFromStart / actualFadeDistance, 0.0f, 1.0f);

        float smoothT = t * t * (3.0f - 2.0f * t);
        return glm::mix(fade.start, 1.0f, smoothT);
    }

    static float computeEndFadeMultiplier(float distanceFromStart, float totalDistance, const FadeSettings& fade, float brushSize) {
        if (fade.fadeDistance <= 0.0f || std::abs(fade.end - 1.0f) < 0.001f) {
            return 1.0f; // No fade needed
        }

        float actualFadeDistance = fade.fadeDistance * brushSize;
        float distanceFromEnd = totalDistance - distanceFromStart;
        if (distanceFromEnd >= actualFadeDistance) {
            return 1.0f; // Not in fade zone
        }

        float t = glm::clamp(distanceFromEnd / actualFadeDistance, 0.0f, 1.0f);

        // Smoothstep
        float smoothT = t * t * (3.0f - 2.0f * t);
        return glm::mix(fade.end, 1.0f, smoothT);
    }

    // Computes the curvature (kappa) of a Catmull-Rom spline at parameter t
    // Uses the formula: κ = |dP × d²P| / |dP|³
    // Where dP = first derivative (velocity), d²P = second derivative (acceleration)
    // Returns curvature in radians per pixel (higher = tighter curve)
    static float computeCurvature(const glm::vec2& A, const glm::vec2& B, const glm::vec2& C, float t) {

        glm::vec2 dP = 3.0f * A * t * t + 2.0f * B * t + C;
        glm::vec2 d2P = 6.0f * A * t + 2.0f * B;
        float crossMag = std::abs(dP.x * d2P.y - dP.y * d2P.x);

        // Magnitude of velocity cubed
        float velMag = glm::length(dP);
        float velCubed = velMag * velMag * velMag;

        // Avoid division by zero for degenerate splines
        if (velCubed < 0.0001f) return 0.0f;

        return crossMag / velCubed;
    }

    // Calculates spacing reduction factor for curved strokes with non-round brushes
    static float computeCurvatureSpacingFactor(float curvature, float brushSize, float roundness) {
        // Only apply correction for elongated brushes
        if (roundness >= 0.95f) return 1.0f;

        float halfWidth = brushSize * 0.5f;
        float elongation = 1.0f - roundness; // 0 = round, 1 = flat line
        float extraArcRate = curvature * halfWidth * elongation;
        float spacingFactor = 1.0f / (1.0f + extraArcRate);

        return std::max(0.25f, spacingFactor);
    }

    void Canvas::updateAirbrush(double currentTime)
    {
        const bool hasTimedSpacing = m_brushSettings.dabsPerSecond > 0.0f;
        const float rate = hasTimedSpacing
            ? m_brushSettings.dabsPerSecond
            : (m_brushSettings.airbrush.enabled ? m_brushSettings.airbrush.rate : 0.0f);
        if (rate <= 0.0f) {
            return;
        }

        const bool canStationaryBuild = hasTimedSpacing
            ? !m_hasMovementSinceTimedDab
            : (m_brushSettings.airbrush.ignoreSpacing || m_hasMovementSinceTimedDab);
        if (!canStationaryBuild) {
            return;
        }

        const double interval = 1.0 / static_cast<double>(rate);
        if (m_nextTimedDabTime <= 0.0) {
            m_lastAirbrushTime = currentTime;
            m_nextTimedDabTime = currentTime + interval;
        }

        while (currentTime >= m_nextTimedDabTime) {
            const StrokePoint& p = m_lastStrokePoint;
            float tiltMag = glm::length(p.tilt);

            // Use current stroke angle if available
            float strokeAngle = 0.0f;
            if (m_currentStroke.size() >= 2) {
                size_t last = m_currentStroke.size() - 1;
                glm::vec2 dir = m_currentStroke[last].position - m_currentStroke[last - 1].position;
                if (glm::length(dir) > 0.1f) {
                    strokeAngle = std::atan2(dir.y, dir.x);
                }
            }

            emitStamp(
                p.position,
                p.pressure,
                0.0f,
                tiltMag,
                m_strokeTotalDistance,
                strokeAngle,
                &p);
            m_lastAirbrushTime = m_nextTimedDabTime;
            m_nextTimedDabTime += interval;
            m_hasMovementSinceTimedDab = false;
        }
    }

#pragma endregion

    void Canvas::renderBrushInstances(const uint32_t* instanceWords, std::size_t wordCount, int instanceCount, const glm::mat4& projection)
    {
        updateUBO();
        m_brushSettingsUBO->bindBase(0);  // Bind UBO to binding point 0 for shaders

        const bool sampleCanvas = samplesCanvasColor();

        Shader* brushShader = currentBrushShader();
        if (!brushShader) {
            ENGINE_LOG("Canvas::renderBrushInstances - Missing brush shader variant");
            return;
        }

        const bool shaderChanged = brushShader != m_lastBrushDrawShader;
        if (shaderChanged) {
            m_lastBrushDrawShader = brushShader;
        }

        brushShader->use();
        if (shaderChanged ||
            m_cachedBrushWidth != m_width ||
            m_cachedBrushHeight != m_height) {
            brushShader->setMat4("uProjection", glm::value_ptr(projection));
            brushShader->setVec2(
                "uCanvasTexelSize",
                m_width > 0 ? 1.0f / static_cast<float>(m_width) : 0.0f,
                m_height > 0 ? 1.0f / static_cast<float>(m_height) : 0.0f);
            m_cachedBrushWidth = m_width;
            m_cachedBrushHeight = m_height;
        }

        const int scratchStoresColor = m_scratchStoresColor ? 1 : 0;
        if (shaderChanged || m_cachedScratchStoresColor != scratchStoresColor) {
            brushShader->setInt("uScratchStoresColor", scratchStoresColor);
            m_cachedScratchStoresColor = scratchStoresColor;
        }

        glDisable(GL_FRAMEBUFFER_SRGB);
        if (sampleCanvas) {
            if (shaderChanged ||
                m_cachedBrushWidth != m_width ||
                m_cachedBrushHeight != m_height) {
                brushShader->setVec2(
                    "uCanvasTexelSize",
                    m_width > 0 ? 1.0f / static_cast<float>(m_width) : 0.0f,
                    m_height > 0 ? 1.0f / static_cast<float>(m_height) : 0.0f);
            }
            m_workDest->getColorTexture()->bind(6);
        }
        if (m_brushSettings.type == BrushType::Smudge &&
            m_brushSettings.smudge.mode == SmudgeMode::MyPaintClassic &&
            ensureSmudgeStateTargets()) {
            glActiveTexture(GL_TEXTURE7);
            m_smudgeStateRead->getColorTexture()->bind(7);
        }

        // === Main brush texture binding ===
        bool useTextureArray = (m_brushSettings.brushTextureArray != nullptr && 
                                m_brushSettings.brushTextureArray->isValid());
        bool useTexture = (!useTextureArray && 
                           m_brushSettings.type == BrushType::Texture && 
                           m_brushSettings.brushTexture != nullptr);

        if (useTextureArray) {
            auto* texArray = m_brushSettings.brushTextureArray.get();
            texArray->bind(1);
            const int layerCount = texArray->getLayerCount();
            if (shaderChanged || m_cachedLayerCount != layerCount) {
                brushShader->setInt("uLayerCount", layerCount);
                m_cachedLayerCount = layerCount;
            }
            if (shaderChanged || m_cachedUseTextureArray != 1) {
                brushShader->setInt("uUseTextureArray", 1);
                m_cachedUseTextureArray = 1;
            }
            if (shaderChanged || m_cachedUseTexture != 0) {
                brushShader->setInt("uUseTexture", 0);
                m_cachedUseTexture = 0;
            }
        } else if (useTexture) {
            Texture2D* tex = m_brushSettings.brushTexture.get();
            if (tex) {
                tex->bind(0);
                if (shaderChanged || m_cachedUseTexture != 1) {
                    brushShader->setInt("uUseTexture", 1);
                    m_cachedUseTexture = 1;
                }
                if (shaderChanged || m_cachedUseTextureArray != 0) {
                    brushShader->setInt("uUseTextureArray", 0);
                    m_cachedUseTextureArray = 0;
                }
                if (shaderChanged || m_cachedLayerCount != 0) {
                    brushShader->setInt("uLayerCount", 0);
                    m_cachedLayerCount = 0;
                }
            }
            else {
                if (shaderChanged || m_cachedUseTexture != 0) {
                    brushShader->setInt("uUseTexture", 0);
                    m_cachedUseTexture = 0;
                }
                if (shaderChanged || m_cachedUseTextureArray != 0) {
                    brushShader->setInt("uUseTextureArray", 0);
                    m_cachedUseTextureArray = 0;
                }
            }
        }
        else {
            if (shaderChanged || m_cachedUseTexture != 0) {
                brushShader->setInt("uUseTexture", 0);
                m_cachedUseTexture = 0;
            }
            if (shaderChanged || m_cachedUseTextureArray != 0) {
                brushShader->setInt("uUseTextureArray", 0);
                m_cachedUseTextureArray = 0;
            }
            if (shaderChanged || m_cachedLayerCount != 0) {
                brushShader->setInt("uLayerCount", 0);
                m_cachedLayerCount = 0;
            }
        }

        // === Masking brush binding ===
        bool maskingEnabled = m_brushSettings.maskingBrush.enabled;
        const int maskingEnabledInt = maskingEnabled ? 1 : 0;
        if (shaderChanged || m_cachedMaskingEnabled != maskingEnabledInt) {
            brushShader->setInt("uMaskingEnabled", maskingEnabledInt);
            m_cachedMaskingEnabled = maskingEnabledInt;
        }
        
        if (maskingEnabled) {
            bool useMaskTextureArray = (m_brushSettings.maskingBrush.maskTextureArray != nullptr &&
                                        m_brushSettings.maskingBrush.maskTextureArray->isValid());
            bool useMaskTexture = (!useMaskTextureArray &&
                                   m_brushSettings.maskingBrush.maskTexture != nullptr);

            if (useMaskTextureArray) {
                auto* maskTexArray = m_brushSettings.maskingBrush.maskTextureArray.get();
                maskTexArray->bind(3);
                const int maskLayerCount = maskTexArray->getLayerCount();
                if (shaderChanged || m_cachedMaskLayerCount != maskLayerCount) {
                    brushShader->setInt("uMaskLayerCount", maskLayerCount);
                    m_cachedMaskLayerCount = maskLayerCount;
                }
                if (shaderChanged || m_cachedMaskUseTextureArray != 1) {
                    brushShader->setInt("uMaskUseTextureArray", 1);
                    m_cachedMaskUseTextureArray = 1;
                }
                if (shaderChanged || m_cachedMaskUseTexture != 0) {
                    brushShader->setInt("uMaskUseTexture", 0);
                    m_cachedMaskUseTexture = 0;
                }
            } else if (useMaskTexture) {
                Texture2D* maskTex = m_brushSettings.maskingBrush.maskTexture.get();
                if (maskTex) {
                    maskTex->bind(2);
                    if (shaderChanged || m_cachedMaskUseTexture != 1) {
                        brushShader->setInt("uMaskUseTexture", 1);
                        m_cachedMaskUseTexture = 1;
                    }
                    if (shaderChanged || m_cachedMaskUseTextureArray != 0) {
                        brushShader->setInt("uMaskUseTextureArray", 0);
                        m_cachedMaskUseTextureArray = 0;
                    }
                    if (shaderChanged || m_cachedMaskLayerCount != 0) {
                        brushShader->setInt("uMaskLayerCount", 0);
                        m_cachedMaskLayerCount = 0;
                    }
                }
            } else {
                if (shaderChanged || m_cachedMaskUseTexture != 0) {
                    brushShader->setInt("uMaskUseTexture", 0);
                    m_cachedMaskUseTexture = 0;
                }
                if (shaderChanged || m_cachedMaskUseTextureArray != 0) {
                    brushShader->setInt("uMaskUseTextureArray", 0);
                    m_cachedMaskUseTextureArray = 0;
                }
                if (shaderChanged || m_cachedMaskLayerCount != 0) {
                    brushShader->setInt("uMaskLayerCount", 0);
                    m_cachedMaskLayerCount = 0;
                }
            }

            // Mask composite operation
            const int maskCompositeOp = static_cast<int>(m_brushSettings.maskingBrush.compositeOp);
            if (shaderChanged || m_cachedMaskCompositeOp != maskCompositeOp) {
                brushShader->setInt("uMaskCompositeOp", maskCompositeOp);
                m_cachedMaskCompositeOp = maskCompositeOp;
            }
        } else {
            if (shaderChanged || m_cachedMaskUseTexture != 0) {
                brushShader->setInt("uMaskUseTexture", 0);
                m_cachedMaskUseTexture = 0;
            }
            if (shaderChanged || m_cachedMaskUseTextureArray != 0) {
                brushShader->setInt("uMaskUseTextureArray", 0);
                m_cachedMaskUseTextureArray = 0;
            }
            if (shaderChanged || m_cachedMaskLayerCount != 0) {
                brushShader->setInt("uMaskLayerCount", 0);
                m_cachedMaskLayerCount = 0;
            }
        }

        Mesh* mesh = m_scratchStoresColor ? m_colorQuadMesh.get() : m_quadMesh.get();
        if (mesh) {
            mesh->updateInstanceData(instanceWords, wordCount * sizeof(uint32_t));
            mesh->drawInstanced(GL_TRIANGLE_STRIP, 4, instanceCount);
        }
    }

    void Canvas::renderSoftMaskSegments(const uint32_t* instanceWords, std::size_t wordCount, int instanceCount, const glm::mat4& projection)
    {
        updateUBO();
        m_brushSettingsUBO->bindBase(0);

        Shader* brushShader = m_brushShaders[static_cast<int>(BrushShaderVariant::SoftMaskSegment)].get();
        if (!brushShader) {
            ENGINE_LOG("Canvas::renderSoftMaskSegments - Missing soft mask shader variant");
            return;
        }

        const bool shaderChanged = brushShader != m_lastBrushDrawShader;
        if (shaderChanged) {
            m_lastBrushDrawShader = brushShader;
        }

        brushShader->use();
        if (shaderChanged ||
            m_cachedBrushWidth != m_width ||
            m_cachedBrushHeight != m_height) {
            brushShader->setMat4("uProjection", glm::value_ptr(projection));
            brushShader->setVec2(
                "uCanvasTexelSize",
                m_width > 0 ? 1.0f / static_cast<float>(m_width) : 0.0f,
                m_height > 0 ? 1.0f / static_cast<float>(m_height) : 0.0f);
            m_cachedBrushWidth = m_width;
            m_cachedBrushHeight = m_height;
        }

        glDisable(GL_FRAMEBUFFER_SRGB);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glBlendEquation(GL_MAX);

        if (m_softMaskSegmentMesh) {
            m_softMaskSegmentMesh->updateInstanceData(instanceWords, wordCount * sizeof(uint32_t));
            m_softMaskSegmentMesh->drawInstanced(GL_TRIANGLE_STRIP, 4, instanceCount);
        }

        setupBrushBlendState();
    }

    // A bit of manual OpenGL fuckery needed here, since compositing blends manually
    void Canvas::compositeToCanvas(int scX, int scY, int scW, int scH)
    {
        m_workDest->bind();
        glDisable(GL_BLEND);
        glEnable(GL_FRAMEBUFFER_SRGB);

        if (scW > 0 && scH > 0) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(scX, m_height - scY - scH, scW, scH);
        }

        m_brushSettingsUBO->bindBase(0);

        m_compositeShader->use();
        m_compositeShader->setInt("uScratchStoresColor", m_scratchStoresColor ? 1 : 0);
        m_compositeShader->setInt("uOutputScratchOnly", 0);

        glActiveTexture(GL_TEXTURE0);
        m_cleanSource->getColorTexture()->bind(0);
        glActiveTexture(GL_TEXTURE1);
        m_scratch->getColorTexture()->bind(1);
        glActiveTexture(GL_TEXTURE2);
        m_noiseMap->bind(2);

        if (m_screenMesh) {
            m_screenMesh->draw(GL_TRIANGLE_STRIP, 4);
        }

        if (scW > 0 && scH > 0) {
            glDisable(GL_SCISSOR_TEST);
        }

        glBindVertexArray(0);
        glEnable(GL_BLEND);
        glDisable(GL_FRAMEBUFFER_SRGB);
    }

    void Canvas::compositeScratchOverLive(int scX, int scY, int scW, int scH)
    {
        m_workDest->bind();
        glEnable(GL_BLEND);
        glEnable(GL_FRAMEBUFFER_SRGB);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glBlendEquation(GL_FUNC_ADD);

        if (scW > 0 && scH > 0) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(scX, m_height - scY - scH, scW, scH);
        }

        m_brushSettingsUBO->bindBase(0);

        m_compositeShader->use();
        m_compositeShader->setInt("uScratch", 1);
        m_compositeShader->setInt("uScratchStoresColor", 1);
        m_compositeShader->setInt("uOutputScratchOnly", 1);

        glActiveTexture(GL_TEXTURE1);
        m_scratch->getColorTexture()->bind(1);

        if (m_screenMesh) {
            m_screenMesh->draw(GL_TRIANGLE_STRIP, 4);
        }

        if (scW > 0 && scH > 0) {
            glDisable(GL_SCISSOR_TEST);
        }

        m_compositeShader->setInt("uOutputScratchOnly", 0);
        glBindVertexArray(0);
        glDisable(GL_FRAMEBUFFER_SRGB);
        setupBrushBlendState();
    }

    void Canvas::clearScratchRect(int scX, int scY, int scW, int scH)
    {
        if (!m_scratch || !m_scratch->isValid()) {
            return;
        }

        m_scratch->bind(false);
        if (scW > 0 && scH > 0) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(scX, m_height - scY - scH, scW, scH);
        }

        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        if (scW > 0 && scH > 0) {
            glDisable(GL_SCISSOR_TEST);
        }
    }

    void Canvas::clear(float r, float g, float b, float a)
    {
        glDisable(GL_FRAMEBUFFER_SRGB);
        m_scratch->bind();
        m_scratch->clear(0, 0, 0, 0);
        glEnable(GL_FRAMEBUFFER_SRGB);
        m_bufferA->bind();
        m_bufferA->clear(r, g, b, a);
        m_bufferB->bind();
        m_bufferB->clear(r, g, b, a);
        glDisable(GL_FRAMEBUFFER_SRGB);
    }

    void Canvas::resetStroke()
    {
        m_distanceRemainder = 0.0f;
        m_lastDrawnIndex = 0;
        m_smoothedSpeed = 0.0f;
        m_smoothedStrokeAngle = 0.0f;
        m_hasSmoothedStrokeAngle = false;
        m_lastRotationSampleTime = 0.0;
        m_strokeTotalDistance = 0.0f;
        m_strokeStamps.clear();
        m_currentStroke.clear();
        m_inputHistory.clear();
        m_firstStampDeferred = false;
        m_finishingStroke = false;
        m_lastAirbrushTime = 0.0;  // Reset airbrush timer
        m_nextTimedDabTime = 0.0;
        m_hasMovementSinceTimedDab = false;
        m_lastRenderedStamp = 0;   // Reset for Conditional Single Storage
        m_needsFadeOut = false;
        m_hasPreviousSmudgeDab = false;
        m_previousSmudgeDabPos = glm::vec2(0.0f);
        m_hasPreviousSoftMaskDab = false;
        m_previousSoftMaskPos = glm::vec2(0.0f);
        m_previousSoftMaskSize = 1.0f;
        m_previousSoftMaskOpacity = 1.0f;
        m_previousSoftMaskFlow = 1.0f;
        // Reset dirty rect to invalid state
        m_dirtyMin = glm::vec2(static_cast<float>(m_width), static_cast<float>(m_height));
        m_dirtyMax = glm::vec2(0.0f, 0.0f);
        m_scratch->bind();
        m_scratch->clear(0, 0, 0, 0);
    }

    void Canvas::beginStroke(const StrokePoint& point)
    {
        resetStroke();

        if (!ensureScratchFormat(usesColorScratch())) {
            ENGINE_LOG("Canvas::beginStroke - Scratch framebuffer format setup failed");
            return;
        }
        if (m_brushSettings.type == BrushType::Smudge &&
            m_brushSettings.smudge.mode == SmudgeMode::MyPaintClassic) {
            if (!ensureSmudgeStateTargets()) {
                ENGINE_LOG("Canvas::beginStroke - Smudge state setup failed");
                return;
            }
            clearSmudgeStateTargets();
        }
        m_hasPreviousSmudgeDab = false;
        m_previousSmudgeDabPos = point.position;

        m_cleanSource->bind(false, GL_READ_FRAMEBUFFER);
        m_workDest->bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(0, 0, m_width, m_height,
            0, 0, m_width, m_height,
            GL_COLOR_BUFFER_BIT, GL_NEAREST);
        Framebuffer::bindDefault();

        m_filteredPos = point.position;

        m_currentStroke.push_back(point);
        m_lastStrokePoint = point;
        m_isDrawing = true;
        if (m_brushSettings.dabsPerSecond > 0.0f) {
            m_nextTimedDabTime =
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
        m_needsFadeOut = allowsFadeRerender &&
                        ((m_brushSettings.sizeFade.forceFadeOut &&
                          std::abs(m_brushSettings.sizeFade.end - 1.0f) > 0.001f) ||
                         (m_brushSettings.opacityFade.forceFadeOut &&
                          std::abs(m_brushSettings.opacityFade.end - 1.0f) > 0.001f));
        
        // For direction-driven rotation modes: defer first stamp until a tangent exists.
        if (m_brushSettings.rotationMode == RotationMode::StrokeDirection ||
            m_brushSettings.rotationMode == RotationMode::DrawingAngle) {
            m_firstStampDeferred = true;
            m_deferredFirstPoint = point;
        } else {
            m_firstStampDeferred = false;
        }
    }

    float Canvas::emitStamp(glm::vec2 position, float pressure, float speed, float tiltMag, float distance, float strokeAngle, const StrokePoint* sourcePoint)
    {
        const float clampedPressure = std::clamp(pressure, 0.0f, 1.0f);

        auto computePressureFlagged = [&](const ParameterSettings& setting, bool pressureFlag) -> float {
            if (pressureFlag) {
                return setting.baseValue * clampedPressure;
            }
            return setting.compute(getInputValue(setting.source, pressure, speed, tiltMag));
        };

        auto rgbToHsv = [](const glm::vec3& rgb) -> glm::vec3 {
            const float maxV = std::max({rgb.r, rgb.g, rgb.b});
            const float minV = std::min({rgb.r, rgb.g, rgb.b});
            const float delta = maxV - minV;

            float h = 0.0f;
            if (delta > 1e-6f) {
                if (maxV == rgb.r) {
                    h = std::fmod(((rgb.g - rgb.b) / delta), 6.0f);
                } else if (maxV == rgb.g) {
                    h = ((rgb.b - rgb.r) / delta) + 2.0f;
                } else {
                    h = ((rgb.r - rgb.g) / delta) + 4.0f;
                }
                h /= 6.0f;
                if (h < 0.0f) {
                    h += 1.0f;
                }
            }

            const float s = maxV <= 1e-6f ? 0.0f : (delta / maxV);
            return glm::vec3(h, s, maxV);
        };

        auto hsvToRgb = [](const glm::vec3& hsv) -> glm::vec3 {
            const float h = hsv.x - std::floor(hsv.x);
            const float s = std::clamp(hsv.y, 0.0f, 1.0f);
            const float v = std::clamp(hsv.z, 0.0f, 1.0f);

            const float i = std::floor(h * 6.0f);
            const float f = h * 6.0f - i;
            const float p = v * (1.0f - s);
            const float q = v * (1.0f - f * s);
            const float t = v * (1.0f - (1.0f - f) * s);

            switch (static_cast<int>(i) % 6) {
                case 0: return glm::vec3(v, t, p);
                case 1: return glm::vec3(q, v, p);
                case 2: return glm::vec3(p, v, t);
                case 3: return glm::vec3(p, q, v);
                case 4: return glm::vec3(t, p, v);
                default: return glm::vec3(v, p, q);
            }
        };

        // === Core dynamics ===
        float pressureSize = m_brushSettings.size.compute(getInputValue(m_brushSettings.size.source, pressure, speed, tiltMag));
        float pressureOpacity = m_brushSettings.opacity.compute(getInputValue(m_brushSettings.opacity.source, pressure, speed, tiltMag));
        float pressureFlow = m_brushSettings.flow.compute(getInputValue(m_brushSettings.flow.source, pressure, speed, tiltMag));

        // === Dynamic ratio (aspect) ===
        float ratioInput = getInputValue(m_brushSettings.ratio.source, pressure, speed, tiltMag);
        float dynamicRatio = m_brushSettings.ratio.compute(ratioInput);

        float brushBaseSize = m_brushSettings.size.baseValue;
        float sizeFadeMultiplier = computeStartFadeMultiplier(distance, m_brushSettings.sizeFade, brushBaseSize);
        float opacityFadeMultiplier = computeStartFadeMultiplier(distance, m_brushSettings.opacityFade, brushBaseSize);

        // Apply texture scale
        float finalSize = pressureSize * sizeFadeMultiplier * m_brushSettings.textureScale;

        // Separate Flow and Opacity
        float finalOpacity = pressureOpacity * opacityFadeMultiplier;
        float finalFlow = pressureFlow;

        // Guarded density compensation:
        // keep stroke-level opacity stable when stamp overlap is very dense.
        if (m_brushSettings.accumulationMode == AccumulationMode::Normal &&
            finalOpacity > 0.0f &&
            finalOpacity < 0.999f) {
            const float spacingInput = getInputValue(
                m_brushSettings.spacing.source,
                pressure,
                speed,
                tiltMag);
            const float spacingValue = m_brushSettings.spacing.compute(spacingInput);
            const float spacingPx = computeMovementSpacingPx(
                spacingValue,
                m_brushSettings.size.baseValue,
                finalSize,
                m_brushSettings.dabsPerBasicRadius,
                m_brushSettings.dabsPerActualRadius,
                1.0f);
            const float overlapRatio = std::clamp(
                finalSize / std::max(1.0f, spacingPx),
                1.0f,
                8.0f);
            if (overlapRatio > 1.1f) {
                const float overlapGuard = std::clamp((overlapRatio - 1.0f) / 3.0f, 0.0f, 1.0f);
                const float effectiveCount = 1.0f + overlapGuard * (overlapRatio - 1.0f);
                const float clampedOpacity = std::clamp(finalOpacity, 0.0f, 1.0f);
                finalOpacity = 1.0f - std::pow(1.0f - clampedOpacity, 1.0f / effectiveCount);
            }
        }

        glm::vec4 paintColor(m_brushSettings.color);
        float mixAmount = 0.0f;
        float darkenAmount = 0.0f;
        float smudgePickup = 0.0f;
        float smudgeLength = 0.0f;
        float smudgeRadius = 0.0f;
        float smudgeColorBlend = 1.0f;
        float smudgeTransparency = 0.0f;
        float smudgeBucket = 0.0f;
        glm::vec2 previousDabOffset(0.0f);
        glm::vec2 strokeDirection(1.0f, 0.0f);

        if (m_scratchStoresColor) {
            // === Color dynamics ===
            glm::vec3 paintRgb = glm::vec3(m_brushSettings.color);
            glm::vec3 paintHsv = rgbToHsv(paintRgb);
            paintHsv.x = paintHsv.x + computePressureFlagged(
                m_brushSettings.colorDynamics.hue,
                m_brushSettings.colorDynamics.pressureHue);
            paintHsv.x -= std::floor(paintHsv.x);
            paintHsv.y = std::clamp(
                paintHsv.y + computePressureFlagged(
                                 m_brushSettings.colorDynamics.saturation,
                                 m_brushSettings.colorDynamics.pressureSaturation),
                0.0f,
                1.0f);
            paintHsv.z = std::clamp(
                paintHsv.z + computePressureFlagged(
                                 m_brushSettings.colorDynamics.value,
                                 m_brushSettings.colorDynamics.pressureValue),
                0.0f,
                1.0f);
            paintRgb = hsvToRgb(paintHsv);
            paintColor = glm::vec4(paintRgb, std::clamp(m_brushSettings.color.a, 0.0f, 1.0f));

            mixAmount = std::clamp(
                computePressureFlagged(
                    m_brushSettings.colorMix.mix,
                    m_brushSettings.colorMix.pressureMix),
                0.0f,
                1.0f);
            darkenAmount = std::clamp(
                computePressureFlagged(
                    m_brushSettings.colorMix.darken,
                    m_brushSettings.colorMix.pressureDarken),
                0.0f,
                1.0f);
            if (m_brushSettings.type == BrushType::Blur) {
                smudgePickup = std::clamp(
                    m_brushSettings.blur.strength.compute(
                        getInputValue(m_brushSettings.blur.strength.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
                smudgeRadius = std::clamp(
                    m_brushSettings.blur.radius.compute(
                        getInputValue(m_brushSettings.blur.radius.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
            } else {
                smudgePickup = std::clamp(
                    m_brushSettings.smudge.pickup.compute(
                        getInputValue(m_brushSettings.smudge.pickup.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
                smudgeLength = std::clamp(
                    m_brushSettings.smudge.length.compute(
                        getInputValue(m_brushSettings.smudge.length.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
                smudgeRadius = std::clamp(
                    m_brushSettings.smudge.radius.compute(
                        getInputValue(m_brushSettings.smudge.radius.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
                smudgeColorBlend = std::clamp(
                    m_brushSettings.smudge.colorBlend.compute(
                        getInputValue(m_brushSettings.smudge.colorBlend.source, pressure, speed, tiltMag)),
                    0.0f,
                    1.0f);
                smudgeTransparency = std::clamp(
                    m_brushSettings.smudge.transparency.compute(
                        getInputValue(m_brushSettings.smudge.transparency.source, pressure, speed, tiltMag)),
                    -1.0f,
                    1.0f);
                smudgeBucket = std::clamp(
                    m_brushSettings.smudge.bucket.compute(
                        getInputValue(m_brushSettings.smudge.bucket.source, pressure, speed, tiltMag)),
                    0.0f,
                    255.0f);
            }
            strokeDirection = glm::vec2(std::cos(strokeAngle), std::sin(strokeAngle));
            if (glm::dot(strokeDirection, strokeDirection) < 1e-6f) {
                strokeDirection = glm::vec2(1.0f, 0.0f);
            } else {
                strokeDirection = glm::normalize(strokeDirection);
            }
        }

        // === Scatter from ScatterSettings ===
        glm::vec2 scatterOffset(0.0f);
        float scatterAmount = m_brushSettings.scatter.amount.compute(
            getInputValue(m_brushSettings.scatter.amount.source, pressure, speed, tiltMag));
        if (scatterAmount > 0.0f) {
            float scatterRange = finalSize * scatterAmount;
            float randX = Utilities::randomFloatSigned();
            float randY = Utilities::randomFloatSigned();
            if (m_brushSettings.scatter.axisX) {
                scatterOffset.x = randX * scatterRange;
            }
            if (m_brushSettings.scatter.axisY) {
                scatterOffset.y = randY * scatterRange;
            }
        }

        // Apply tilt to aspect ratio
        float tiltAspect = std::max(0.1f, std::cos(glm::radians(tiltMag)));
        float finalAspect = tiltAspect * dynamicRatio;

        // === Rotation ===
        float sensorAngle = 0.0f;
        switch (m_brushSettings.rotationMode) {
            case RotationMode::Random:
                sensorAngle = Utilities::randomFloat() * static_cast<float>(TWO_PI);
                break;
            case RotationMode::StrokeDirection:
                sensorAngle = strokeAngle;
                break;
            case RotationMode::DrawingAngle: {
                sensorAngle = strokeAngle;
                const float smoothSeconds = std::max(0.0f, m_brushSettings.rotationSmoothingSeconds);
                if (smoothSeconds > 0.0f && sourcePoint != nullptr) {
                    if (!m_hasSmoothedStrokeAngle || m_lastRotationSampleTime <= 0.0) {
                        m_smoothedStrokeAngle = sensorAngle;
                        m_hasSmoothedStrokeAngle = true;
                    } else {
                        const double dtSeconds = std::max(0.0, sourcePoint->timestamp - m_lastRotationSampleTime);
                        const float alpha = static_cast<float>(
                            1.0 - std::exp(-dtSeconds / static_cast<double>(smoothSeconds)));
                        m_smoothedStrokeAngle = filterAngleRadians(
                            m_smoothedStrokeAngle,
                            sensorAngle,
                            alpha);
                    }
                    m_lastRotationSampleTime = sourcePoint->timestamp;
                    sensorAngle = m_smoothedStrokeAngle;
                }
                break;
            }
            case RotationMode::Ascension:
                if (sourcePoint != nullptr &&
                    (sourcePoint->inputFlags & ENGINE_POINTER_INPUT_FLAG_HAS_ORIENTATION_RADIANS) != 0u) {
                    sensorAngle = sourcePoint->orientationRadians;
                } else {
                    sensorAngle = std::atan2(
                        glm::radians(sourcePoint ? sourcePoint->tilt.y : 0.0f),
                        glm::radians(sourcePoint ? sourcePoint->tilt.x : 0.0f));
                }
                break;
            case RotationMode::Fixed:
            default:
                break;
        }
        float baseRot = m_brushSettings.angle + sensorAngle;

        // Apply rotation dynamics
        float rotAmountInput = getInputValue(m_brushSettings.rotationAmount.source, pressure, speed, tiltMag);
        float rotMultiplier = m_brushSettings.rotationAmount.compute(rotAmountInput);
        baseRot *= rotMultiplier;

        // === Mirror calculation ===
        float flipH = 0.0f;
        float flipV = 0.0f;
        if (m_brushSettings.mirror.horizontalEnabled) {
            float mirrorProb = m_brushSettings.mirror.sensor.compute(
                getInputValue(m_brushSettings.mirror.sensor.source, pressure, speed, tiltMag));
            if (Utilities::randomFloat() < mirrorProb * 0.5f) {
                flipH = 1.0f;
            }
        }
        if (m_brushSettings.mirror.verticalEnabled) {
            float mirrorProb = m_brushSettings.mirror.sensor.compute(
                getInputValue(m_brushSettings.mirror.sensor.source, pressure, speed, tiltMag));
            if (Utilities::randomFloat() < mirrorProb * 0.5f) {
                flipV = 1.0f;
            }
        }

        // === Final stamp position with scatter ===
        glm::vec2 finalPos(position.x + scatterOffset.x, position.y + scatterOffset.y);
        const bool sweptSoftMask = usesSweptSoftMask();
        const glm::vec2 softSegmentStart = m_hasPreviousSoftMaskDab ? m_previousSoftMaskPos : finalPos;
        const float softSegmentStartSize = m_hasPreviousSoftMaskDab ? m_previousSoftMaskSize : finalSize;
        const float softSegmentStartOpacity = m_hasPreviousSoftMaskDab ? m_previousSoftMaskOpacity : finalOpacity;
        const float softSegmentStartFlow = m_hasPreviousSoftMaskDab ? m_previousSoftMaskFlow : finalFlow;
        if (m_brushSettings.type == BrushType::Smudge ||
            m_brushSettings.type == BrushType::Blur) {
            if (m_hasPreviousSmudgeDab) {
                previousDabOffset = m_previousSmudgeDabPos - finalPos;
            }
            m_previousSmudgeDabPos = finalPos;
            m_hasPreviousSmudgeDab = true;
        }

        // === Update dirty rect incrementally (avoids post-render loop) ===
        if (sweptSoftMask) {
            const float radius = std::max(softSegmentStartSize, finalSize) * 0.5f + 10.0f;
            m_dirtyMin = glm::min(m_dirtyMin, glm::min(softSegmentStart, finalPos) - radius);
            m_dirtyMax = glm::max(m_dirtyMax, glm::max(softSegmentStart, finalPos) + radius);
        } else {
            float radius = finalSize * 0.5f + 10.0f; // Padding for glow/sharpness
            m_dirtyMin = glm::min(m_dirtyMin, finalPos - radius);
            m_dirtyMax = glm::max(m_dirtyMax, finalPos + radius);
        }

        // === Calculate layer index for texture arrays ===
        float layerIndex = 0.0f;
        if (m_brushSettings.brushTextureArray && m_brushSettings.brushTextureArray->isValid()) {
            int layerCount = m_brushSettings.brushTextureArray->getLayerCount();
            if (m_brushSettings.gihDimensions.empty()) {
                // Fallback to single dimension (Legacy / Flat Texture Array)
                switch (m_brushSettings.layerSelection) {
                    case LayerSelectionMode::Random:
                        layerIndex = static_cast<float>(rand() % layerCount);
                        break;
                    case LayerSelectionMode::Incremental:
                        layerIndex = static_cast<float>(m_brushSettings.stampCounter % layerCount);
                        m_brushSettings.stampCounter++;
                        break;
                    case LayerSelectionMode::Pressure:
                        layerIndex = std::floor(pressure * (layerCount - 1));
                        break;
                    case LayerSelectionMode::Velocity:
                        layerIndex = std::floor(speed * (layerCount - 1));
                        break;
                    case LayerSelectionMode::Angular: {
                        float normalizedAngle = (strokeAngle + PI) / TWO_PI;
                        layerIndex = std::floor(normalizedAngle * (layerCount - 1));
                        break;
                    }
                }
                layerIndex = std::clamp(layerIndex, 0.0f, static_cast<float>(layerCount - 1));
            } else {
                // Multi-dimensional GIH Logic
                int finalIndex = 0;
                int stride = 1;

                if (m_brushSettings.dimensionCounters.size() != m_brushSettings.gihDimensions.size()) {
                    m_brushSettings.dimensionCounters.resize(m_brushSettings.gihDimensions.size(), 0);
                }

                for (int d = static_cast<int>(m_brushSettings.gihDimensions.size()) - 1; d >= 0; --d) {
                    const auto& dim = m_brushSettings.gihDimensions[d];
                    int rank = dim.rank;
                    if (rank <= 0) continue;

                    int dimIndex = 0;
                    switch (dim.selection) {
                        case LayerSelectionMode::Random:
                            dimIndex = rand() % rank;
                            break;
                        case LayerSelectionMode::Incremental:
                            dimIndex = m_brushSettings.dimensionCounters[d];
                            m_brushSettings.dimensionCounters[d] = (dimIndex + 1) % rank;
                            break;
                        case LayerSelectionMode::Pressure:
                            dimIndex = static_cast<int>(std::floor(pressure * (rank - 0.01f)));
                            break;
                        case LayerSelectionMode::Velocity:
                            dimIndex = static_cast<int>(std::floor(speed * (rank - 0.01f)));
                            break;
                        case LayerSelectionMode::Angular: {
                            float normalizedAngle = (strokeAngle + PI) / TWO_PI;
                            dimIndex = static_cast<int>(std::floor(normalizedAngle * (rank - 0.01f)));
                            break;
                        }
                    }
                    dimIndex = std::clamp(dimIndex, 0, rank - 1);
                    finalIndex += dimIndex * stride;
                    stride *= rank;
                }

                layerIndex = static_cast<float>(finalIndex);
                if (layerIndex >= layerCount) layerIndex = static_cast<float>(layerCount - 1);
            }
        }

        // === Masking brush data ===
        float maskLayerIndex = 0.0f;
        float maskScale = 1.0f;
        float maskRotation = 0.0f;

        if (m_brushSettings.maskingBrush.enabled) {
            if (m_brushSettings.maskingBrush.useMasterSize) {
                maskScale = m_brushSettings.maskingBrush.masterSizeCoeff;
            } else {
                maskScale = m_brushSettings.maskingBrush.maskSize.compute(
                    getInputValue(m_brushSettings.maskingBrush.maskSize.source, pressure, speed, tiltMag));
            }

            maskRotation = m_brushSettings.maskingBrush.maskAngle;
            if (m_brushSettings.maskingBrush.pressureRotation) {
                float maskRotInput = getInputValue(m_brushSettings.maskingBrush.maskRotation.source, pressure, speed, tiltMag);
                maskRotation += m_brushSettings.maskingBrush.maskRotation.compute(maskRotInput) * TWO_PI;
            }

            auto maskTexArray = m_brushSettings.maskingBrush.maskTextureArray;
            if (maskTexArray && maskTexArray->isValid()) {
                int maskLayerCount = maskTexArray->getLayerCount();
                if (maskLayerCount > 0) {
                    switch (m_brushSettings.maskingBrush.maskLayerSelection) {
                        case LayerSelectionMode::Random:
                            maskLayerIndex = static_cast<float>(rand() % maskLayerCount);
                            break;
                        case LayerSelectionMode::Incremental:
                            maskLayerIndex = static_cast<float>(m_brushSettings.stampCounter % maskLayerCount);
                            break;
                        case LayerSelectionMode::Pressure:
                            maskLayerIndex = std::floor(pressure * (maskLayerCount - 1));
                            break;
                        default:
                            maskLayerIndex = 0.0f;
                            break;
                    }
                    maskLayerIndex = std::clamp(maskLayerIndex, 0.0f, static_cast<float>(maskLayerCount - 1));
                }
            }
        }

        const std::uint16_t dabSeed = static_cast<std::uint16_t>(rand() & 0x3FFF);

        // === Conditional Single Storage ===
        // When fade-out is enabled: store ONLY to m_strokeStamps (will generate instance data in update())
        // When fade-out is disabled: store ONLY to m_instanceData (fast path, no duplication)
        if (m_needsFadeOut) {
            m_strokeStamps.push_back({
                finalPos,
                finalSize,
                finalFlow,
                finalOpacity,
                baseRot,
                finalAspect,
                layerIndex,
                flipH,
                flipV,
                maskLayerIndex,
                maskScale,
                maskRotation,
                paintColor,
                mixAmount,
                darkenAmount,
                smudgePickup,
                smudgeLength,
                smudgeRadius,
                smudgeColorBlend,
                smudgeTransparency,
                smudgeBucket,
                previousDabOffset,
                strokeDirection,
                dabSeed,
                distance
            });
        } else {
            if (sweptSoftMask) {
                Utilities::pushPackedSoftSegment(
                    m_instanceData,
                    softSegmentStart,
                    finalPos,
                    softSegmentStartSize,
                    finalSize,
                    softSegmentStartOpacity,
                    softSegmentStartFlow,
                    finalOpacity,
                    finalFlow);
            } else if (m_scratchStoresColor) {
                Utilities::pushPackedStamp(
                    m_instanceData,
                    finalPos, finalSize,
                    baseRot, maskRotation,
                    finalOpacity, finalFlow,
                    finalAspect, maskScale,
                    layerIndex, maskLayerIndex,
                    flipH, flipV,
                    paintColor,
                    mixAmount, darkenAmount,
                    smudgePickup, smudgeLength,
                    smudgeRadius, smudgeColorBlend,
                    strokeDirection,
                    previousDabOffset,
                    smudgeTransparency, smudgeBucket,
                    dabSeed);
            } else {
                Utilities::pushPackedCoverageStamp(
                    m_instanceData,
                    finalPos, finalSize,
                    baseRot, maskRotation,
                    finalOpacity, finalFlow,
                    finalAspect, maskScale,
                    layerIndex, maskLayerIndex,
                    flipH, flipV,
                    dabSeed);
            }
        }

        if (sweptSoftMask) {
            m_previousSoftMaskPos = finalPos;
            m_previousSoftMaskSize = finalSize;
            m_previousSoftMaskOpacity = finalOpacity;
            m_previousSoftMaskFlow = finalFlow;
            m_hasPreviousSoftMaskDab = true;
        }

        return finalSize;
    }

    void Canvas::continueStroke(const StrokePoint& point, float dt)
    {
        if (!m_isDrawing) {
            return;
        }

        if (m_brushSettings.precision.useWeightedSmoothing) {
            // Weighted Moving Average (WMA) Stabilizer
            m_inputHistory.push_back(point);
            if (m_inputHistory.size() > 10) { // Keep last 10 points
                m_inputHistory.pop_front();
            }

            glm::vec2 weightedPos(0.0f);
            float totalWeight = 0.0f;
            float currentWeight = 1.0f;
            float decay = 0.8f; // Tunable decay factor

            // Iterate backwards (most recent points have highest weight)
            for (auto it = m_inputHistory.rbegin(); it != m_inputHistory.rend(); ++it) {
                weightedPos += it->position * currentWeight;
                totalWeight += currentWeight;
                currentWeight *= decay;
            }

            m_filteredPos = weightedPos / totalWeight;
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
            const float sampleDistance = glm::distance(m_filteredPos, point.position);
            adjustedAlpha = computeSampleSpacingAlpha(adjustedAlpha, sampleDistance, brushSize);

            m_filteredPos = glm::mix(m_filteredPos, point.position, adjustedAlpha);
        }

        StrokePoint p = point;
        p.position = m_filteredPos;

        // === Precision: Limit Pressure Delta ===
        if (m_brushSettings.precision.maxPressureDelta < 1.0f && !m_currentStroke.empty()) {
            float lastPressure = m_currentStroke.back().pressure;
            float delta = p.pressure - lastPressure;
            float maxDelta = m_brushSettings.precision.maxPressureDelta;
            
            // Allow larger jumps if maxDelta is high, smooth more if low
            // Here we clamp per-event change
            if (std::abs(delta) > maxDelta) {
                p.pressure = lastPressure + glm::clamp(delta, -maxDelta, maxDelta);
            }
        }

        if (!m_currentStroke.empty()) {
            const float moveDistance = glm::distance(m_currentStroke.back().position, p.position);
            if (moveDistance > 0.01f) {
                m_hasMovementSinceTimedDab = true;
            }
        }
        m_currentStroke.push_back(p);

        // Store for airbrush mode
        m_lastStrokePoint = p;
    }

    void Canvas::update()
    {
        if (!m_isDrawing || m_currentStroke.empty() || !isValid()) {
            return;
        }

        // Reserve memory to prevent stuttering from reallocations
        // Packed coverage or color/smudge stamp words, typical stroke = 200 stamps.
        constexpr size_t TYPICAL_STROKE_STAMPS = 200;
        const std::size_t reserveWordsPerStamp = usesSweptSoftMask()
            ? PACKED_SOFT_SEGMENT_SIZE
            : (m_scratchStoresColor ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
        if (m_instanceData.capacity() < TYPICAL_STROKE_STAMPS * reserveWordsPerStamp) {
            m_instanceData.reserve(TYPICAL_STROKE_STAMPS * reserveWordsPerStamp);
        }

        if (m_lastDrawnIndex >= m_currentStroke.size()) {
            return;
        }

        m_instanceData.clear();

        // === Airbrush Mode: Emit extra stamps when stationary ===
        if ((m_brushSettings.airbrush.enabled || m_brushSettings.dabsPerSecond > 0.0f) &&
            m_currentStroke.size() > 0) {
            updateAirbrush(m_lastStrokePoint.timestamp);
        }

        // First point stamp handling
        if (m_lastDrawnIndex == 0 && !m_currentStroke.empty()) {
            if (m_firstStampDeferred) {
                // Wait for 3+ points to get accurate direction using Catmull-Rom tangent
                // This matches how subsequent stamps calculate their direction
                if (m_currentStroke.size() >= 3) {
                    // Use Catmull-Rom tangent at t=0 for consistency with rest of stroke
                    const auto& p0 = m_currentStroke[0];
                    const auto& p2 = m_currentStroke[1];
                    glm::vec2 tangent = 0.5f * (p2.position - p0.position);
                    
                    // If tangent is too small, use direction to next point as fallback
                    if (glm::length(tangent) < 0.5f) {
                        tangent = p2.position - p0.position;
                    }
                    
                    if (glm::length(tangent) > 0.5f) {
                        float strokeAngle = std::atan2(tangent.y, tangent.x);
                        
                        float currentSpeed = 0.0f;
                        if (m_currentStroke.size() > 1) {
                            currentSpeed = normalizeSpeed(calculateSpeed(m_currentStroke[0], m_currentStroke[1]));
                        }
                        
                        emitStamp(m_deferredFirstPoint.position, m_deferredFirstPoint.pressure, currentSpeed, glm::length(m_deferredFirstPoint.tilt), 0.0f, strokeAngle, &m_deferredFirstPoint);
                        m_firstStampDeferred = false;
                    }
                }
                else if (m_currentStroke.size() >= 2) {
                    // Fallback for 2 points: check if we have enough distance
                    glm::vec2 direction = m_currentStroke[1].position - m_currentStroke[0].position;
                    float dist = glm::length(direction);
                    // Require more distance for accuracy when we only have 2 points
                    if (dist > 5.0f) {
                        float strokeAngle = std::atan2(direction.y, direction.x);
                        
                        float currentSpeed = normalizeSpeed(calculateSpeed(m_currentStroke[0], m_currentStroke[1]));
                        
                        emitStamp(m_deferredFirstPoint.position, m_deferredFirstPoint.pressure, currentSpeed, glm::length(m_deferredFirstPoint.tilt), 0.0f, strokeAngle, &m_deferredFirstPoint);
                        m_firstStampDeferred = false;
                    }
                }
                if (m_firstStampDeferred && m_finishingStroke) {
                    glm::vec2 direction(1.0f, 0.0f);
                    float currentSpeed = 0.0f;
                    if (m_currentStroke.size() >= 2) {
                        direction = m_currentStroke[1].position - m_currentStroke[0].position;
                        currentSpeed = normalizeSpeed(calculateSpeed(m_currentStroke[0], m_currentStroke[1]));
                    }
                    if (glm::length(direction) < 0.5f) {
                        direction = glm::vec2(1.0f, 0.0f);
                    }
                    float strokeAngle = std::atan2(direction.y, direction.x);
                    emitStamp(m_deferredFirstPoint.position, m_deferredFirstPoint.pressure, currentSpeed, glm::length(m_deferredFirstPoint.tilt), 0.0f, strokeAngle, &m_deferredFirstPoint);
                    m_firstStampDeferred = false;
                }
            } else {
                // Not deferred - render immediately (non-StrokeDirection modes)
                const auto& p = m_currentStroke[0];
                float currentSpeed = 0.0f;
                if (m_currentStroke.size() > 1) {
                    currentSpeed = normalizeSpeed(calculateSpeed(m_currentStroke[0], m_currentStroke[1]));
                }
                emitStamp(p.position, p.pressure, currentSpeed, glm::length(p.tilt), 0.0f, 0.0f, &p);
            }
        }

        size_t strokeSize = m_currentStroke.size();
        size_t startIndex = (m_lastDrawnIndex == 0) ? 0 : m_lastDrawnIndex - 1;

        size_t limit = strokeSize - 1;
        if (m_isDrawing && !m_finishingStroke && strokeSize > 2) {
            limit = strokeSize - 2;
        }

        bool skipSegments = false;
        if (limit <= startIndex) {
            const bool hasPendingStampData =
                !m_instanceData.empty() ||
                (m_needsFadeOut && m_lastRenderedStamp < m_strokeStamps.size());
            if (!hasPendingStampData) {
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

            const auto& p0 = m_currentStroke[i0];
            const auto& p1 = m_currentStroke[i1];
            const auto& p2 = m_currentStroke[i2];
            const auto& p3 = m_currentStroke[i3];

            // Horner's Method Coefficients for Catmull-Rom Spline
            glm::vec2 A = 0.5f * (-p0.position + 3.0f * p1.position - 3.0f * p2.position + p3.position);
            glm::vec2 B = 0.5f * (2.0f * p0.position - 5.0f * p1.position + 4.0f * p2.position - p3.position);
            glm::vec2 C = 0.5f * (p2.position - p0.position);
            glm::vec2 D = p1.position;

            // Pre-calculate Pressure Delta for linear interpolation
            float startPressure = p1.pressure;
            float endPressure = p2.pressure;

            // Interpolate Tilt
            glm::vec2 startTilt = p1.tilt;
            glm::vec2 endTilt = p2.tilt;

            float deltaPressure = endPressure - startPressure;
            float segmentLength = glm::distance(p1.position, p2.position);

            // Use Centered Differences for smoother speed estimation
            float speed1 = normalizeSpeed(calculateSpeed(p0, p2));
            float speed2 = normalizeSpeed(calculateSpeed(p1, p3));

            // Avoid division by zero on degenerate segments
            if (segmentLength < 0.0001f) continue;

            // Track distance from stroke start at beginning of this segment
            float segmentStartDistance = m_strokeTotalDistance;

            // Dynamic Spacing: Calculate initial spacing based on input
            float startSizeVal = m_brushSettings.size.compute(
                getInputValue(m_brushSettings.size.source, startPressure, speed1, glm::length(startTilt)));
            float spacingInput = getInputValue(m_brushSettings.spacing.source, startPressure, speed1, 0.0f);
            float spacingValue = m_brushSettings.spacing.compute(spacingInput);
            float currentSpacing = computeMovementSpacingPx(
                spacingValue,
                m_brushSettings.size.baseValue,
                startSizeVal,
                m_brushSettings.dabsPerBasicRadius,
                m_brushSettings.dabsPerActualRadius,
                1.0f);

            float invSegmentLength = 1.0f / segmentLength;
            float d = currentSpacing - m_distanceRemainder;

            float lastD = -m_distanceRemainder;

            if (m_brushSettings.dabsPerSecond > 0.0f && p2.timestamp > p1.timestamp) {
                const double interval = 1.0 / static_cast<double>(m_brushSettings.dabsPerSecond);
                if (m_nextTimedDabTime <= 0.0) {
                    m_nextTimedDabTime = p1.timestamp + interval;
                }

                while (m_nextTimedDabTime <= p2.timestamp) {
                    if (m_nextTimedDabTime < p1.timestamp) {
                        m_nextTimedDabTime += interval;
                        continue;
                    }

                    const float timedT = static_cast<float>(
                        (m_nextTimedDabTime - p1.timestamp) / (p2.timestamp - p1.timestamp));
                    const float clampedTimedT = std::clamp(timedT, 0.0f, 1.0f);
                    glm::vec2 timedPos = ((A * clampedTimedT + B) * clampedTimedT + C) * clampedTimedT + D;
                    const float timedPressure = startPressure + deltaPressure * clampedTimedT;
                    const float timedSpeed = glm::mix(speed1, speed2, clampedTimedT);
                    const glm::vec2 timedTangent =
                        3.0f * A * clampedTimedT * clampedTimedT + 2.0f * B * clampedTimedT + C;
                    const float timedAngle = std::atan2(timedTangent.y, timedTangent.x);
                    const glm::vec2 timedTilt = glm::mix(startTilt, endTilt, clampedTimedT);
                    const float timedTiltMag = glm::length(timedTilt);
                    const float timedOrientation =
                        glm::mix(p1.orientationRadians, p2.orientationRadians, clampedTimedT);
                    const float timedTiltRadians =
                        glm::mix(p1.tiltRadians, p2.tiltRadians, clampedTimedT);
                    const std::uint32_t timedFlags = p1.inputFlags | p2.inputFlags;
                    StrokePoint timedPoint(
                        timedPos,
                        timedPressure,
                        timedTilt,
                        timedOrientation,
                        timedTiltRadians,
                        timedFlags,
                        p1.timestamp +
                            (p2.timestamp - p1.timestamp) * static_cast<double>(clampedTimedT));
                    const float timedDistance =
                        segmentStartDistance + segmentLength * clampedTimedT;

                    emitStamp(
                        timedPos,
                        timedPressure,
                        timedSpeed,
                        timedTiltMag,
                        timedDistance,
                        timedAngle,
                        &timedPoint);
                    m_lastAirbrushTime = m_nextTimedDabTime;
                    m_nextTimedDabTime += interval;
                    m_hasMovementSinceTimedDab = false;
                }
            }

            while (d <= segmentLength) {
                float t = d * invSegmentLength;

                // Horner's Method Polynomial Eval
                // ((A*t + B)*t + C)*t + D
                glm::vec2 pos = ((A * t + B) * t + C) * t + D;

                // Compute inputs at 't'
                float pressure = startPressure + deltaPressure * t;

                // Interpolate speed along segment
                float rawSpeedT = glm::mix(speed1, speed2, t);
                
                float adaptiveAlpha = 0.5f;
                if (m_brushSettings.precision.autoSmoothing) {
                    // Adaptive Smoothing
                    // Calculate how much the speed is changing relative to the current smoothed average
                    float speedDelta = std::abs(rawSpeedT - m_smoothedSpeed);
                    float responsiveness = glm::clamp(speedDelta / 0.2f, 0.0f, 1.0f); // Normalize delta

                    // Reduced max alpha from 0.6 to 0.45 to filter out more noise on mobile
                    adaptiveAlpha = glm::mix(0.04f, 0.45f, responsiveness);
                }
                
                // Apply EMA
                m_smoothedSpeed = glm::mix(m_smoothedSpeed, rawSpeedT, adaptiveAlpha);
                float currentSpeedT = m_smoothedSpeed;

                // Calculate spline tangent at 't' for StrokeDirection rotation
                // Derivative of Catmull-Rom: dP/dt = 3At² + 2Bt + C
                glm::vec2 tangent = 3.0f * A * t * t + 2.0f * B * t + C;
                float tangentAngle = std::atan2(tangent.y, tangent.x);

                glm::vec2 tilt = glm::mix(startTilt, endTilt, t);
                float tiltMag = glm::length(tilt);
                const float orientation = glm::mix(p1.orientationRadians, p2.orientationRadians, t);
                const float tiltRadians = glm::mix(p1.tiltRadians, p2.tiltRadians, t);
                const std::uint32_t inputFlags = p1.inputFlags | p2.inputFlags;
                const double sampleTimestamp =
                    p1.timestamp + (p2.timestamp - p1.timestamp) * static_cast<double>(t);
                StrokePoint samplePoint(
                    pos,
                    pressure,
                    tilt,
                    orientation,
                    tiltRadians,
                    inputFlags,
                    sampleTimestamp);

                // Calculate distance from stroke start for this stamp
                float stampDistance = segmentStartDistance + d;

                // Calculate curvature at this point for adaptive spacing
                float curvature = computeCurvature(A, B, C, t);
                float finalSize = emitStamp(pos, pressure, currentSpeedT, tiltMag, stampDistance, tangentAngle, &samplePoint);
                
                // Apply curvature-based spacing reduction for elongated brushes
                // This prevents banding on tight turns by placing more stamps on curves
                float curvatureSpacingFactor = computeCurvatureSpacingFactor(
                    curvature, 
                    finalSize, 
                    m_brushSettings.ratio.baseValue
                );

                // Update spacing for the next dot based on current input and curvature
                float stampSpacingInput = getInputValue(m_brushSettings.spacing.source, pressure, currentSpeedT, tiltMag);
                float stampSpacingValue = m_brushSettings.spacing.compute(stampSpacingInput);
                currentSpacing = computeMovementSpacingPx(
                    stampSpacingValue,
                    m_brushSettings.size.baseValue,
                    finalSize,
                    m_brushSettings.dabsPerBasicRadius,
                    m_brushSettings.dabsPerActualRadius,
                    curvatureSpacingFactor);

                lastD = d;
                d += currentSpacing;
            }

            // Store how much "unused" distance is left on this segment to carry over to the next
            m_distanceRemainder = segmentLength - lastD;

            // Accumulate total stroke distance
            m_strokeTotalDistance += segmentLength;
            }
        }
        // === Fade-out mode: Generate packed instance data from strokeStamps ===
        if (m_needsFadeOut && m_lastRenderedStamp < m_strokeStamps.size()) {
            for (size_t i = m_lastRenderedStamp; i < m_strokeStamps.size(); ++i) {
                const auto& s = m_strokeStamps[i];
                if (usesSweptSoftMask()) {
                    const auto& start = (i > 0) ? m_strokeStamps[i - 1] : s;
                    Utilities::pushPackedSoftSegment(
                        m_instanceData,
                        start.position,
                        s.position,
                        start.size,
                        s.size,
                        start.opacity,
                        start.flow,
                        s.opacity,
                        s.flow);
                } else if (m_scratchStoresColor) {
                    Utilities::pushPackedStamp(m_instanceData,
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
                    Utilities::pushPackedCoverageStamp(m_instanceData,
                        s.position, s.size,
                        s.rotation, s.maskRotation,
                        s.opacity, s.flow,
                        s.aspect, s.maskScale,
                        s.layerIndex, s.maskLayerIndex,
                        s.flipH, s.flipV,
                        s.seed);
                }
            }
            m_lastRenderedStamp = m_strokeStamps.size();
        }

        const bool sweptSoftMask = usesSweptSoftMask();
        const bool commitSweptSoftMaskBatch = sweptSoftMask && !m_needsFadeOut;
        const std::size_t wordsPerStamp = sweptSoftMask
            ? PACKED_SOFT_SEGMENT_SIZE
            : (m_scratchStoresColor ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
        int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

        if (totalInstances > 0) {
            m_scratch->bind();

            // Use incremental dirty rect (calculated in emitStamp) instead of post-render loop
            int scX = std::max(0, static_cast<int>(std::floor(m_dirtyMin.x)));
            int scY = std::max(0, static_cast<int>(std::floor(m_dirtyMin.y)));
            int scW = std::min(m_width - scX, static_cast<int>(std::ceil(m_dirtyMax.x - m_dirtyMin.x)));
            int scH = std::min(m_height - scY, static_cast<int>(std::ceil(m_dirtyMax.y - m_dirtyMin.y)));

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

                    clearScratchRect(stampScX, stampScY, stampScW, stampScH);
                    if (m_brushSettings.type == BrushType::Smudge &&
                        m_brushSettings.smudge.mode == SmudgeMode::MyPaintClassic) {
                        updateMyPaintSmudgeBucket(stampData);
                        m_scratch->bind();
                    }
                    renderBrushInstances(stampData, wordsPerStamp, 1, m_projection);
                    if (liveCanvasSamplingBrush) {
                        compositeScratchOverLive(stampScX, stampScY, stampScW, stampScH);
                    } else {
                        compositeToCanvas(stampScX, stampScY, stampScW, stampScH);
                    }
                }
            } else {
                if (sweptSoftMask) {
                    renderSoftMaskSegments(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection);
                } else {
                    renderBrushInstances(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection);
                }
                compositeToCanvas(scX, scY, scW, scH);

                if (commitSweptSoftMaskBatch && scW > 0 && scH > 0) {
                    const int glY = m_height - scY - scH;
                    m_workDest->bind(false, GL_READ_FRAMEBUFFER);
                    m_cleanSource->bind(false, GL_DRAW_FRAMEBUFFER);
                    glBlitFramebuffer(
                        scX, glY, scX + scW, glY + scH,
                        scX, glY, scX + scW, glY + scH,
                        GL_COLOR_BUFFER_BIT,
                        GL_NEAREST);

                    clearScratchRect(scX, scY, scW, scH);
                    m_dirtyMin = glm::vec2(static_cast<float>(m_width), static_cast<float>(m_height));
                    m_dirtyMax = glm::vec2(0.0f, 0.0f);
                }
            }

            Framebuffer::bindDefault();
        }

        m_lastDrawnIndex = limit + 1;
    }

    void Canvas::endStroke()
    {
        if (!m_isDrawing) return;

        m_finishingStroke = true;
        update(); // Process any remaining points
        m_finishingStroke = false;

        // Apply retroactive end fade if Force Fade Out is enabled
        bool needsSizeFade = m_brushSettings.sizeFade.forceFadeOut && 
                              std::abs(m_brushSettings.sizeFade.end - 1.0f) > 0.001f;
        bool needsOpacityFade = m_brushSettings.opacityFade.forceFadeOut && 
                                 std::abs(m_brushSettings.opacityFade.end - 1.0f) > 0.001f;

        if (m_needsFadeOut && (needsSizeFade || needsOpacityFade) && !m_strokeStamps.empty()) {
            float totalDistance = m_strokeTotalDistance;

            m_scratch->clear(0, 0, 0, 0);
            m_scratch->bind();

            // Rebuild packed instance data with end fade applied
            m_instanceData.clear();
            const bool sweptSoftMask = usesSweptSoftMask();
            const std::size_t reserveWordsPerStamp = sweptSoftMask
                ? PACKED_SOFT_SEGMENT_SIZE
                : (m_scratchStoresColor ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
            m_instanceData.reserve(m_strokeStamps.size() * reserveWordsPerStamp);

            // Use base brush size for proportional fade zone calculation
            float brushBaseSize = m_brushSettings.size.baseValue;
            bool hasPreviousSoftSegment = false;
            glm::vec2 previousSoftPos(0.0f);
            float previousSoftSize = 1.0f;
            float previousSoftOpacity = 1.0f;
            float previousSoftFlow = 1.0f;
            
            for (const auto& stamp : m_strokeStamps) {
                // Compute end fade multipliers
                float sizeFadeMult = needsSizeFade 
                    ? computeEndFadeMultiplier(stamp.distance, totalDistance, m_brushSettings.sizeFade, brushBaseSize) 
                    : 1.0f;
                float opacityFadeMult = needsOpacityFade 
                    ? computeEndFadeMultiplier(stamp.distance, totalDistance, m_brushSettings.opacityFade, brushBaseSize) 
                    : 1.0f;
                const float fadedSize = stamp.size * sizeFadeMult;
                const float fadedOpacity = stamp.opacity * opacityFadeMult;

                if (sweptSoftMask) {
                    Utilities::pushPackedSoftSegment(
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
                } else if (m_scratchStoresColor) {
                    Utilities::pushPackedStamp(m_instanceData,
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
                    Utilities::pushPackedCoverageStamp(m_instanceData,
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
                : (m_scratchStoresColor ? PACKED_STAMP_SIZE : PACKED_COVERAGE_STAMP_SIZE);
            int totalInstances = static_cast<int>(m_instanceData.size() / wordsPerStamp);

            if (totalInstances > 0) {
                // Ensure proper state for re-rendering from scratch
                setupBrushBlendState();
                glDisable(GL_SCISSOR_TEST);

                if (sweptSoftMask) {
                    renderSoftMaskSegments(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection);
                } else {
                    renderBrushInstances(
                        m_instanceData.data(),
                        m_instanceData.size(),
                        totalInstances,
                        m_projection);
                }

                // Full canvas composite (no scissor)
                compositeToCanvas(0, 0, 0, 0);
            }
        }

        m_isDrawing = false;

        std::swap(m_cleanSource, m_workDest);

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

        // Reassign flip-flop pointers (resources already recreated by GLResourceManager)
        m_cleanSource = m_bufferA.get();
        m_workDest = m_bufferB.get();
        m_smudgeStateRead = m_smudgeStateA.get();
        m_smudgeStateWrite = m_smudgeStateB.get();

        // Rebind UBOs to shaders (uniform block bindings reset on shader recreate)
        bindShaderUBOs();
        updateUBO();
        m_lastBrushDrawShader = nullptr;

        // Restore canvas content from backup
        if (m_backupValid && !m_backupPixels.empty()) {
            ENGINE_LOG("Canvas::onResourcesRecreated - Restoring content from backup (%zu floats)...", m_backupPixels.size());
            
            if (m_cleanSource && m_cleanSource->getColorTexture()) {
                m_cleanSource->getColorTexture()->update(m_backupPixels.data(), 0, 0, m_width, m_height);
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

    bool Canvas::saveToFile(const std::string& filename)
    {
        if (!isValid()) return false;

        const Texture2D* texture = m_cleanSource ? m_cleanSource->getColorTexture() : nullptr;
        if (!texture || !texture->isValid()) {
            ENGINE_LOG("Canvas::saveToFile - No valid canvas texture to read");
            return false;
        }

        std::vector<float> linearPixels = readLinearCanvasPixels(m_cleanSource, m_width, m_height);
        if (linearPixels.empty()) {
            ENGINE_LOG("Canvas::saveToFile - Texture readback failed");
            return false;
        }
        std::vector<unsigned char> pixels = linearFloatsToSrgbBytes(linearPixels.data(), m_width, m_height);

        if (!Utilities::WritePNG(filename.c_str(), pixels.data(), m_width, m_height, 4, true)) {
            ENGINE_LOG("Failed to write image to %s", filename.c_str());
            return false;
        }

        ENGINE_LOG("Saved canvas to %s", filename.c_str());
        return true;
    }

    bool Canvas::loadFromFile(const std::string& filename)
    {
        int w, h, c;
        stbi_set_flip_vertically_on_load(true);
        unsigned char* data = stbi_load(filename.c_str(), &w, &h, &c, 4); // Force 4 channels (RGBA)

        if (!data) {
            ENGINE_LOG("Failed to load image from %s", filename.c_str());
            return false;
        }

        // Resize canvas to match image dimensions
        // This also recreates the framebuffer and clears it
        if (!initialize(w, h)) {
            stbi_image_free(data);
            return false;
        }

        std::vector<float> linearPixels = srgbBytesToLinearFloats(data, w, h);
        m_cleanSource->getColorTexture()->update(linearPixels.data(), 0, 0, w, h);

        stbi_image_free(data);
        ENGINE_LOG("Loaded canvas from %s", filename.c_str());
        return true;
    }

    std::shared_ptr<Texture2D> Canvas::getBrushTexture(const std::string& path)
    {
        if (path.empty()) return nullptr;

        // Load new texture
        std::vector<std::uint8_t> out;
        if (Utilities::LoadFile(path.c_str(), out)) {
            int w, h, channels;
            std::uint8_t* data = stbi_load_from_memory(out.data(), out.size(), &w, &h, &channels, 0);

            if (data) {

                GLenum internalFormat = GL_RGB8;
                GLenum format = GL_RGB;
                if (channels == 1)
                {
                    format = GL_RED;
                    internalFormat = GL_R8;
                }
                else if (channels == 3)
                {
                    format = GL_RGB;
                    internalFormat = GL_RGB8;
                }
                else if (channels == 4)
                {
                    format = GL_RGBA;
                    internalFormat = GL_RGBA8;
                }

                auto texture = std::make_shared<Texture2D>();
                if (texture->create(std::filesystem::path(path).stem().generic_string(), w, h, data, internalFormat, format, GL_UNSIGNED_BYTE, true)) {
                    texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);

                    stbi_image_free(data);

                    return texture;
                }
                stbi_image_free(data);
            }
        }

        ENGINE_LOG("Failed to load brush texture: %s", path.c_str());
        return nullptr;
    }

    void Canvas::loadTextureFromURI(const std::string& uriString, bool isMask)
    {
        AssetURI uri = AssetURI::parse(uriString);
        if (!uri.isValid()) {
            ENGINE_LOG("Invalid texture URI: %s", uriString.c_str());
            return;
        }

        // Resolve URI to local filesystem path
        std::string resolvedPath = AssetResolver::instance().resolve(uri);
        if (resolvedPath.empty()) {
            ENGINE_LOG("Failed to resolve texture URI: %s", uriString.c_str());
            return;
        }

        // Check format extensions
        bool isGIH = resolvedPath.size() >= 4 && 
                     resolvedPath.substr(resolvedPath.size() - 4) == ".gih";
        bool isABTT = resolvedPath.size() >= 5 && 
                      resolvedPath.substr(resolvedPath.size() - 5) == ".abtt";

        if (isGIH || isABTT) {
            // Load as Animated Brush Tip (GIH or ABTT)
            auto result = AnimatedBrushTipLoader::load(resolvedPath);
            if (result) {
                if (isMask) {
                    m_brushSettings.maskingBrush.maskTextureArray = result->textureArray;
                    m_brushSettings.maskingBrush.maskLayerSelection = result->selectionMode;
                } else {
                    m_brushSettings.brushTextureArray = result->textureArray;
                    m_brushSettings.layerSelection = result->selectionMode;
                    m_brushSettings.gihDimensions = result->dimensions;
                    m_brushSettings.textureLayout.width = result->cellWidth;
                    m_brushSettings.textureLayout.height = result->cellHeight;
                    m_brushSettings.textureLayout.layers = result->cellCount;
                }
                ENGINE_LOG("Loaded animated brush tip from URI: %s (%d layers)", 
                        uriString.c_str(), result->cellCount);
            } else {
                ENGINE_LOG("Failed to load animated brush tip from URI: %s", uriString.c_str());
            }
        } else {
            // Load as single texture (PNG)
            auto texture = getBrushTexture(resolvedPath);
            if (texture) {
                if (isMask) {
                    m_brushSettings.maskingBrush.maskTexture = texture;
                } else {
                    m_brushSettings.brushTexture = texture;
                }
                ENGINE_LOG("Loaded texture from URI: %s", uriString.c_str());
            }
        }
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

        const glm::vec4 previousColor = m_brushSettings.color;
        m_brushSettings = *brush;
        m_brushSettings.color = previousColor;

        // Resolve textures via URIs
        if (!m_brushSettings.brushTipURI.empty()) {
            loadTextureFromURI(m_brushSettings.brushTipURI, false);
        }

        if (!m_brushSettings.maskURI.empty()) {
            loadTextureFromURI(m_brushSettings.maskURI, true);
        }

        updateUBO();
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

        const glm::vec4 previousColor = m_brushSettings.color;
        m_brushSettings = *brush;
        m_brushSettings.color = previousColor;

        // Resolve textures via URIs
        if (!m_brushSettings.brushTipURI.empty()) {
            loadTextureFromURI(m_brushSettings.brushTipURI, false);
        }

        if (!m_brushSettings.maskURI.empty()) {
            loadTextureFromURI(m_brushSettings.maskURI, true);
        }

        updateUBO();
        ENGINE_LOG("Loaded brush preset: %s (%zu bytes)", m_brushSettings.name.c_str(), size);
        return 0;
    }

    int Canvas::applyBrushSettings(const BrushSettings& settings)
    {
        const std::string previousBrushTipUri = m_brushSettings.brushTipURI;
        const std::string previousMaskUri = m_brushSettings.maskURI;
        auto previousBrushTexture = m_brushSettings.brushTexture;
        auto previousBrushTextureArray = m_brushSettings.brushTextureArray;
        auto previousLayerSelection = m_brushSettings.layerSelection;
        auto previousGihDimensions = m_brushSettings.gihDimensions;
        auto previousDimensionCounters = m_brushSettings.dimensionCounters;
        auto previousTextureLayout = m_brushSettings.textureLayout;
        const int previousStampCounter = m_brushSettings.stampCounter;
        auto previousMaskTexture = m_brushSettings.maskingBrush.maskTexture;
        auto previousMaskTextureArray = m_brushSettings.maskingBrush.maskTextureArray;
        auto previousMaskLayerSelection = m_brushSettings.maskingBrush.maskLayerSelection;

        m_brushSettings = settings;

        if (m_brushSettings.brushTipURI.empty()) {
            m_brushSettings.brushTexture.reset();
            m_brushSettings.brushTextureArray.reset();
            m_brushSettings.gihDimensions.clear();
            m_brushSettings.dimensionCounters.clear();
            m_brushSettings.textureLayout = {};
            m_brushSettings.stampCounter = 0;
        } else if (m_brushSettings.brushTipURI == previousBrushTipUri &&
                   (previousBrushTexture || previousBrushTextureArray)) {
            m_brushSettings.brushTexture = std::move(previousBrushTexture);
            m_brushSettings.brushTextureArray = std::move(previousBrushTextureArray);
            m_brushSettings.layerSelection = previousLayerSelection;
            m_brushSettings.gihDimensions = std::move(previousGihDimensions);
            m_brushSettings.dimensionCounters = std::move(previousDimensionCounters);
            m_brushSettings.textureLayout = previousTextureLayout;
            m_brushSettings.stampCounter = previousStampCounter;
        } else {
            loadTextureFromURI(m_brushSettings.brushTipURI, false);
        }

        if (m_brushSettings.maskURI.empty()) {
            m_brushSettings.maskingBrush.maskTexture.reset();
            m_brushSettings.maskingBrush.maskTextureArray.reset();
        } else if (m_brushSettings.maskURI == previousMaskUri &&
                   (previousMaskTexture || previousMaskTextureArray)) {
            m_brushSettings.maskingBrush.maskTexture = std::move(previousMaskTexture);
            m_brushSettings.maskingBrush.maskTextureArray = std::move(previousMaskTextureArray);
            m_brushSettings.maskingBrush.maskLayerSelection = previousMaskLayerSelection;
        } else {
            loadTextureFromURI(m_brushSettings.maskURI, true);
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
        loadTextureFromURI(m_brushSettings.brushTipURI, false);
        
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
        loadTextureFromURI(m_brushSettings.brushTipURI, false);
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
        loadTextureFromURI(m_brushSettings.brushTipURI, false);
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
        m_brushSettings.hardness = ParameterSettings(0.65f, InputSource::Constant);
        m_brushSettings.ratio = ParameterSettings(0.25f, InputSource::Constant);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::StrokeDirection;
        m_brushSettings.smoothing = 0.62f;
        m_brushSettings.spacing = ParameterSettings(0.02f, InputSource::Constant);
        m_brushSettings.precision.autoSmoothing = true;
        saveBrushPreset("Simple Marker");

        m_brushSettings = BrushSettings();
        m_brushSettings.name = "Medium Marker";
        m_brushSettings.type = BrushType::Smudge;
        m_brushSettings.size = ParameterSettings(20.2f, InputSource::Constant);
        m_brushSettings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.flow = ParameterSettings(0.8f, InputSource::Pressure);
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
        m_brushSettings.ratio.curve.addPoint(1.0f, 0.25f);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::DrawingAngle;
        m_brushSettings.rotationSmoothingSeconds = 0.08f;
        m_brushSettings.smoothing = 0.52f;
        m_brushSettings.spacing = ParameterSettings(0.0f, InputSource::Constant);
        m_brushSettings.dabsPerBasicRadius = 1.9f;
        m_brushSettings.dabsPerSecond = 8.0f;
        m_brushSettings.smudge.pickup = ParameterSettings(0.9f, InputSource::Constant);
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
        m_brushSettings.hardness = ParameterSettings(0.35f, InputSource::Constant);
        m_brushSettings.softness = ParameterSettings(1.0f, InputSource::Constant);
        m_brushSettings.sharpnessThreshold = 4.0f;
        m_brushSettings.dabShape = DabShape::Rect;
        m_brushSettings.hfade = 0.9f;
        m_brushSettings.vfade = 0.9f;
        m_brushSettings.ratio = ParameterSettings(0.5f, InputSource::Constant);
        m_brushSettings.angle = 1.5708f;
        m_brushSettings.rotationMode = RotationMode::Ascension;
        m_brushSettings.smoothing = 0.58f;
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
        if (!m_cleanSource || !m_cleanSource->isValid()) {
            ENGINE_LOG("Canvas::backup - No valid source to backup from");
            return;
        }

        const Texture2D* texture = m_cleanSource->getColorTexture();
        if (!texture || !texture->isValid()) {
            ENGINE_LOG("Canvas::backup - No valid canvas texture to read");
            return;
        }

        m_backupPixels = readLinearCanvasPixels(m_cleanSource, m_width, m_height);
        if (m_backupPixels.empty()) {
            ENGINE_LOG("Canvas::backup - Texture readback failed, backup may be invalid");
            return;
        }

        m_backupValid = true;
        ENGINE_LOG("Canvas backed up to RAM (%zu floats)", m_backupPixels.size());
    }
} // namespace AnimationAPP
