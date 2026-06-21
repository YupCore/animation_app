#include "brush_engine/brush_preset_store.h"

#include "brush_engine/brush_preset.h"
#include "common/constants.h"
#include "common/log.h"
#include "common/utilities.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace AnimationAPP {
namespace fs = std::filesystem;
namespace {

bool write_preset_to_preferences(
    const std::string& preset_name,
    const BrushSettings& settings,
    bool overwrite_existing) {
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (brush_dir.empty()) {
        return false;
    }

    const std::string path = brush_dir + preset_name + BRUSH_FILE_EXT;
    if (!overwrite_existing && std::filesystem::exists(path)) {
        std::vector<std::uint8_t> existing;
        if (Utilities::LoadFile(path.c_str(), existing) &&
            BrushPreset::isValidHeader(existing)) {
            return false;
        }
    }
    const std::vector<std::uint8_t> data = BrushPreset::serialize(settings);
    if (data.empty()) {
        ENGINE_LOG("save_brush_preset_to_preferences - failed to serialize preset: %s", preset_name.c_str());
        return false;
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.write(
            reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()))) {
        ENGINE_LOG("save_brush_preset_to_preferences - failed to write preset: %s", path.c_str());
        return false;
    }
    return true;
}

bool merge_preset_with_current_color(
    const std::vector<std::uint8_t>& data,
    const BrushSettings& current_settings,
    BrushSettings* out_settings) {
    if (!out_settings) {
        return false;
    }
    auto brush = BrushPreset::deserialize(data);
    if (!brush) {
        return false;
    }
    BrushSettings next = *brush;
    next.color = current_settings.color;
    *out_settings = next;
    return true;
}

} // namespace

bool is_valid_brush_preset_name(const std::string& preset_name) {
    if (preset_name.empty() || preset_name.size() > 80u) {
        return false;
    }
    const auto first = static_cast<unsigned char>(preset_name.front());
    const auto last = static_cast<unsigned char>(preset_name.back());
    if (std::isspace(first) || std::isspace(last)) {
        return false;
    }
    for (const unsigned char c : preset_name) {
        if (std::isalnum(c) || c == ' ' || c == '_' || c == '-') {
            continue;
        }
        return false;
    }
    return true;
}

BrushSettings make_default_brush_settings() {
    BrushSettings settings;
    settings.name = "Hard Round";
    settings.size = ParameterSettings(15.0f, InputSource::Constant);
    settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
    settings.spacing.baseValue = 0.01f;
    return settings;
}

BrushSettings make_smudge_tool_brush_settings() {
    BrushSettings settings;
    settings.name = "Smudge";
    settings.type = BrushType::Smudge;
    settings.size = ParameterSettings(42.0f, InputSource::Pressure);
    settings.size.minFactor = 0.3f;
    settings.opacity = ParameterSettings(0.85f, InputSource::Pressure);
    settings.flow = ParameterSettings(0.95f, InputSource::Constant);
    settings.hardness = ParameterSettings(0.35f, InputSource::Constant);
    settings.spacing = ParameterSettings(0.025f, InputSource::Constant);
    settings.smudge.pickup = ParameterSettings(0.82f, InputSource::Pressure);
    settings.smudge.mode = SmudgeMode::Blender;
    settings.smudge.length = ParameterSettings(0.45f, InputSource::Pressure);
    settings.smudge.radius = ParameterSettings(0.5f, InputSource::Constant);
    settings.smudge.colorBlend = ParameterSettings(0.0f, InputSource::Constant);
    settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    return settings;
}

BrushSettings make_blur_tool_brush_settings() {
    BrushSettings settings;
    settings.name = "Blur";
    settings.type = BrushType::Blur;
    settings.size = ParameterSettings(42.0f, InputSource::Pressure);
    settings.size.minFactor = 0.3f;
    settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
    settings.flow = ParameterSettings(1.0f, InputSource::Constant);
    settings.hardness = ParameterSettings(0.65f, InputSource::Constant);
    settings.spacing = ParameterSettings(0.025f, InputSource::Constant);
    settings.blur.strength = ParameterSettings(0.75f, InputSource::Constant);
    settings.blur.radius = ParameterSettings(0.45f, InputSource::Constant);
    settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    return settings;
}

