#pragma once
#include <glm.hpp>
#include <string>
#include <vector>
#include <cmath>
#include <memory>
#include <nlohmann/json.hpp>
#include "parameter_curve.h"

namespace AnimationAPP {

    enum class BlendMode : int {
        Normal = 0,
        Dissolve,
        Darken,
        Multiply,
        ColorBurn,
        LinearBurn,
        DarkerColor,
        Lighten,
        Screen,
        ColorDodge,
        LinearDodge,
        LighterColor,
        Overlay,
        SoftLight,
        HardLight,
        VividLight,
        LinearLight,
        PinLight,
        HardMix,
        Difference,
        Exclusion,
        Subtract,
        Divide,
        Hue,
        Saturation,
        Color,
        Luminosity,
        COUNT // puta madre
    };

    static const char* BlendModeNames[] = {
        "Normal",
        "Dissolve",
        "Darken",
        "Multiply",
        "Color Burn",
        "Linear Burn",
        "Darker Color",
        "Lighten",
        "Screen",
        "Color Dodge",
        "Linear Dodge (Add)",
        "Lighter Color",
        "Overlay",
        "Soft Light",
        "Hard Light",
        "Vivid Light",
        "Linear Light",
        "Pin Light",
        "Hard Mix",
        "Difference",
        "Exclusion",
        "Subtract",
        "Divide",
        "Hue",
        "Saturation",
        "Color",
        "Luminosity",
    };

    enum class BrushType {
        Standard,   // Procedural Circle (current)
        Texture,    // Bitmap Mask 
        // Future: Eraser, Smudge, etc.
    };



    /**
     * @brief Brush settings for painting operations
     */
    enum class InputSource : int {
        Constant = 0,
        Pressure,
        Speed,
        Tilt,
        Random
    };

    enum class RotationMode : int {
        Fixed,
        Random,
        StrokeDirection
    };

    // Layer selection mode for animated brushes (texture arrays)
    enum class LayerSelectionMode : int {
        Random,       // Random layer per stamp
        Incremental,  // Cycle through layers sequentially
        Pressure,     // Layer based on pressure value
        Velocity,     // Layer based on stroke speed
        Angular       // Layer based on stroke angle
    };

    /**
     * @brief Dimension info for GIH (GIMP Image Hose) brushes
     */
    struct GIHDimensionInfo {
        int rank = 0; // Number of cells in this dimension (size)
        LayerSelectionMode selection = LayerSelectionMode::Random;
    };

    // Internal scratch buffer accumulation mode
    enum class AccumulationMode : int {
		Normal = 0,  // GL_ONE, GL_ONE; GL_FUNC_ADD; coverage clamped
		SmoothAdditive     // LogSumExp - allows colors to slightly accumulate; no clamping
    };

    // Masking brush composite operations (matches Krita)
    enum class MaskCompositeOp : int {
        Multiply = 0,      // Default: mask multiplies main brush
        Subtract,          // Mask subtracts from main brush
        Intersect,         // Only where both brushes overlap
    };

    /**
     * @brief Defines how a parameter reacts to input
     */
    struct ParameterSettings {
        float baseValue;        // The "slider" value
        InputSource source;     // What controls it
        float minFactor;        // Minimal multiplier (e.g., 0.0 to 1.0) when input is 0
        ParameterCurve curve;   // Custom curve mapping input to output

        ParameterSettings(float val = 0.0f, InputSource src = InputSource::Constant)
            : baseValue(val), source(src), minFactor(0.0f), curve(ParameterCurve::linear()) {
        }

        // Helper to calculate final value
        float compute(float inputNormalized) const {
            if (source == InputSource::Constant) return baseValue;

            // Ensure input is valid [0, 1] range
            float safeInput = (inputNormalized < 0.0f) ? 0.0f : ((inputNormalized > 1.0f) ? 1.0f : inputNormalized);

            // Apply curve transformation
            float inputCurved = curve.evaluate(safeInput);

            float factor = minFactor + (1.0f - minFactor) * inputCurved;

            return baseValue * factor;
        }
    };

