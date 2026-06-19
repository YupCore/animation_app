#pragma once

#include "gpu/shader.h"
#include "project/effect_package.h"

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace AnimationAPP {

enum class EffectShaderGeometryKind : std::uint8_t {
    Fullscreen = 0u,
    Mesh2d = 1u,
};

struct EffectShaderParameterBinding {
    std::string uniform_name;
    EffectParameterType type = EffectParameterType::Float;
};

struct EffectShaderSettingBinding {
    std::string uniform_name;
    EffectParameterType type = EffectParameterType::Float;
};

struct EffectShaderCompileRequest {
    std::filesystem::path package_root;
    std::optional<std::filesystem::path> vertex_path;
    std::filesystem::path fragment_path;
    std::vector<std::string> sampler_keys;
    std::vector<std::pair<std::string, std::string>> preprocessor_defines;
    std::vector<EffectShaderParameterBinding> parameter_bindings;
    std::vector<EffectShaderSettingBinding> setting_bindings;
    EffectShaderGeometryKind geometry_kind = EffectShaderGeometryKind::Fullscreen;
    bool time_dependent = false;
    std::string debug_name;
};

struct EffectShaderSourceMapEntry {
    int source_id = 0;
    std::filesystem::path path;
};

struct EffectShaderUniformTable {
    std::unordered_map<std::string, GLint> sampler_uniforms;
    std::unordered_map<std::string, GLint> parameter_uniforms;
    std::unordered_map<std::string, GLint> setting_uniforms;
    GLint input_resolution = -1;
    GLint input_texel_size = -1;
    GLint output_resolution = -1;
    GLint output_texel_size = -1;
    GLint composition_resolution = -1;
    GLint composition_texel_size = -1;
    GLint layer_resolution = -1;
    GLint layer_texel_size = -1;
    GLint source_texture_resolution = -1;
    GLint source_texture_texel_size = -1;
    GLint source_origin = -1;
    GLint source_full_rect = -1;
    GLint source_visible_rect = -1;
    GLint source_sample_rect = -1;
    GLint source_clip_rect = -1;
    GLint layer_to_composition = -1;
    GLint composition_to_layer = -1;
    GLint layer_to_source = -1;
    GLint source_to_layer = -1;
    GLint time_seconds = -1;
    GLint frame_index = -1;
    GLint frame_rate = -1;
};

struct CompiledEffectProgram {
    Shader shader;
    std::string vertex_source;
    std::string fragment_source;
    std::vector<EffectShaderSourceMapEntry> vertex_source_map;
    std::vector<EffectShaderSourceMapEntry> fragment_source_map;
    EffectShaderUniformTable uniforms;
};

struct EffectShaderCompileError {
    std::filesystem::path source_path;
    std::string message;
};

[[nodiscard]] std::variant<CompiledEffectProgram, EffectShaderCompileError>
compile_effect_program(const EffectShaderCompileRequest& request);

}  // namespace AnimationAPP
