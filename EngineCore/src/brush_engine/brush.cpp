#include "brush_engine/brush.h"
#include <nlohmann/json.hpp>
#include "rendering/gl/texture.h"
#include "rendering/gl/texture_array.h"
using json = nlohmann::json;

namespace AnimationAPP {

    // ParameterCurve Serialization
    // Optimization: Linear curves serialize as null to save space

    void to_json(json& j, const ParameterCurve& c)
    {
        // Skip linear curves entirely - they're the default
        if (c.isLinear()) {
            j = nullptr;
            return;
        }
        j = json::array();
        for (const auto& pt : c.getPoints()) {
            j.push_back({ pt.x, pt.y });
        }
    }

    void from_json(const json& j, ParameterCurve& c)
    {
        c.clear();
        // Null or missing = linear curve (default)
        if (j.is_null()) {
            c = ParameterCurve::linear();
            return;
        }
        if (j.is_array()) {
            for (const auto& pt : j) {
                if (pt.is_array() && pt.size() >= 2) {
                    c.addPoint(pt[0].get<float>(), pt[1].get<float>());
                }
            }
        }
        // Default to linear if no points were loaded
        if (c.isEmpty()) {
            c = ParameterCurve::linear();
        }
    }

    // ParameterSettings Serialization
    // Optimization: Constant-source parameters serialize as just a number

    void to_json(json& j, const ParameterSettings& p)
    {
        // MAJOR OPTIMIZATION: If source is Constant, just serialize the base value
        // This saves ~60 bytes per parameter (extremely common case)
        if (p.source == InputSource::Constant) {
            j = p.baseValue;
            return;
        }

        // Otherwise serialize full object, but skip defaults
        j = json::object();
        j["baseValue"] = p.baseValue;
        j["source"] = static_cast<int>(p.source);
        
        // Only include minFactor if non-zero
        if (std::abs(p.minFactor) > 0.0001f) {
            j["minFactor"] = p.minFactor;
        }
        
        // Only include curve if non-linear (curve serialization handles this via null)
        if (!p.curve.isLinear()) {
            j["curve"] = p.curve;
        }
    }

    void from_json(const json& j, ParameterSettings& p)
    {
        // Handle compact number format (source=Constant)
        if (j.is_number()) {
            p.baseValue = j.get<float>();
            p.source = InputSource::Constant;
            p.minFactor = 0.0f;
            p.curve = ParameterCurve::linear();
            return;
        }

        // Full object format
        j.at("baseValue").get_to(p.baseValue);
        
        if (j.contains("source")) {
            p.source = static_cast<InputSource>(j.at("source").get<int>());
        } else {
            p.source = InputSource::Constant;
        }
        
        if (j.contains("minFactor")) {
            j.at("minFactor").get_to(p.minFactor);
        } else {
            p.minFactor = 0.0f;
        }
        
        // Support both new "curve" format and legacy "sensitivity" format
        if (j.contains("curve") && !j.at("curve").is_null()) {
            j.at("curve").get_to(p.curve);
        } else if (j.contains("sensitivity")) {
            // Legacy: convert sensitivity (power curve) to ParameterCurve
            float sensitivity = j.at("sensitivity").get<float>();
            p.curve = ParameterCurve::power(sensitivity);
        } else {
            p.curve = ParameterCurve::linear();
        }
    }

    // FadeSettings Serialization

    void to_json(json& j, const FadeSettings& p)
    {
        j = json{
            {"start", p.start},
            {"end", p.end},
            {"fadeDistance", p.fadeDistance},
            {"forceFadeOut", p.forceFadeOut}
        };
    }

    void from_json(const json& j, FadeSettings& p)
    {
        if (j.contains("start")) j.at("start").get_to(p.start);
        if (j.contains("end")) j.at("end").get_to(p.end);
        if (j.contains("fadeDistance")) j.at("fadeDistance").get_to(p.fadeDistance);
        if (j.contains("forceFadeOut")) j.at("forceFadeOut").get_to(p.forceFadeOut);
    }

    // MirrorSettings Serialization

    void to_json(json& j, const MirrorSettings& m)
    {
        j = json{
            {"horizontalEnabled", m.horizontalEnabled},
            {"verticalEnabled", m.verticalEnabled},
            {"sensor", m.sensor}
        };
    }