    struct FadeSettings {
        float start;      
        float end;     
        float fadeDistance; 
        bool forceFadeOut;   

        FadeSettings()
            : start(1.0f)
            , end(1.0f)
            , fadeDistance(3.0f)  // Default: fade over 3x brush diameter
            , forceFadeOut(false)
        {
        }
        /**
        * @brief Constructor with parameters
        * @param s Start multiplier (0.01-2.0)
        * @param e End multiplier (0.01-2.0)
        * @param distMult Fade distance as multiplier of brush size
        * @param force Whether to force fade out at stroke end
        */
        FadeSettings(float s, float e, float distMult, bool force)
            : start(s)
            , end(e)
            , fadeDistance(distMult)
            , forceFadeOut(force)
        {
        }

        bool isDefault() const {
            return std::abs(start - 1.0f) < 0.001f &&
                   std::abs(end - 1.0f) < 0.001f &&
                   std::abs(fadeDistance - 3.0f) < 0.001f &&
                   !forceFadeOut;
        }
    };

    /**
     * @brief Mirror settings for brush stamp flipping (Krita-style)
     */
    struct MirrorSettings {
        bool horizontalEnabled = false;  // Enable horizontal flip
        bool verticalEnabled = false;    // Enable vertical flip
        ParameterSettings sensor;        // Dynamic mirror probability (0-1)

        MirrorSettings()
            : sensor(1.0f, InputSource::Constant)
        {}

        bool isDefault() const {
            return !horizontalEnabled && !verticalEnabled;
        }
    };

    /**
     * @brief Scatter settings for brush stamp displacement (Krita-style)
     */
    struct ScatterSettings {
        bool axisX = true;               // Scatter along X axis
        bool axisY = true;               // Scatter along Y axis
        ParameterSettings amount;        // Scatter amount as factor of brush size

        ScatterSettings()
            : amount(0.0f, InputSource::Constant)
        {}

        bool isDefault() const {
            // Default if amount is 0 (no scatter)
            return std::abs(amount.baseValue) < 0.001f;
        }
    };

    /**
     * @brief HSV color dynamics for brush strokes (Krita-style)
     */
    struct ColorDynamics {
        ParameterSettings hue;           // Hue shift (-1 to 1, wraps)
        ParameterSettings saturation;    // Saturation shift (-1 to 1)
        ParameterSettings value;         // Value/brightness shift (-1 to 1)

        bool pressureHue = false;        // Use pressure for hue
        bool pressureSaturation = false; // Use pressure for saturation
        bool pressureValue = false;      // Use pressure for value

        ColorDynamics()
            : hue(0.0f, InputSource::Constant)
            , saturation(0.0f, InputSource::Constant)
            , value(0.0f, InputSource::Constant)
        {}

        bool isDefault() const {
            return std::abs(hue.baseValue) < 0.001f &&
                   std::abs(saturation.baseValue) < 0.001f &&
                   std::abs(value.baseValue) < 0.001f &&
                   !pressureHue && !pressureSaturation && !pressureValue;
        }
    };

    /**
     * @brief Color mixing settings for canvas interaction (Krita-style)
     */
    struct ColorMixSettings {
        ParameterSettings darken;        // Darken stroke based on canvas value
        ParameterSettings mix;           // Mix brush color with canvas color

        bool pressureDarken = false;     // Use pressure for darkening
        bool pressureMix = false;        // Use pressure for mixing

        ColorMixSettings()
            : darken(0.0f, InputSource::Constant)
            , mix(0.0f, InputSource::Constant)
        {}

        bool isDefault() const {
            return std::abs(darken.baseValue) < 0.001f &&
                   std::abs(mix.baseValue) < 0.001f &&
                   !pressureDarken && !pressureMix;
        }
    };

    /**
     * @brief Airbrush settings for time-based accumulation (Krita-style)
     */
    struct AirbrushSettings {
        bool enabled = false;            // Enable airbrush mode
        float rate = 20.0f;              // Stamps per second when stationary
        bool ignoreSpacing = false;      // Continue adding stamps without movement

