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
    std::vector<EffectShaderParameterBinding> parameter_bindings;
    std::vector<EffectShaderSettingBinding> setting_bindings;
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