    void from_json(const json& j, MirrorSettings& m)
    {
        if (j.contains("horizontalEnabled")) j.at("horizontalEnabled").get_to(m.horizontalEnabled);
        if (j.contains("verticalEnabled")) j.at("verticalEnabled").get_to(m.verticalEnabled);
        if (j.contains("sensor")) j.at("sensor").get_to(m.sensor);
    }

    // ScatterSettings Serialization

    void to_json(json& j, const ScatterSettings& s)
    {
        j = json{
            {"axisX", s.axisX},
            {"axisY", s.axisY},
            {"amount", s.amount}
        };
    }

    void from_json(const json& j, ScatterSettings& s)
    {
        if (j.contains("axisX")) j.at("axisX").get_to(s.axisX);
        if (j.contains("axisY")) j.at("axisY").get_to(s.axisY);
        if (j.contains("amount")) j.at("amount").get_to(s.amount);
    }

    // ColorDynamics Serialization

    void to_json(json& j, const ColorDynamics& c)
    {
        j = json{
            {"hue", c.hue},
            {"saturation", c.saturation},
            {"value", c.value},
            {"pressureHue", c.pressureHue},
            {"pressureSaturation", c.pressureSaturation},
            {"pressureValue", c.pressureValue}
        };
    }

    void from_json(const json& j, ColorDynamics& c)
    {
        if (j.contains("hue")) j.at("hue").get_to(c.hue);
        if (j.contains("saturation")) j.at("saturation").get_to(c.saturation);
        if (j.contains("value")) j.at("value").get_to(c.value);
        if (j.contains("pressureHue")) j.at("pressureHue").get_to(c.pressureHue);
        if (j.contains("pressureSaturation")) j.at("pressureSaturation").get_to(c.pressureSaturation);
        if (j.contains("pressureValue")) j.at("pressureValue").get_to(c.pressureValue);
    }

    // ColorMixSettings Serialization

    void to_json(json& j, const ColorMixSettings& c)
    {
        j = json{
            {"darken", c.darken},
            {"mix", c.mix},
            {"pressureDarken", c.pressureDarken},
            {"pressureMix", c.pressureMix}
        };
    }

    void from_json(const json& j, ColorMixSettings& c)
    {
        if (j.contains("darken")) j.at("darken").get_to(c.darken);
        if (j.contains("mix")) j.at("mix").get_to(c.mix);
        if (j.contains("pressureDarken")) j.at("pressureDarken").get_to(c.pressureDarken);
        if (j.contains("pressureMix")) j.at("pressureMix").get_to(c.pressureMix);
    }

    // AirbrushSettings Serialization

    void to_json(json& j, const AirbrushSettings& a)
    {
        j = json{
            {"enabled", a.enabled},
            {"rate", a.rate},
            {"ignoreSpacing", a.ignoreSpacing}
        };
    }

    void from_json(const json& j, AirbrushSettings& a)
    {
        if (j.contains("enabled")) j.at("enabled").get_to(a.enabled);
        if (j.contains("rate")) j.at("rate").get_to(a.rate);
        if (j.contains("ignoreSpacing")) j.at("ignoreSpacing").get_to(a.ignoreSpacing);
    }

    // MaskingBrushSettings Serialization

    void to_json(json& j, const MaskingBrushSettings& m)
    {
        j = json{
            {"enabled", m.enabled},
            {"compositeOp", static_cast<int>(m.compositeOp)},
            {"masterSizeCoeff", m.masterSizeCoeff},
            {"useMasterSize", m.useMasterSize},
            {"maskLayerSelection", static_cast<int>(m.maskLayerSelection)},
            {"maskSize", m.maskSize},
            {"maskOpacity", m.maskOpacity},
            {"maskFlow", m.maskFlow},
            {"maskRotation", m.maskRotation},
            {"maskScatter", m.maskScatter},
            {"maskRatio", m.maskRatio},
            {"maskAngle", m.maskAngle},
            {"maskSpacing", m.maskSpacing},
            {"pressureSize", m.pressureSize},
            {"pressureRotation", m.pressureRotation},
            {"pressureScatter", m.pressureScatter},
            {"pressureRatio", m.pressureRatio},
            {"pressureMirror", m.pressureMirror},
            {"maskMirror", m.maskMirror}
        };
    }