        AirbrushSettings() = default;

        bool isDefault() const {
            return !enabled;  // If disabled, treat as default
        }
    };

    /**
     * @brief Precision settings for fine-grained brush behavior control (Krita-style)
     * 
     * Controls how the brush engine handles rapid input changes to produce
     * smoother, more predictable results.
     */
    struct PrecisionSettings {
        // Maximum pressure delta per stamp (0-1 range)
        // When pressure changes rapidly, this limits how much it can change per stamp
        // Lower values = smoother pressure transitions
        float maxPressureDelta = 1.0f;
        
        // Automatic spacing mode: add extra stamps in areas with rapid direction changes
        bool autoSmoothing = false;
        
        // Anti-aliasing level for stamp edges (0 = none, 1 = max)
        float antiAliasing = 0.5f;
        
        // Weighted smoothing uses position-based smoothing for high-precision tablets
        bool useWeightedSmoothing = false;
        
        PrecisionSettings() = default;

        bool isDefault() const {
            return std::abs(maxPressureDelta - 1.0f) < 0.001f &&
                   !autoSmoothing &&
                   std::abs(antiAliasing - 0.5f) < 0.001f &&
                   !useWeightedSmoothing;
        }
    };

    // Forward declarations for textures
    class Texture2D;
    class Texture2DArray;

    /**
     * @brief Masking brush settings (Krita's "Brush Tip: Masked Brush" feature)
     * 
     * A masking brush is a secondary texture that modulates the main brush tip,
     * adding organic edge variation or texture effects.
     */
    struct MaskingBrushSettings {
        bool enabled = false;                          // Enable masking brush
        MaskCompositeOp compositeOp = MaskCompositeOp::Multiply;  // How mask combines with main brush
        float masterSizeCoeff = 1.0f;                  // Size relative to main brush
        bool useMasterSize = true;                     // Scale with main brush size

        // Masking brush texture (can be single or array)
        std::shared_ptr<Texture2D> maskTexture = nullptr;
        std::shared_ptr<Texture2DArray> maskTextureArray = nullptr;
        LayerSelectionMode maskLayerSelection = LayerSelectionMode::Random;

        // Independent dynamics for masking brush
        ParameterSettings maskSize;
        ParameterSettings maskOpacity;
        ParameterSettings maskFlow;
        ParameterSettings maskRotation;
        ParameterSettings maskScatter;
        ParameterSettings maskRatio;

        float maskAngle = 0.0f;          // Base angle in radians
        float maskSpacing = 0.25f;       // Spacing for mask stamps

        // Pressure flags for mask dynamics
        bool pressureSize = false;
        bool pressureRotation = false;
        bool pressureScatter = false;
        bool pressureRatio = false;
        bool pressureMirror = false;

        MirrorSettings maskMirror;

        MaskingBrushSettings()
            : maskSize(1.0f, InputSource::Constant)
            , maskOpacity(1.0f, InputSource::Constant)
            , maskFlow(1.0f, InputSource::Constant)
            , maskRotation(0.0f, InputSource::Constant)
            , maskScatter(0.0f, InputSource::Constant)
            , maskRatio(1.0f, InputSource::Constant)
        {}

        bool isDefault() const {
            return !enabled;  // If disabled, treat as default
        }
    };

    /**
     * @brief Extended UBO layout for brush settings passed to shaders
     */
    struct alignas(16) BrushSettingsLayout
    {
        glm::vec4 bufferUniformColor;         // Offset 0  (16 bytes)
        float bufferUniformStrokeOpacity;     // Offset 16 (4 bytes)
        float bufferUniformSharpness;         // Offset 20 (4 bytes)
        float bufferUniformHardness;          // Offset 24 (4 bytes)
        int   bufferUniformMode;              // Offset 28 (4 bytes)
        int   bufferUniformAccumulationMode;  // Offset 32 (4 bytes)

