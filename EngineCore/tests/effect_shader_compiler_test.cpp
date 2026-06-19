#ifdef _WIN32

#include "gl_test_fixture.h"

#include "gpu/effect_shader_compiler.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

namespace fs = std::filesystem;

namespace {

bool shader_api_available() {
    return GLAD_GL_VERSION_2_0 != 0 && glCreateShader != nullptr;
}

fs::path unique_temp_root(const char* stem) {
    return fs::temp_directory_path() /
           (std::string("animation_app_effect_shader_compiler_") + stem + "_" +
            std::to_string(
                static_cast<long long>(
                    std::chrono::steady_clock::now().time_since_epoch().count())));
}

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

struct TempPackageDir {
    explicit TempPackageDir(const char* stem)
        : root(unique_temp_root(stem)) {
        fs::remove_all(root);
        fs::create_directories(root);
    }

    ~TempPackageDir() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }

    fs::path root;
};

AnimationAPP::EffectShaderCompileRequest make_request(
    const fs::path& package_root,
    const char* fragment_path,
    bool time_dependent = false) {
    AnimationAPP::EffectShaderCompileRequest request;
    request.package_root = package_root;
    request.fragment_path = fragment_path;
    request.geometry_kind = AnimationAPP::EffectShaderGeometryKind::Fullscreen;
    request.sampler_keys = {"source"};
    request.time_dependent = time_dependent;
    request.debug_name = "effect_shader_compiler_test";
    return request;
}

class EffectShaderCompilerTest : public animationapp_test::GlTestFixture {};

}  // namespace

TEST_F(EffectShaderCompilerTest, InjectsAppMainWrapper) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("wrapper");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    app_outColor = texture(u_source, app_uv);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_TRUE(program.shader.isValid());
    EXPECT_NE(program.fragment_source.find("uniform sampler2D u_source;"), std::string::npos);
    EXPECT_NE(program.fragment_source.find("void main() {"), std::string::npos);
    const auto sampler_it = program.uniforms.sampler_uniforms.find("u_source");
    ASSERT_NE(sampler_it, program.uniforms.sampler_uniforms.end());
    EXPECT_GE(sampler_it->second, 0);
}

TEST_F(EffectShaderCompilerTest, InjectsTimeUniformsOnlyWhenTimeDependent) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("time_enabled");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    float v = app_timeSeconds + float(app_frameIndex) + app_frameRate;\n"
        "    app_outColor = vec4(vec3(v), 1.0);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag", true));
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_NE(program.fragment_source.find("uniform float app_timeSeconds;"), std::string::npos);
    EXPECT_NE(program.fragment_source.find("uniform int app_frameIndex;"), std::string::npos);
    EXPECT_NE(program.fragment_source.find("uniform float app_frameRate;"), std::string::npos);
}

TEST_F(EffectShaderCompilerTest, RejectsTimeUniformReferenceWhenNotTimeDependent) {
    TempPackageDir package("time_disabled");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    app_outColor = vec4(vec3(app_timeSeconds), 1.0);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag", false));
    ASSERT_TRUE(
        std::holds_alternative<AnimationAPP::EffectShaderCompileError>(result));
    const AnimationAPP::EffectShaderCompileError& error =
        std::get<AnimationAPP::EffectShaderCompileError>(result);
    EXPECT_NE(error.message.find("time uniforms"), std::string::npos);
}

TEST_F(EffectShaderCompilerTest, InjectsUniformPerSampleKey) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("sample_uniform");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    app_outColor = texture(u_source, app_uv);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    const auto sampler_it = program.uniforms.sampler_uniforms.find("u_source");
  ASSERT_NE(sampler_it, program.uniforms.sampler_uniforms.end());
  EXPECT_GE(sampler_it->second, 0);
}

TEST_F(EffectShaderCompilerTest, InjectsSpecializationDefinesAndExpandedContextUniforms) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("specialization_context");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    vec2 composition_pixel = app_layer_to_composition_pixel(vec2(1.0, 2.0));\n"
        "    vec2 source_pixel = app_layer_to_source_pixel(vec2(3.0, 4.0));\n"
        "    app_outColor = vec4(\n"
        "        float(APP_TAPS) / app_layerResolution.x,\n"
        "        composition_pixel.x,\n"
        "        source_pixel.y,\n"
        "        1.0);\n"
        "}\n");

    AnimationAPP::EffectShaderCompileRequest request =
        make_request(package.root, "shaders/main.frag");
    request.preprocessor_defines.push_back({"APP_TAPS", "8"});

    auto result = AnimationAPP::compile_effect_program(request);
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_NE(program.fragment_source.find("#define APP_TAPS 8"), std::string::npos);
    EXPECT_NE(
        program.fragment_source.find("uniform vec2 app_compositionResolution;"),
        std::string::npos);
    EXPECT_NE(
        program.fragment_source.find("uniform vec4 app_sourceSampleRect;"),
        std::string::npos);
    EXPECT_NE(
        program.fragment_source.find("uniform mat3 app_layerToComposition;"),
        std::string::npos);
    EXPECT_NE(
        program.fragment_source.find("uniform mat3 app_sourceToLayer;"),
        std::string::npos);
    EXPECT_GE(program.uniforms.layer_to_composition, 0);
    EXPECT_GE(program.uniforms.layer_to_source, 0);
}