    void from_json(const json& j, MaskingBrushSettings& m)
    {
        if (j.contains("enabled")) j.at("enabled").get_to(m.enabled);
        if (j.contains("compositeOp")) {
            int op = j.at("compositeOp").get<int>();
            m.compositeOp = static_cast<MaskCompositeOp>(op);
        }
        if (j.contains("masterSizeCoeff")) j.at("masterSizeCoeff").get_to(m.masterSizeCoeff);
        if (j.contains("useMasterSize")) j.at("useMasterSize").get_to(m.useMasterSize);
        if (j.contains("maskLayerSelection")) {
            int sel = j.at("maskLayerSelection").get<int>();
            m.maskLayerSelection = static_cast<LayerSelectionMode>(sel);
        }
        if (j.contains("maskSize")) j.at("maskSize").get_to(m.maskSize);
        if (j.contains("maskOpacity")) j.at("maskOpacity").get_to(m.maskOpacity);
        if (j.contains("maskFlow")) j.at("maskFlow").get_to(m.maskFlow);
        if (j.contains("maskRotation")) j.at("maskRotation").get_to(m.maskRotation);
        if (j.contains("maskScatter")) j.at("maskScatter").get_to(m.maskScatter);
        if (j.contains("maskRatio")) j.at("maskRatio").get_to(m.maskRatio);
        if (j.contains("maskAngle")) j.at("maskAngle").get_to(m.maskAngle);
        if (j.contains("maskSpacing")) j.at("maskSpacing").get_to(m.maskSpacing);
        if (j.contains("pressureSize")) j.at("pressureSize").get_to(m.pressureSize);
        if (j.contains("pressureRotation")) j.at("pressureRotation").get_to(m.pressureRotation);
        if (j.contains("pressureScatter")) j.at("pressureScatter").get_to(m.pressureScatter);
        if (j.contains("pressureRatio")) j.at("pressureRatio").get_to(m.pressureRatio);
        if (j.contains("pressureMirror")) j.at("pressureMirror").get_to(m.pressureMirror);
        if (j.contains("maskMirror")) j.at("maskMirror").get_to(m.maskMirror);
    }

    // GIHDimensionInfo Serialization

    void to_json(json& j, const GIHDimensionInfo& d)
    {
        j = json{
            {"rank", d.rank},
            {"selection", static_cast<int>(d.selection)}
        };
    }

    void from_json(const json& j, GIHDimensionInfo& d)
    {
        if (j.contains("rank")) j.at("rank").get_to(d.rank);
        if (j.contains("selection")) {
            int sel = j.at("selection").get<int>();
            d.selection = static_cast<LayerSelectionMode>(sel);
        }
    }

    // PrecisionSettings Serialization

    void to_json(json& j, const PrecisionSettings& p)
    {
        j = json{
            {"maxPressureDelta", p.maxPressureDelta},
            {"autoSmoothing", p.autoSmoothing},
            {"antiAliasing", p.antiAliasing},
            {"useWeightedSmoothing", p.useWeightedSmoothing}
        };
    }

    void from_json(const json& j, PrecisionSettings& p)
    {
        if (j.contains("maxPressureDelta")) j.at("maxPressureDelta").get_to(p.maxPressureDelta);
        if (j.contains("autoSmoothing")) j.at("autoSmoothing").get_to(p.autoSmoothing);
        if (j.contains("antiAliasing")) j.at("antiAliasing").get_to(p.antiAliasing);
        if (j.contains("useWeightedSmoothing")) j.at("useWeightedSmoothing").get_to(p.useWeightedSmoothing);
    }

    // Helper: Convert legacy float to ParameterSettings

    static ParameterSettings floatToParameterSettings(const json& j, const std::string& key, float defaultVal)
    {
        if (!j.contains(key)) {
            return ParameterSettings(defaultVal, InputSource::Constant);
        }

        const auto& val = j.at(key);
        
        // If it's a number, treat as legacy static float
        if (val.is_number()) {
            return ParameterSettings(val.get<float>(), InputSource::Constant);
        }
        
        // Otherwise, it's the new ParameterSettings format
        ParameterSettings ps;
        val.get_to(ps);
        return ps;
    }