        // NEW: Extended parameters
        float bufferUniformSoftness;          // Offset 36 (4 bytes)
        float bufferUniformSharpnessThreshold;// Offset 40 (4 bytes)
        float bufferUniformDarken;            // Offset 44 (4 bytes)
        float bufferUniformMix;               // Offset 48 (4 bytes)
        float bufferUniformAntiAliasing;      // Offset 52 (4 bytes)
        glm::vec3 bufferUniformHSVShift;      // Offset 64 (12 bytes, 16-byte aligned)
        
        // Padding to maintain 16-byte alignment
        // float _padding; // Replaced by AntiAliasing

        // Total: 68 bytes, padded to 80 bytes (5 x 16)

        bool operator==(const BrushSettingsLayout& other) const {
            return bufferUniformColor == other.bufferUniformColor &&
                std::abs(bufferUniformStrokeOpacity - other.bufferUniformStrokeOpacity) < 0.001f &&
                std::abs(bufferUniformSharpness - other.bufferUniformSharpness) < 0.001f &&
                std::abs(bufferUniformHardness - other.bufferUniformHardness) < 0.001f &&
                bufferUniformMode == other.bufferUniformMode &&
                bufferUniformAccumulationMode == other.bufferUniformAccumulationMode &&
                std::abs(bufferUniformSoftness - other.bufferUniformSoftness) < 0.001f &&
                std::abs(bufferUniformSharpnessThreshold - other.bufferUniformSharpnessThreshold) < 0.001f &&
                std::abs(bufferUniformDarken - other.bufferUniformDarken) < 0.001f &&
                std::abs(bufferUniformMix - other.bufferUniformMix) < 0.001f &&
                glm::all(glm::lessThan(glm::abs(bufferUniformHSVShift - other.bufferUniformHSVShift), glm::vec3(0.001f)));
        }

        bool operator!=(const BrushSettingsLayout& other) const {
            return !(*this == other);
        }
    };

    /**
     * @brief Complete brush settings for painting operations
     * 
     * Extended to support Krita-style brush parameters including:
     * - Dynamic parameters with curves (size, opacity, flow, hardness, spacing, etc.)
     * - Masking brush system
     * - Color dynamics (HSV shifts, darken, mix)
     * - Scatter and mirror effects
     * - Airbrush mode
     */
    struct BrushSettings {
        std::string name;
        BlendMode blendMode;   // Brush blend mode
        BrushType type;        // Procedural or texture

        // === Textures ===
        std::shared_ptr<Texture2D> brushTexture = nullptr;
        std::shared_ptr<Texture2DArray> brushTextureArray = nullptr;
        LayerSelectionMode layerSelection = LayerSelectionMode::Random;
        mutable int stampCounter = 0;
        
        // GIH Support
        std::vector<GIHDimensionInfo> gihDimensions;
        mutable std::vector<int> dimensionCounters; // State for Incremental mode per dimension
        
        struct TextureLayout {
             int width = 0;
             int height = 0;
             int layers = 0;
        } textureLayout;

        float textureScale = 1.0f;       // Texture scale factor (Krita: 0.1 - 10.0)

        // === Asset URIs (for URI-based loading) ===
        std::string brushTipURI;          // e.g., "resources://graphite_grain" or "uid://abc123"
        std::string maskURI;              // Same format, for masking brush texture

        // === Core Dynamic Parameters ===
        ParameterSettings size;
        ParameterSettings opacity;
        ParameterSettings flow;
        ParameterSettings hardness;      // Dynamic edge hardness (was static float)
        ParameterSettings sharpness;     // Dynamic sharpness (was static float)
        ParameterSettings spacing;       // Dynamic spacing (was static float)
        ParameterSettings ratio;         // Dynamic aspect ratio (replaces roundness)
        ParameterSettings softness;      // Brush softness/falloff

        float sharpnessThreshold = 0.0f; // Edge cutoff threshold (Krita: 0-100)

        // === Rotation ===
        float angle;                     // Base rotation angle in radians
        RotationMode rotationMode;
        ParameterSettings rotationAmount;// Dynamic rotation multiplier