TEST_F(EffectShaderCompilerTest, DetectsIncludeCycle) {
    TempPackageDir package("cycle");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include \"include/a.glsl\"\n"
        "void app_main() {\n"
        "    app_outColor = vec4(1.0);\n"
        "}\n");
    write_text(package.root / "include" / "a.glsl", "#include \"include/b.glsl\"\n");
    write_text(package.root / "include" / "b.glsl", "#include \"include/a.glsl\"\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(
        std::holds_alternative<AnimationAPP::EffectShaderCompileError>(result));
    const AnimationAPP::EffectShaderCompileError& error =
        std::get<AnimationAPP::EffectShaderCompileError>(result);
    EXPECT_NE(error.message.find("include cycle"), std::string::npos);
}

TEST_F(EffectShaderCompilerTest, RejectsPathEscape) {
    TempPackageDir package("escape");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include \"../escape.glsl\"\n"
        "void app_main() {\n"
        "    app_outColor = vec4(1.0);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(
        std::holds_alternative<AnimationAPP::EffectShaderCompileError>(result));
    const AnimationAPP::EffectShaderCompileError& error =
        std::get<AnimationAPP::EffectShaderCompileError>(result);
    EXPECT_NE(error.message.find("escapes the package root"), std::string::npos);
}

TEST_F(EffectShaderCompilerTest, RejectsVersionDirective) {
    TempPackageDir package("version");
    write_text(
        package.root / "shaders" / "main.frag",
        "#version 330\n"
        "void app_main() {\n"
        "    app_outColor = vec4(1.0);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(
        std::holds_alternative<AnimationAPP::EffectShaderCompileError>(result));
    const AnimationAPP::EffectShaderCompileError& error =
        std::get<AnimationAPP::EffectShaderCompileError>(result);
    EXPECT_NE(error.message.find("#version"), std::string::npos);
}

TEST_F(EffectShaderCompilerTest, PreservesLineNumbers) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("line_numbers");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "#include \"include/helpers.glsl\"\n"
        "void app_main() {\n"
        "    app_outColor = helper_color();\n"
        "}\n");
    write_text(
        package.root / "include" / "helpers.glsl",
        "vec4 helper_color() {\n"
        "    return vec4(1.0);\n"
        "}\n");

    auto result = AnimationAPP::compile_effect_program(
        make_request(package.root, "shaders/main.frag"));
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_NE(program.fragment_source.find("#line 1 "), std::string::npos);
    ASSERT_GE(program.fragment_source_map.size(), 2u);

    bool found_main = false;
    bool found_include = false;
    for (const AnimationAPP::EffectShaderSourceMapEntry& entry :
         program.fragment_source_map) {
        if (entry.path.filename() == "main.frag") {
            found_main = true;
        }
        if (entry.path.filename() == "helpers.glsl") {
            found_include = true;
        }
    }
    EXPECT_TRUE(found_main);
    EXPECT_TRUE(found_include);
}

TEST_F(EffectShaderCompilerTest, CompilesDefaultMeshVertexShader) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("mesh_default_vertex");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    app_outColor = texture(u_source, app_uv);\n"
        "}\n");

    AnimationAPP::EffectShaderCompileRequest request =
        make_request(package.root, "shaders/main.frag");
    request.geometry_kind = AnimationAPP::EffectShaderGeometryKind::Mesh2d;

    auto result = AnimationAPP::compile_effect_program(request);
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_TRUE(program.shader.isValid());
    EXPECT_NE(program.vertex_source.find("layout(location = 1) in vec2 a_uv0;"),
              std::string::npos);
}

TEST_F(EffectShaderCompilerTest, CompilesCustomMeshVertexShader) {
    if (!shader_api_available()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    TempPackageDir package("mesh_custom_vertex");
    write_text(
        package.root / "shaders" / "main.frag",
        "#include <app/common.glsl>\n"
        "void app_main() {\n"
        "    app_outColor = texture(u_source, app_uv);\n"
        "}\n");
    write_text(
        package.root / "shaders" / "warp.vert",
        "layout(location = 0) in vec2 a_positionUv;\n"
        "layout(location = 1) in vec2 a_uv0;\n"
        "out vec2 fragmentUv;\n"
        "void main() {\n"
        "    fragmentUv = a_uv0;\n"
        "    gl_Position = vec4(a_positionUv * 2.0 - 1.0, 0.0, 1.0);\n"
        "}\n");

    AnimationAPP::EffectShaderCompileRequest request =
        make_request(package.root, "shaders/main.frag");
    request.geometry_kind = AnimationAPP::EffectShaderGeometryKind::Mesh2d;
    request.vertex_path = "shaders/warp.vert";

    auto result = AnimationAPP::compile_effect_program(request);
    ASSERT_TRUE(std::holds_alternative<AnimationAPP::CompiledEffectProgram>(result));

    const AnimationAPP::CompiledEffectProgram& program =
        std::get<AnimationAPP::CompiledEffectProgram>(result);
    EXPECT_TRUE(program.shader.isValid());
    EXPECT_NE(program.vertex_source.find("layout(location = 0) in vec2 a_positionUv;"),
              std::string::npos);
}

#endif  // _WIN32