BrushSettings make_liquify_tool_brush_settings() {
    BrushSettings settings;
    settings.name = "Liquify";
    settings.type = BrushType::Liquify;
    settings.size = ParameterSettings(42.0f, InputSource::Pressure);
    settings.size.minFactor = 0.3f;
    settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
    settings.flow = ParameterSettings(1.0f, InputSource::Constant);
    settings.hardness.baseValue = 0.65f;
    settings.spacing.baseValue = 0.025f;
    settings.liquify.mode = LiquifyMode::Push;
    settings.liquify.strength = ParameterSettings(0.75f, InputSource::Constant);
    settings.liquify.radius = ParameterSettings(0.45f, InputSource::Constant);
    settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    return settings;
}

BrushSettings make_fill_tool_brush_settings() {
    BrushSettings settings;
    settings.name = "Fill";
    settings.type = BrushType::Fill;
    settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
    settings.flow = ParameterSettings(1.0f, InputSource::Constant);
    settings.fill.tolerance = 0.0f;
    settings.fill.contiguous = true;
    settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    return settings;
}

void ensure_default_brush_presets_in_preferences() {
    static std::once_flag once;
    std::call_once(once, [] {
        BrushSettings settings;

        settings = BrushSettings();
        settings.name = "Ink";
        settings.size = ParameterSettings(15.0f, InputSource::Speed);
        settings.size.minFactor = 0.2f;
        settings.size.curve = ParameterCurve::power(0.8f);
        settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        settings.hardness.baseValue = 0.9f;
        settings.spacing.baseValue = 0.01f;
        settings.sizeFade = FadeSettings(0.15f, 0.15f, 3.0f, true);
        save_brush_preset_to_preferences("Ink", settings);

        save_brush_preset_to_preferences("HardRound", make_default_brush_settings());

        settings = BrushSettings();
        settings.name = "Soft Round";
        settings.size = ParameterSettings(15.0f, InputSource::Constant);
        settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        settings.hardness.baseValue = 0.0f;
        settings.spacing.baseValue = 0.01f;
        settings.accumulationMode = AccumulationMode::SweptSoftMask;
        save_brush_preset_to_preferences("SoftRound", settings);

        settings = BrushSettings();
        settings.name = "Stipple Ink";
        settings.size = ParameterSettings(32.0f, InputSource::Constant);
        settings.size.minFactor = 0.25f;
        settings.size.curve = ParameterCurve::power(0.8f);
        settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        settings.hardness.baseValue = 0.9f;
        settings.ratio.baseValue = 0.3f;
        settings.rotationMode = RotationMode::StrokeDirection;
        settings.spacing.baseValue = 2.0f;
        save_brush_preset_to_preferences("StippleInk", settings);

        settings = BrushSettings();
        settings.name = "Airbrush";
        settings.type = BrushType::Texture;
        settings.size = ParameterSettings(80.0f, InputSource::Constant);
        settings.opacity = ParameterSettings(0.9f, InputSource::Pressure);
        settings.flow = ParameterSettings(0.8f, InputSource::Constant);
        settings.hardness.baseValue = 0.0f;
        settings.spacing.baseValue = 0.15f;
        settings.accumulationMode = AccumulationMode::SmoothAdditive;
        save_brush_preset_to_preferences("Airbrush", settings);

        settings = BrushSettings();
        settings.name = "Pencil";
        settings.type = BrushType::Texture;
        settings.brushTipURI = "assets://brush_resources/graphite_grain.gih";
        settings.size = ParameterSettings(60.0f, InputSource::Pressure);
        settings.size.minFactor = 0.0f;
        settings.size.curve = ParameterCurve::linear();
        settings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        settings.opacity.minFactor = 0.0f;
        settings.opacity.curve.clear();
        settings.opacity.curve.addPoint(0.0f, 0.0f);
        settings.opacity.curve.addPoint(0.167f, 0.054f);
        settings.opacity.curve.addPoint(0.568f, 0.764f);
        settings.opacity.curve.addPoint(1.0f, 1.0f);
        settings.flow = ParameterSettings(1.0f, InputSource::Pressure);
        settings.flow.minFactor = 0.0f;
        settings.flow.curve.clear();
        settings.flow.curve.addPoint(0.0f, 0.0f);
        settings.flow.curve.addPoint(0.477f, 0.477f);
        settings.flow.curve.addPoint(1.0f, 1.0f);
        settings.hardness.baseValue = 0.75f;
        settings.angle = 1.5708f;
        settings.rotationMode = RotationMode::StrokeDirection;
        settings.spacing.baseValue = 0.2f;
        settings.density = 0.78f;
        settings.randomness = 0.35f;
        settings.accumulationMode = AccumulationMode::Normal;
        save_brush_preset_to_preferences("Pencil", settings);

        settings = BrushSettings();
        settings.name = "Calligraphy";
        settings.size = ParameterSettings(40.0f, InputSource::Constant);
        settings.ratio.baseValue = 0.2f;
        settings.angle = 0.785f;
        settings.rotationMode = RotationMode::Fixed;
        settings.hardness.baseValue = 0.95f;
        settings.spacing.baseValue = 0.05f;
        save_brush_preset_to_preferences("Calligraphy", settings);

        settings = BrushSettings();
        settings.name = "Roller";
        settings.type = BrushType::Texture;
        settings.brushTipURI = "assets://brush_resources/brush_noise.png";
        settings.size = ParameterSettings(50.0f, InputSource::Constant);
        settings.ratio.baseValue = 0.3f;
        settings.angle = 1.5708f;
        settings.rotationMode = RotationMode::StrokeDirection;
        settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        settings.flow = ParameterSettings(1.0f, InputSource::Constant);
        settings.hardness.baseValue = 0.6f;
        settings.spacing.baseValue = 0.01f;
        settings.accumulationMode = AccumulationMode::SmoothAdditive;
        save_brush_preset_to_preferences("Roller", settings);

        settings = BrushSettings();
        settings.name = "Clouds";
        settings.type = BrushType::Texture;
        settings.brushTipURI = "assets://brush_resources/brush_noise.png";
        settings.size = ParameterSettings(100.0f, InputSource::Pressure);
        settings.size.minFactor = 0.5f;
        settings.opacity = ParameterSettings(0.9f, InputSource::Pressure);
        settings.flow = ParameterSettings(0.25f, InputSource::Constant);
        settings.hardness.baseValue = 0.2f;
        settings.rotationMode = RotationMode::Random;
        settings.scatter.amount.baseValue = 0.6f;
        settings.scatter.axisX = true;
        settings.scatter.axisY = true;
        settings.spacing.baseValue = 0.12f;
        settings.accumulationMode = AccumulationMode::SmoothAdditive;
        save_brush_preset_to_preferences("Clouds", settings);

        settings = BrushSettings();
        settings.name = "Simple Marker";
        settings.size = ParameterSettings(36.0f, InputSource::Constant);
        settings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        settings.opacity.minFactor = 0.0f;
        settings.opacity.curve = ParameterCurve::linear();
        settings.hardness = ParameterSettings(0.75f, InputSource::Constant);
        settings.ratio = ParameterSettings(0.24f, InputSource::Constant);
        settings.angle = 1.5708f;
        settings.rotationMode = RotationMode::DrawingAngle;
        settings.rotationSmoothingSeconds = 0.14f;
        settings.smoothing = 0.55f;
        settings.spacing = ParameterSettings(0.0f, InputSource::Constant);
        settings.dabsPerActualRadius = 7.5f;
        settings.precision.autoSmoothing = true;
        save_brush_preset_to_preferences("Simple Marker", settings);

        settings = BrushSettings();
        settings.name = "Medium Marker";
        settings.type = BrushType::Smudge;
        settings.size = ParameterSettings(20.2f, InputSource::Constant);
        settings.opacity = ParameterSettings(1.0f, InputSource::Constant);
        settings.flow = ParameterSettings(1.0f, InputSource::Constant);
        settings.flow.minFactor = 0.0f;
        settings.flow.curve.clear();
        settings.flow.curve.addPoint(0.0f, 0.0f);
        settings.flow.curve.addPoint(0.058642f, 0.604167f);
        settings.flow.curve.addPoint(1.0f, 1.0f);
        settings.hardness = ParameterSettings(0.52f, InputSource::Constant);
        settings.ratio = ParameterSettings(0.5f, InputSource::Speed);
        settings.ratio.curve.clear();
        settings.ratio.curve.addPoint(0.0f, 0.9f);
        settings.ratio.curve.addPoint(0.45f, 0.7f);
        settings.ratio.curve.addPoint(1.0f, 0.5f);
        settings.angle = 1.5708f;
        settings.rotationMode = RotationMode::DrawingAngle;
        settings.rotationSmoothingSeconds = 0.16f;
        settings.smoothing = 0.5f;
        settings.spacing = ParameterSettings(0.01f, InputSource::Constant);
        settings.dabsPerBasicRadius = 7.0f;
        settings.dabsPerSecond = 0.0f;
        settings.smudge.pickup = ParameterSettings(0.9f, InputSource::Constant);
        settings.smudge.mode = SmudgeMode::Smear;
        settings.smudge.length = ParameterSettings(0.5f, InputSource::Constant);
        settings.smudge.radius = ParameterSettings(0.5f, InputSource::Constant);
        settings.smudge.colorBlend = ParameterSettings(0.43f, InputSource::Pressure);
        settings.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        settings.precision.autoSmoothing = true;
        settings.precision.antiAliasing = 0.65f;
        save_brush_preset_to_preferences("Medium Marker", settings);

        settings = BrushSettings();
        settings.name = "Dry Marker";
        settings.size = ParameterSettings(35.0f, InputSource::Constant);
        settings.opacity = ParameterSettings(1.0f, InputSource::Pressure);
        settings.opacity.minFactor = 0.0f;
        settings.opacity.curve.clear();
        settings.opacity.curve.addPoint(0.0f, 0.0100503f);
        settings.opacity.curve.addPoint(0.38191f, 0.140704f);
        settings.opacity.curve.addPoint(1.0f, 1.0f);
        settings.flow = ParameterSettings(1.0f, InputSource::Pressure);
        settings.flow.minFactor = 0.0f;
        settings.flow.curve.clear();
        settings.flow.curve.addPoint(0.0f, 0.00502513f);
        settings.flow.curve.addPoint(0.550725f, 0.221106f);
        settings.flow.curve.addPoint(1.0f, 1.0f);
        settings.hardness = ParameterSettings(1.0f, InputSource::Constant);
        settings.softness = ParameterSettings(0.0f, InputSource::Constant);
        settings.sharpnessThreshold = 4.0f;
        settings.dabShape = DabShape::Rect;
        settings.hfade = 1.0f;
        settings.vfade = 1.0f;
        settings.ratio = ParameterSettings(0.5f, InputSource::Constant);
        settings.angle = 1.5708f;
        settings.rotationMode = RotationMode::Ascension;
        settings.smoothing = 0.35f;
        settings.spacing = ParameterSettings(0.06f, InputSource::Constant);
        settings.precision.autoSmoothing = true;
        settings.precision.antiAliasing = 0.0f;
        settings.density = 0.8f;
        settings.randomness = 0.0f;
        save_brush_preset_to_preferences("Dry Marker", settings);

        write_preset_to_preferences("Smudge", make_smudge_tool_brush_settings(), true);
        write_preset_to_preferences("Blur", make_blur_tool_brush_settings(), true);
        write_preset_to_preferences("Liquify", make_liquify_tool_brush_settings(), true);
        write_preset_to_preferences("Fill", make_fill_tool_brush_settings(), true);
    });
}