    // BrushSettings Serialization
    // OPTIMIZED: Skip all default values to minimize file size

    void to_json(json& j, const BrushSettings& s) {
        j = json::object();
        
        // === Required fields ===
        j["name"] = s.name;
        j["type"] = static_cast<int>(s.type);
        
        // === Skip defaults for enums (0 is usually default) ===
        if (s.blendMode != BlendMode::Normal) {
            j["blend_mode"] = static_cast<int>(s.blendMode);
        }
        
        // === Texture scale (skip if 1.0) ===
        if (std::abs(s.textureScale - 1.0f) > 0.001f) {
            j["textureScale"] = s.textureScale;
        }
        
        // === Asset URIs (skip empty) ===
        if (!s.brushTipURI.empty()) {
            j["brushTipURI"] = s.brushTipURI;
        }
        if (!s.maskURI.empty()) {
            j["maskURI"] = s.maskURI;
        }
        
        // === Core parameters (ParameterSettings handles its own optimization) ===
        j["size"] = s.size;
        j["opacity"] = s.opacity;
        j["flow"] = s.flow;
        j["hardness"] = s.hardness;
        j["sharpness"] = s.sharpness;
        j["spacing"] = s.spacing;
        j["ratio"] = s.ratio;
        j["softness"] = s.softness;
        
        // Skip sharpnessThreshold if 0
        if (std::abs(s.sharpnessThreshold) > 0.001f) {
            j["sharpnessThreshold"] = s.sharpnessThreshold;
        }
        
        // === Rotation (skip defaults) ===
        if (std::abs(s.angle) > 0.001f) {
            j["angle"] = s.angle;
        }
        if (s.rotationMode != RotationMode::Fixed) {
            j["rotation_mode"] = static_cast<int>(s.rotationMode);
        }
        // RotationAmount only matters if not Fixed mode
        if (s.rotationMode != RotationMode::Fixed) {
            j["rotationAmount"] = s.rotationAmount;
        }
        
        // === Scatter & Mirror (skip if default/disabled) ===
        if (!s.scatter.isDefault()) {
            j["scatter"] = s.scatter;
        }
        if (!s.mirror.isDefault()) {
            j["mirror"] = s.mirror;
        }
        
        // === Accumulation (skip default) ===
        if (s.accumulationMode != AccumulationMode::Normal) {
            j["accumulation_mode"] = static_cast<int>(s.accumulationMode);
        }
        
        // NOTE: layer_selection, gih_dimensions, and texture_layout are NOT serialized
        // They are reconstructed when the brushTipURI is loaded from .gih/.abtt files
        
        // === Sub-settings (skip if default/disabled) ===
        if (!s.maskingBrush.isDefault()) {
            j["maskingBrush"] = s.maskingBrush;
        }
        if (!s.colorDynamics.isDefault()) {
            j["colorDynamics"] = s.colorDynamics;
        }
        if (!s.colorMix.isDefault()) {
            j["colorMix"] = s.colorMix;
        }
        if (!s.airbrush.isDefault()) {
            j["airbrush"] = s.airbrush;
        }
        if (!s.precision.isDefault()) {
            j["precision"] = s.precision;
        }
        
        // === Color - compact format, skip alpha if 1.0 ===
        if (std::abs(s.color.w - 1.0f) < 0.001f) {
            j["color"] = {s.color.x, s.color.y, s.color.z};  // RGB only
        } else {
            j["color"] = {s.color.x, s.color.y, s.color.z, s.color.w};
        }
        
        // === Smoothing (skip if 0) ===
        if (std::abs(s.smoothing) > 0.001f) {
            j["smoothing"] = s.smoothing;
        }
        
        // === Fades (skip if default) ===
        if (!s.sizeFade.isDefault()) {
            j["size_fade"] = s.sizeFade;
        }
        if (!s.opacityFade.isDefault()) {
            j["opacity_fade"] = s.opacityFade;
        }
    }