        // === Scatter (replaces dynamics.positionJitter) ===
        ScatterSettings scatter;

        // === Mirror ===
        MirrorSettings mirror;



        // === Accumulation ===
        AccumulationMode accumulationMode;

        // === Masking Brush ===
        MaskingBrushSettings maskingBrush;

        // === Color Dynamics ===
        ColorDynamics colorDynamics;
        ColorMixSettings colorMix;

        // === Airbrush ===
        AirbrushSettings airbrush;

        // === Precision ===
        PrecisionSettings precision;

        // === Stroke Appearance ===
        glm::vec4 color;
        float smoothing;

        // === Stroke Fade (IbisPaint-style) ===
        FadeSettings sizeFade;
        FadeSettings opacityFade;

        BrushSettings()
            : name("Default Brush")
            , blendMode(BlendMode::Normal)
            , type(BrushType::Standard)
            , textureScale(1.0f)
            // Core parameters
            , size(20.0f, InputSource::Pressure)
            , opacity(1.0f, InputSource::Constant)
            , flow(1.0f, InputSource::Constant)
            , hardness(1.0f, InputSource::Constant)
            , sharpness(8.0f, InputSource::Constant)
            , spacing(0.1f, InputSource::Constant)
            , ratio(1.0f, InputSource::Constant)
            , softness(0.0f, InputSource::Constant)
            , sharpnessThreshold(0.0f)
            // Rotation
            , angle(0.0f)
            , rotationMode(RotationMode::Fixed)
            , rotationAmount(1.0f, InputSource::Constant)
            // Accumulation
            , accumulationMode(AccumulationMode::Normal)
            // Appearance
            , color(0.0f, 0.0f, 0.0f, 1.0f)
            , smoothing(0.0f)
        {
            // Default pressure sensitivity for size
            size.minFactor = 0.0f;
        }
    };

    /**
     * @brief Stroke segment for brush painting
     */
    struct StrokePoint {
        glm::vec2 position;
        float pressure;  // 0.0 to 1.0
        glm::vec2 tilt;  // Tilt angles in degrees (X, Y)
        double timestamp; // Added for speed calc

        StrokePoint(glm::vec2 pos = glm::vec2(0.0f), float p = 1.0f, glm::vec2 t = glm::vec2(0.0f, 0.0f), double time = 0.0)
            : position(pos), pressure(p), tilt(t), timestamp(time)
        {
        }
    };

    // ============================================
    // JSON Serialization Declarations
    // ============================================

    // Core types
    void to_json(nlohmann::json& j, const ParameterSettings& p);
    void from_json(const nlohmann::json& j, ParameterSettings& p);

    void to_json(nlohmann::json& j, const FadeSettings& p);
    void from_json(const nlohmann::json& j, FadeSettings& p);

    // New types
    void to_json(nlohmann::json& j, const MirrorSettings& m);
    void from_json(const nlohmann::json& j, MirrorSettings& m);

    void to_json(nlohmann::json& j, const ScatterSettings& s);
    void from_json(const nlohmann::json& j, ScatterSettings& s);

    void to_json(nlohmann::json& j, const ColorDynamics& c);
    void from_json(const nlohmann::json& j, ColorDynamics& c);

    void to_json(nlohmann::json& j, const ColorMixSettings& c);
    void from_json(const nlohmann::json& j, ColorMixSettings& c);

    void to_json(nlohmann::json& j, const AirbrushSettings& a);
    void from_json(const nlohmann::json& j, AirbrushSettings& a);

    void to_json(nlohmann::json& j, const MaskingBrushSettings& m);
    void from_json(const nlohmann::json& j, MaskingBrushSettings& m);

    void to_json(nlohmann::json& j, const GIHDimensionInfo& d);
    void from_json(const nlohmann::json& j, GIHDimensionInfo& d);

    // Main brush settings
    void to_json(nlohmann::json& j, const BrushSettings& s);
    void from_json(const nlohmann::json& j, BrushSettings& p);

} // namespace AnimationAPP