bool save_brush_preset_to_preferences(
    const std::string& preset_name,
    const BrushSettings& settings) {
    if (!is_valid_brush_preset_name(preset_name)) {
        return false;
    }
    return write_preset_to_preferences(preset_name, settings, false);
}

bool save_brush_preset_to_preferences_overwrite(
    const std::string& preset_name,
    const BrushSettings& settings) {
    if (!is_valid_brush_preset_name(preset_name)) {
        return false;
    }
    BrushSettings named_settings = settings;
    named_settings.name = preset_name;
    return write_preset_to_preferences(preset_name, named_settings, true);
}

bool rename_brush_preset_in_preferences(
    const std::string& old_name,
    const std::string& new_name) {
    if (!is_valid_brush_preset_name(old_name) ||
        !is_valid_brush_preset_name(new_name) ||
        old_name == new_name) {
        return false;
    }
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (brush_dir.empty()) {
        return false;
    }
    const fs::path old_path = fs::path(brush_dir) / (old_name + BRUSH_FILE_EXT);
    const fs::path new_path = fs::path(brush_dir) / (new_name + BRUSH_FILE_EXT);
    if (!fs::exists(old_path)) {
        return false;
    }

    BrushSettings loaded;
    if (!load_brush_preset_from_preferences(
            old_name,
            BrushSettings(),
            &loaded)) {
        return false;
    }
    loaded.name = new_name;
    if (!save_brush_preset_to_preferences_overwrite(new_name, loaded)) {
        return false;
    }
    if (fs::exists(new_path) && !fs::remove(old_path)) {
        return false;
    }
    return true;
}

