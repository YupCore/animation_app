#pragma once

#include "brush_engine/brush.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

bool save_brush_preset_to_preferences(
    const std::string& preset_name,
    const BrushSettings& settings);

bool save_brush_preset_to_preferences_overwrite(
    const std::string& preset_name,
    const BrushSettings& settings);

bool rename_brush_preset_in_preferences(
    const std::string& old_name,
    const std::string& new_name);

bool delete_brush_preset_from_preferences(const std::string& preset_name);

bool is_valid_brush_preset_name(const std::string& preset_name);

bool load_brush_preset_from_preferences(
    const std::string& preset_name,
    const BrushSettings& current_settings,
    BrushSettings* out_settings);

bool decode_brush_preset_payload(
    const char* data,
    std::size_t size,
    const BrushSettings& current_settings,
    BrushSettings* out_settings);

BrushSettings make_default_brush_settings();
BrushSettings make_smudge_tool_brush_settings();
BrushSettings make_blur_tool_brush_settings();
BrushSettings make_liquify_tool_brush_settings();
BrushSettings make_fill_tool_brush_settings();
void ensure_default_brush_presets_in_preferences();

std::vector<std::string> list_brush_presets_in_preferences();

} // namespace AnimationAPP
