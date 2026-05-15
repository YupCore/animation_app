#include "brush_engine/brush_preset_store.h"

#include "brush_engine/brush_preset.h"
#include "core/constants.h"
#include "platform/log.h"
#include "utils/utilities.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace AnimationAPP {
namespace {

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

bool save_brush_preset_to_preferences(
    const std::string& preset_name,
    const BrushSettings& settings) {
    const std::string brush_dir = Utilities::getPrefDir("brushes/");
    if (brush_dir.empty()) {
        return false;
    }

    const std::string path = brush_dir + preset_name + BRUSH_FILE_EXT;
    if (std::filesystem::exists(path)) {
        return false;
    }
    const std::vector<std::uint8_t> data = BrushPreset::serialize(settings);
    if (data.empty()) {
        ENGINE_LOG("save_brush_preset_to_preferences - failed to serialize preset: %s", preset_name.c_str());
        return false;
    }
    std::ofstream file(path, std::ios::binary);
    if (!file.write(
            reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()))) {
        ENGINE_LOG("save_brush_preset_to_preferences - failed to write preset: %s", path.c_str());
        return false;
    }
    return true;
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