bool delete_brush_preset_from_preferences(const std::string& preset_name) {
    if (!is_valid_brush_preset_name(preset_name)) {
        return false;
    }
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (brush_dir.empty()) {
        return false;
    }
    const fs::path path = fs::path(brush_dir) / (preset_name + BRUSH_FILE_EXT);
    if (!fs::exists(path)) {
        return false;
    }
    return fs::remove(path);
}

bool load_brush_preset_from_preferences(
    const std::string& preset_name,
    const BrushSettings& current_settings,
    BrushSettings* out_settings) {
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (brush_dir.empty()) {
        return false;
    }

    const std::string path = brush_dir + preset_name + BRUSH_FILE_EXT;
    std::vector<std::uint8_t> data;
    if (!Utilities::LoadFile(path.c_str(), data)) {
        ENGINE_LOG("load_brush_preset_from_preferences - failed to read preset: %s", path.c_str());
        return false;
    }
    if (!merge_preset_with_current_color(data, current_settings, out_settings)) {
        ENGINE_LOG("load_brush_preset_from_preferences - failed to decode preset: %s", preset_name.c_str());
        return false;
    }
    return true;
}

bool decode_brush_preset_payload(
    const char* data,
    std::size_t size,
    const BrushSettings& current_settings,
    BrushSettings* out_settings) {
    if (!data || size == 0u) {
        return false;
    }
    const auto* begin = reinterpret_cast<const std::uint8_t*>(data);
    const std::vector<std::uint8_t> bytes(begin, begin + size);
    return merge_preset_with_current_color(bytes, current_settings, out_settings);
}

std::vector<std::string> list_brush_presets_in_preferences() {
    std::vector<std::string> preset_names;
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (!brush_dir.empty() && std::filesystem::exists(brush_dir)) {
        for (const auto& entry : std::filesystem::directory_iterator(brush_dir)) {
            if (entry.path().extension() == BRUSH_FILE_EXT) {
                preset_names.push_back(entry.path().stem().generic_string());
            }
        }
    }
    std::sort(preset_names.begin(), preset_names.end());
    return preset_names;
}

} // namespace AnimationAPP