    void from_json(const json& j, BrushSettings& p) {
        // Required fields
        j.at("name").get_to(p.name);
        
        // blend_mode defaults to Normal if missing (optimization)
        if (j.contains("blend_mode")) {
            p.blendMode = static_cast<BlendMode>(j.at("blend_mode").get<int>());
        } else {
            p.blendMode = BlendMode::Normal;
        }
        
        p.type = static_cast<BrushType>(j.at("type").get<int>());

        // Texture scale (new field)
        if (j.contains("textureScale")) j.at("textureScale").get_to(p.textureScale);

        // Asset URIs (new system)
        if (j.contains("brushTipURI")) j.at("brushTipURI").get_to(p.brushTipURI);
        if (j.contains("maskURI")) j.at("maskURI").get_to(p.maskURI);

        // Core parameters - support both legacy float and new ParameterSettings
        j.at("size").get_to(p.size);
        j.at("opacity").get_to(p.opacity);
        j.at("flow").get_to(p.flow);

        // Hardness: legacy was float, now ParameterSettings
        p.hardness = floatToParameterSettings(j, "hardness", 1.0f);
        
        // Sharpness: legacy was float, now ParameterSettings
        p.sharpness = floatToParameterSettings(j, "sharpness", 8.0f);
        
        // Spacing: legacy was float, now ParameterSettings
        p.spacing = floatToParameterSettings(j, "spacing", 0.1f);
        
        // Ratio: new field, or convert from legacy "roundness"
        if (j.contains("ratio")) {
            j.at("ratio").get_to(p.ratio);
        } else if (j.contains("roundness")) {
            // Legacy: roundness was a static float
            const auto& val = j.at("roundness");
            if (val.is_number()) {
                p.ratio = ParameterSettings(val.get<float>(), InputSource::Constant);
            }
        }

        // Softness (new field)
        if (j.contains("softness")) {
            j.at("softness").get_to(p.softness);
        }

        // Sharpness threshold (new field)
        if (j.contains("sharpnessThreshold")) {
            j.at("sharpnessThreshold").get_to(p.sharpnessThreshold);
        }

        // Other fields
        if (j.contains("smoothing")) j.at("smoothing").get_to(p.smoothing);
        if (j.contains("angle")) j.at("angle").get_to(p.angle);
        if (j.contains("rotation_mode")) {
            p.rotationMode = static_cast<RotationMode>(j.at("rotation_mode").get<int>());
        }

        // Rotation amount (new field)
        if (j.contains("rotationAmount")) {
            j.at("rotationAmount").get_to(p.rotationAmount);
        }

        // Scatter (new field, replaces dynamics.positionJitter)
        if (j.contains("scatter")) {
            j.at("scatter").get_to(p.scatter);
        }

        // Mirror (new field)
        if (j.contains("mirror")) {
            j.at("mirror").get_to(p.mirror);
        }

        if (j.contains("accumulation_mode")) {
            p.accumulationMode = static_cast<AccumulationMode>(j.at("accumulation_mode").get<int>());
        }

        // Masking brush (new field)
        if (j.contains("maskingBrush")) {
            j.at("maskingBrush").get_to(p.maskingBrush);
        }

        // Color dynamics (new fields)
        if (j.contains("colorDynamics")) {
            j.at("colorDynamics").get_to(p.colorDynamics);
        }
        if (j.contains("colorMix")) {
            j.at("colorMix").get_to(p.colorMix);
        }

        // Airbrush (new field)
        if (j.contains("airbrush")) {
            j.at("airbrush").get_to(p.airbrush);
        }

        // Precision (new field)
        if (j.contains("precision")) {
            j.at("precision").get_to(p.precision);
        }
        
        // Color - handle both RGB (3 elements) and RGBA (4 elements)
        std::vector<float> colorVec;
        j.at("color").get_to(colorVec);
        if (colorVec.size() >= 3) {
            float alpha = (colorVec.size() >= 4) ? colorVec[3] : 1.0f;
            p.color = glm::vec4(colorVec[0], colorVec[1], colorVec[2], alpha);
        }

        // Fades
        if (j.contains("size_fade")) j.at("size_fade").get_to(p.sizeFade);
        if (j.contains("opacity_fade")) j.at("opacity_fade").get_to(p.opacityFade);
    }

} // namespace AnimationAPP
