#include "gpu/effect_shader_compiler.h"

#include "common/utilities.h"

#include <cctype>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_set>

namespace AnimationAPP {
namespace {

constexpr char kDefaultVertexPath[] = "assets/shaders/composite.vert";
constexpr char kDefaultMeshVertexPath[] = "assets/shaders/effect_mesh.vert";
constexpr char kAppTimeSeconds[] = "app_timeSeconds";
constexpr char kAppFrameIndex[] = "app_frameIndex";
constexpr char kAppFrameRate[] = "app_frameRate";
constexpr char kAppInputResolution[] = "app_inputResolution";
constexpr char kAppInputTexelSize[] = "app_inputTexelSize";
constexpr char kAppOutputResolution[] = "app_outputResolution";
constexpr char kAppOutputTexelSize[] = "app_outputTexelSize";
constexpr char kAppCompositionResolution[] = "app_compositionResolution";
constexpr char kAppCompositionTexelSize[] = "app_compositionTexelSize";
constexpr char kAppLayerResolution[] = "app_layerResolution";
constexpr char kAppLayerTexelSize[] = "app_layerTexelSize";
constexpr char kAppSourceTextureResolution[] = "app_sourceTextureResolution";
constexpr char kAppSourceTextureTexelSize[] = "app_sourceTextureTexelSize";
constexpr char kAppSourceOrigin[] = "app_sourceOrigin";
constexpr char kAppSourceFullRect[] = "app_sourceFullRect";
constexpr char kAppSourceVisibleRect[] = "app_sourceVisibleRect";
constexpr char kAppSourceSampleRect[] = "app_sourceSampleRect";
constexpr char kAppSourceClipRect[] = "app_sourceClipRect";
constexpr char kAppLayerToComposition[] = "app_layerToComposition";
constexpr char kAppCompositionToLayer[] = "app_compositionToLayer";
constexpr char kAppLayerToSource[] = "app_layerToSource";
constexpr char kAppSourceToLayer[] = "app_sourceToLayer";

struct PreprocessState {
    std::filesystem::path package_root;
    std::filesystem::path shader_root;
    int next_source_id = 1;
    std::vector<EffectShaderSourceMapEntry> source_map;
    std::unordered_set<std::string> active_stack;
};

struct PreprocessResult {
    std::string source;
    std::vector<EffectShaderSourceMapEntry> source_map;
};

[[nodiscard]] EffectShaderCompileError make_compile_error(
    const std::filesystem::path& source_path,
    std::string message)
{
    return EffectShaderCompileError{source_path, std::move(message)};
}

[[nodiscard]] bool path_has_parent_escape(const std::filesystem::path& path)
{
    for (const auto& part : path) {
        if (part == "..") {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool is_safe_relative_package_path(
    const std::filesystem::path& path)
{
    return !path.empty() &&
           !path.is_absolute() &&
           !path.has_root_name() &&
           !path.has_root_directory() &&
           !path_has_parent_escape(path);
}

[[nodiscard]] std::string trim_left(std::string_view text)
{
    std::size_t index = 0;
    while (index < text.size() &&
           std::isspace(static_cast<unsigned char>(text[index])) != 0) {
        ++index;
    }
    return std::string(text.substr(index));
}

[[nodiscard]] bool line_has_version_directive(std::string_view line)
{
    const std::string trimmed = trim_left(line);
    return trimmed.rfind("#version", 0) == 0;
}

[[nodiscard]] std::optional<std::string> read_text_file(
    const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::nullopt;
    }
    return std::string(
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>());
}

[[nodiscard]] bool strip_comments_for_token_scan(
    std::string_view source,
    std::string* out)
{
    if (out == nullptr) {
        return false;
    }
    out->clear();
    out->reserve(source.size());
    bool in_line_comment = false;
    bool in_block_comment = false;
    for (std::size_t index = 0; index < source.size(); ++index) {
        const char current = source[index];
        const char next = index + 1u < source.size() ? source[index + 1u] : '\0';
        if (in_line_comment) {
            if (current == '\n') {
                in_line_comment = false;
                out->push_back(current);
            }
            continue;
        }
        if (in_block_comment) {
            if (current == '*' && next == '/') {
                in_block_comment = false;
                ++index;
            }
            continue;
        }
        if (current == '/' && next == '/') {
            in_line_comment = true;
            ++index;
            continue;
        }
        if (current == '/' && next == '*') {
            in_block_comment = true;
            ++index;
            continue;
        }
        out->push_back(current);
    }
    return true;
}

[[nodiscard]] bool contains_token(
    std::string_view source,
    std::string_view token)
{
    std::size_t cursor = 0;
    while ((cursor = source.find(token, cursor)) != std::string_view::npos) {
        const bool left_ok =
            cursor == 0 ||
            (!std::isalnum(static_cast<unsigned char>(source[cursor - 1u])) &&
             source[cursor - 1u] != '_');
        const std::size_t end = cursor + token.size();
        const bool right_ok =
            end >= source.size() ||
            (!std::isalnum(static_cast<unsigned char>(source[end])) &&
             source[end] != '_');
        if (left_ok && right_ok) {
            return true;
        }
        cursor = end;
    }
    return false;
}

[[nodiscard]] bool references_time_uniforms(std::string_view source)
{
    std::string stripped;
    if (!strip_comments_for_token_scan(source, &stripped)) {
        return false;
    }
    return contains_token(stripped, kAppTimeSeconds) ||
           contains_token(stripped, kAppFrameIndex) ||
           contains_token(stripped, kAppFrameRate);
}

[[nodiscard]] const char* glsl_uniform_type(EffectParameterType type)
{
    switch (type) {
        case EffectParameterType::Float:
        case EffectParameterType::Angle:
        case EffectParameterType::Percent:
            return "float";
        case EffectParameterType::Int:
        case EffectParameterType::Enum:
            return "int";
        case EffectParameterType::Bool:
            return "bool";
        case EffectParameterType::Color:
            return "vec4";
        case EffectParameterType::Vec2:
            return "vec2";
    }
    return "float";
}

[[nodiscard]] std::string build_preprocessor_define_block(
    const EffectShaderCompileRequest& request)
{
    std::ostringstream output;
    for (const auto& entry : request.preprocessor_defines) {
        output << "#define " << entry.first << ' ' << entry.second << '\n';
    }
    return output.str();
}

[[nodiscard]] std::variant<std::string, EffectShaderCompileError>
inject_defines_after_version(
    std::string source,
    const EffectShaderCompileRequest& request,
    const std::filesystem::path& source_path)
{
    if (request.preprocessor_defines.empty()) {
        return source;
    }
    const std::size_t line_end = source.find('\n');
    const std::string version_line =
        line_end == std::string::npos ? source : source.substr(0u, line_end);
    if (!line_has_version_directive(version_line)) {
        return make_compile_error(
            source_path,
            "shader source is missing a leading #version line");
    }
    std::string output = version_line + '\n' + build_preprocessor_define_block(request);
    if (line_end != std::string::npos && line_end + 1u < source.size()) {
        output += source.substr(line_end + 1u);
    }
    return output;
}

[[nodiscard]] bool parse_include_directive(
    std::string_view line,
    bool* out_is_app_include,
    std::filesystem::path* out_include_path)
{
    const std::size_t include_pos = line.find("#include");
    if (include_pos == std::string_view::npos) {
        return false;
    }

    const std::size_t quote_begin = line.find('"', include_pos);
    const std::size_t angle_begin = line.find('<', include_pos);
    if (quote_begin != std::string_view::npos &&
        (angle_begin == std::string_view::npos || quote_begin < angle_begin)) {
        const std::size_t quote_end = line.find('"', quote_begin + 1u);
        if (quote_end == std::string_view::npos) {
            return false;
        }
        if (out_is_app_include != nullptr) {
            *out_is_app_include = false;
        }
        if (out_include_path != nullptr) {
            *out_include_path = std::filesystem::path(
                std::string(line.substr(quote_begin + 1u, quote_end - quote_begin - 1u)));
        }
        return true;
    }

    if (angle_begin == std::string_view::npos) {
        return false;
    }
    const std::size_t angle_end = line.find('>', angle_begin + 1u);
    if (angle_end == std::string_view::npos) {
        return false;
    }
    if (out_is_app_include != nullptr) {
        *out_is_app_include = true;
    }
    if (out_include_path != nullptr) {
        *out_include_path = std::filesystem::path(
            std::string(line.substr(angle_begin + 1u, angle_end - angle_begin - 1u)));
    }
    return true;
}

[[nodiscard]] std::variant<std::filesystem::path, EffectShaderCompileError>
resolve_package_shader_path(
    const std::filesystem::path& package_root,
    const std::filesystem::path& relative_path)
{
    if (!is_safe_relative_package_path(relative_path)) {
        return make_compile_error(
            relative_path,
            "path escapes the package root");
    }
    const std::filesystem::path absolute_path =
        (package_root / relative_path).lexically_normal();
    if (!std::filesystem::is_regular_file(absolute_path)) {
        return make_compile_error(
            relative_path,
            "file does not exist");
    }
    return absolute_path;
}

[[nodiscard]] std::variant<std::filesystem::path, EffectShaderCompileError>
resolve_include_path(
    const std::filesystem::path& package_root,
    const std::filesystem::path& shader_root,
    bool is_app_include,
    const std::filesystem::path& include_path)
{
    if (!is_safe_relative_package_path(include_path)) {
        return make_compile_error(include_path, "include path escapes the package root");
    }

    if (is_app_include) {
        const std::string include_string = include_path.generic_string();
        if (include_string.rfind("app/", 0) != 0) {
            return make_compile_error(include_path, "unsupported engine include");
        }
        const std::filesystem::path absolute_path =
            (shader_root / include_path).lexically_normal();
        if (!std::filesystem::is_regular_file(absolute_path)) {
            return make_compile_error(include_path, "engine include file does not exist");
        }
        return absolute_path;
    }

    return resolve_package_shader_path(package_root, include_path);
}

[[nodiscard]] int register_source_file(
    PreprocessState& state,
    const std::filesystem::path& path)
{
    const int source_id = state.next_source_id++;
    state.source_map.push_back(EffectShaderSourceMapEntry{source_id, path});
    return source_id;
}

[[nodiscard]] std::variant<std::string, EffectShaderCompileError>
preprocess_shader_file(
    PreprocessState& state,
    const std::filesystem::path& absolute_path)
{
    const std::string canonical_path = absolute_path.generic_string();
    if (!state.active_stack.insert(canonical_path).second) {
        return make_compile_error(absolute_path, "include cycle detected");
    }

    const auto active_guard = [&state, &canonical_path]() {
        state.active_stack.erase(canonical_path);
    };

    const std::optional<std::string> loaded_source = read_text_file(absolute_path);
    if (!loaded_source.has_value()) {
        active_guard();
        return make_compile_error(absolute_path, "failed to read shader source");
    }

    const int source_id = register_source_file(state, absolute_path);
    std::istringstream input(*loaded_source);
    std::ostringstream output;
    output << "#line 1 " << source_id << '\n';

    std::string line;
    int line_number = 1;
    while (std::getline(input, line)) {
        if (line_has_version_directive(line)) {
            active_guard();
            return make_compile_error(
                absolute_path,
                "shader source must not declare #version");
        }

        bool is_app_include = false;
        std::filesystem::path include_path;
        if (!parse_include_directive(line, &is_app_include, &include_path)) {
            output << line << '\n';
            ++line_number;
            continue;
        }

        const auto resolved_include = resolve_include_path(
            state.package_root,
            state.shader_root,
            is_app_include,
            include_path);
        if (std::holds_alternative<EffectShaderCompileError>(resolved_include)) {
            active_guard();
            return std::get<EffectShaderCompileError>(resolved_include);
        }

        const auto child_source = preprocess_shader_file(
            state,
            std::get<std::filesystem::path>(resolved_include));
        if (std::holds_alternative<EffectShaderCompileError>(child_source)) {
            active_guard();
            return std::get<EffectShaderCompileError>(child_source);
        }

        output << std::get<std::string>(child_source);
        output << "#line " << (line_number + 1) << " " << source_id << '\n';
        ++line_number;
    }

    active_guard();
    return output.str();
}

[[nodiscard]] std::variant<PreprocessResult, EffectShaderCompileError>
preprocess_package_shader(
    const std::filesystem::path& package_root,
    const std::filesystem::path& shader_root,
    const std::filesystem::path& relative_path)
{
    const auto resolved_root = resolve_package_shader_path(package_root, relative_path);
    if (std::holds_alternative<EffectShaderCompileError>(resolved_root)) {
        return std::get<EffectShaderCompileError>(resolved_root);
    }

    PreprocessState state;
    state.package_root = package_root;
    state.shader_root = shader_root;
    const auto preprocessed_source = preprocess_shader_file(
        state,
        std::get<std::filesystem::path>(resolved_root));
    if (std::holds_alternative<EffectShaderCompileError>(preprocessed_source)) {
        return std::get<EffectShaderCompileError>(preprocessed_source);
    }

    return PreprocessResult{
        std::get<std::string>(preprocessed_source),
        std::move(state.source_map),
    };
}

[[nodiscard]] std::optional<std::string> load_engine_shader_source(
    const std::filesystem::path& shader_root,
    std::string_view relative_path)
{
    return read_text_file(shader_root / std::filesystem::path(relative_path));
}

[[nodiscard]] std::string build_fragment_shader_source(
    const EffectShaderCompileRequest& request,
    std::string_view preprocessed_source)
{
    std::ostringstream output;
    output << "#version 330 core\n";
    output << build_preprocessor_define_block(request);
    output << "in vec2 fragmentUv;\n";
    output << "layout(location = 0) out vec4 FragColor;\n";

    std::set<std::string, std::less<>> sampler_uniforms(
        request.sampler_keys.begin(),
        request.sampler_keys.end());
    for (const std::string& sampler_key : sampler_uniforms) {
        output << "uniform sampler2D "
               << make_effect_uniform_name(sampler_key)
               << ";\n";
    }

    std::set<std::string, std::less<>> parameter_uniforms;
    for (const EffectShaderParameterBinding& binding : request.parameter_bindings) {
        if (!parameter_uniforms.insert(binding.uniform_name).second) {
            continue;
        }
        output << "uniform " << glsl_uniform_type(binding.type) << ' '
               << binding.uniform_name << ";\n";
    }

    std::set<std::string, std::less<>> setting_uniforms;
    for (const EffectShaderSettingBinding& binding : request.setting_bindings) {
        if (!setting_uniforms.insert(binding.uniform_name).second) {
            continue;
        }
        output << "uniform " << glsl_uniform_type(binding.type) << ' '
               << binding.uniform_name << ";\n";
    }

    if (request.time_dependent) {
        output << "uniform float " << kAppTimeSeconds << ";\n";
        output << "uniform int " << kAppFrameIndex << ";\n";
        output << "uniform float " << kAppFrameRate << ";\n";
    }

    output << "void app_main();\n";
    output << preprocessed_source << '\n';
    output << "void main() {\n";
    output << "    FragColor = vec4(0.0);\n";
    output << "    app_main();\n";
    output << "}\n";
    return output.str();
}

[[nodiscard]] std::variant<std::string, EffectShaderCompileError>
build_vertex_shader_source(
    const EffectShaderCompileRequest& request,
    const std::filesystem::path& shader_root,
    std::vector<EffectShaderSourceMapEntry>* out_source_map)
{
    if (out_source_map != nullptr) {
        out_source_map->clear();
    }

    if (!request.vertex_path.has_value()) {
        const char* default_vertex_relative_path =
            request.geometry_kind == EffectShaderGeometryKind::Mesh2d
                ? "effect_mesh.vert"
                : "composite.vert";
        const std::optional<std::string> vertex_source =
            load_engine_shader_source(shader_root, default_vertex_relative_path);
        if (!vertex_source.has_value()) {
            return make_compile_error(
                std::filesystem::path(
                    request.geometry_kind == EffectShaderGeometryKind::Mesh2d
                        ? kDefaultMeshVertexPath
                        : kDefaultVertexPath),
                "failed to load default vertex shader");
        }
        return inject_defines_after_version(
            *vertex_source,
            request,
            std::filesystem::path(
                request.geometry_kind == EffectShaderGeometryKind::Mesh2d
                    ? kDefaultMeshVertexPath
                    : kDefaultVertexPath));
    }

    const auto preprocessed_vertex = preprocess_package_shader(
        request.package_root,
        shader_root,
        *request.vertex_path);
    if (std::holds_alternative<EffectShaderCompileError>(preprocessed_vertex)) {
        return std::get<EffectShaderCompileError>(preprocessed_vertex);
    }

    PreprocessResult result = std::get<PreprocessResult>(std::move(preprocessed_vertex));
    if (out_source_map != nullptr) {
        *out_source_map = result.source_map;
    }
    return std::string("#version 330 core\n") +
           build_preprocessor_define_block(request) + result.source;
}

[[nodiscard]] EffectShaderUniformTable collect_uniform_locations(
    CompiledEffectProgram& program,
    const EffectShaderCompileRequest& request)
{
    EffectShaderUniformTable table;
    std::set<std::string, std::less<>> sampler_uniforms(
        request.sampler_keys.begin(),
        request.sampler_keys.end());
    for (const std::string& sampler_key : sampler_uniforms) {
        const std::string uniform_name = make_effect_uniform_name(sampler_key);
        table.sampler_uniforms.emplace(
            uniform_name,
            program.shader.getUniformLocation(uniform_name.c_str()));
    }

    std::set<std::string, std::less<>> parameter_uniforms;
    for (const EffectShaderParameterBinding& binding : request.parameter_bindings) {
        if (!parameter_uniforms.insert(binding.uniform_name).second) {
            continue;
        }
        table.parameter_uniforms.emplace(
            binding.uniform_name,
            program.shader.getUniformLocation(binding.uniform_name.c_str()));
    }

    std::set<std::string, std::less<>> setting_uniforms;
    for (const EffectShaderSettingBinding& binding : request.setting_bindings) {
        if (!setting_uniforms.insert(binding.uniform_name).second) {
            continue;
        }
        table.setting_uniforms.emplace(
            binding.uniform_name,
            program.shader.getUniformLocation(binding.uniform_name.c_str()));
    }

    table.time_seconds = program.shader.getUniformLocation(kAppTimeSeconds);
    table.frame_index = program.shader.getUniformLocation(kAppFrameIndex);
    table.frame_rate = program.shader.getUniformLocation(kAppFrameRate);
    table.input_resolution = program.shader.getUniformLocation(kAppInputResolution);
    table.input_texel_size = program.shader.getUniformLocation(kAppInputTexelSize);
    table.output_resolution = program.shader.getUniformLocation(kAppOutputResolution);
    table.output_texel_size = program.shader.getUniformLocation(kAppOutputTexelSize);
    table.composition_resolution =
        program.shader.getUniformLocation(kAppCompositionResolution);
    table.composition_texel_size =
        program.shader.getUniformLocation(kAppCompositionTexelSize);
    table.layer_resolution = program.shader.getUniformLocation(kAppLayerResolution);
    table.layer_texel_size = program.shader.getUniformLocation(kAppLayerTexelSize);
    table.source_texture_resolution =
        program.shader.getUniformLocation(kAppSourceTextureResolution);
    table.source_texture_texel_size =
        program.shader.getUniformLocation(kAppSourceTextureTexelSize);
    table.source_origin = program.shader.getUniformLocation(kAppSourceOrigin);
    table.source_full_rect = program.shader.getUniformLocation(kAppSourceFullRect);
    table.source_visible_rect =
        program.shader.getUniformLocation(kAppSourceVisibleRect);
    table.source_sample_rect = program.shader.getUniformLocation(kAppSourceSampleRect);
    table.source_clip_rect = program.shader.getUniformLocation(kAppSourceClipRect);
    table.layer_to_composition =
        program.shader.getUniformLocation(kAppLayerToComposition);
    table.composition_to_layer =
        program.shader.getUniformLocation(kAppCompositionToLayer);
    table.layer_to_source = program.shader.getUniformLocation(kAppLayerToSource);
    table.source_to_layer = program.shader.getUniformLocation(kAppSourceToLayer);
    return table;
}

[[nodiscard]] bool validate_request_uniforms(
    const EffectShaderCompileRequest& request,
    EffectShaderCompileError* out_error)
{
    for (const std::string& sampler_key : request.sampler_keys) {
        const std::string uniform_name = make_effect_uniform_name(sampler_key);
        if (!is_valid_glsl_identifier(uniform_name)) {
            if (out_error != nullptr) {
                *out_error = make_compile_error(
                    request.fragment_path,
                    "sample key does not produce a valid sampler uniform");
            }
            return false;
        }
    }

    for (const EffectShaderParameterBinding& binding : request.parameter_bindings) {
        if (!is_valid_glsl_identifier(binding.uniform_name)) {
            if (out_error != nullptr) {
                *out_error = make_compile_error(
                    request.fragment_path,
                    "parameter uniform name is not a valid GLSL identifier");
            }
            return false;
        }
    }

    for (const EffectShaderSettingBinding& binding : request.setting_bindings) {
        if (!is_valid_glsl_identifier(binding.uniform_name)) {
            if (out_error != nullptr) {
                *out_error = make_compile_error(
                    request.fragment_path,
                    "setting uniform name is not a valid GLSL identifier");
            }
            return false;
        }
    }

    for (const auto& define : request.preprocessor_defines) {
        if (!is_valid_glsl_identifier(define.first)) {
            if (out_error != nullptr) {
                *out_error = make_compile_error(
                    request.fragment_path,
                    "specialization define name is not a valid GLSL identifier");
            }
            return false;
        }
        if (define.second.find_first_of("\r\n") != std::string::npos) {
            if (out_error != nullptr) {
                *out_error = make_compile_error(
                    request.fragment_path,
                    "specialization define value must be single-line");
            }
            return false;
        }
    }

    return true;
}

}  // namespace

std::variant<CompiledEffectProgram, EffectShaderCompileError>
compile_effect_program(const EffectShaderCompileRequest& request)
{
    if (!is_safe_relative_package_path(request.fragment_path)) {
        return make_compile_error(
            request.fragment_path,
            "path escapes the package root");
    }
    if (request.vertex_path.has_value() &&
        !is_safe_relative_package_path(*request.vertex_path)) {
        return make_compile_error(
            *request.vertex_path,
            "path escapes the package root");
    }

    EffectShaderCompileError request_error;
    if (!validate_request_uniforms(request, &request_error)) {
        return request_error;
    }

    const std::filesystem::path shader_root =
        std::filesystem::path(Utilities::getAssetsBasePath()) / "shaders";

    const auto fragment_result = preprocess_package_shader(
        request.package_root,
        shader_root,
        request.fragment_path);
    if (std::holds_alternative<EffectShaderCompileError>(fragment_result)) {
        return std::get<EffectShaderCompileError>(fragment_result);
    }

    PreprocessResult fragment = std::get<PreprocessResult>(std::move(fragment_result));
    if (!request.time_dependent &&
        references_time_uniforms(fragment.source)) {
        return make_compile_error(
            request.fragment_path,
            "shader references time uniforms but timeDependent is false");
    }

    std::vector<EffectShaderSourceMapEntry> vertex_source_map;
    const auto vertex_source_result =
        build_vertex_shader_source(request, shader_root, &vertex_source_map);
    if (std::holds_alternative<EffectShaderCompileError>(vertex_source_result)) {
        return std::get<EffectShaderCompileError>(vertex_source_result);
    }

    CompiledEffectProgram program;
    program.vertex_source = std::get<std::string>(std::move(vertex_source_result));
    program.fragment_source =
        build_fragment_shader_source(request, fragment.source);
    program.vertex_source_map = std::move(vertex_source_map);
    program.fragment_source_map = std::move(fragment.source_map);

    const std::string debug_name =
        request.debug_name.empty()
        ? request.fragment_path.stem().string()
        : request.debug_name;
    program.shader.setName(debug_name);
    program.shader.setSourceNames(
        request.vertex_path.has_value()
            ? request.vertex_path->generic_string()
            : std::string(
                  request.geometry_kind == EffectShaderGeometryKind::Mesh2d
                      ? kDefaultMeshVertexPath
                      : kDefaultVertexPath),
        request.fragment_path.generic_string());
    if (!program.shader.loadFromSource(
            program.vertex_source,
            program.fragment_source)) {
        return make_compile_error(
            request.fragment_path,
            "shader compilation or link failed");
    }

    program.uniforms = collect_uniform_locations(program, request);
    return program;
}

}  // namespace AnimationAPP
