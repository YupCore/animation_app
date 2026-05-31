#ifdef _WIN32

#include "wgl_test_context.h"

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"
#include "engine/engine_instance.h"
#include "rendering/brush_program_set.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/framebuffer_desc.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/gl/mesh.h"
#include "rendering/gl/shader.h"
#include "rendering/gl/texture.h"
#include "rendering/gl/uniform_buffer.h"
#include "rendering/raster_paint_targets.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "utils/utilities.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm.hpp>

namespace {

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string shader_assets_base_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

bool supports_shaders() {
    return GLAD_GL_VERSION_2_0 != 0 && glCreateShader != nullptr;
}

void reset_gl_render_device_shared_state() {
    for (int i = 0; i < 8; ++i) {
        AnimationAPP::GlRenderDevice::releaseSharedState();
        if (!AnimationAPP::GlRenderDevice::sharedStateReady()) {
            return;
        }
    }
}

struct LifecycleUniformLayout {
    float value[4] = {};
};

class GlLifecycleFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_context = std::make_unique<AnimationAPP::WglTestContext>();
        s_context_ready = s_context->initialize();
    }

    static void TearDownTestSuite() {
        s_context.reset();
        s_context_ready = false;
    }

    void SetUp() override {
        if (!s_context_ready || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }
        AnimationAPP::Utilities::setBasePaths(shader_assets_base_path(), "");
        reset_gl_render_device_shared_state();
        while (glGetError() != GL_NO_ERROR) {
        }
    }

    void TearDown() override {
        reset_gl_render_device_shared_state();
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_context_ready;
};

std::unique_ptr<AnimationAPP::WglTestContext> GlLifecycleFixture::s_context;
bool GlLifecycleFixture::s_context_ready = false;

static_assert(!std::is_copy_constructible_v<AnimationAPP::Mesh>);
static_assert(!std::is_copy_assignable_v<AnimationAPP::Mesh>);
static_assert(std::is_move_constructible_v<AnimationAPP::Mesh>);
static_assert(std::is_move_assignable_v<AnimationAPP::Mesh>);

} // namespace

TEST_F(GlLifecycleFixture, FramebufferDescriptorCreateExpectedDimensions) {
    AnimationAPP::FramebufferDesc desc;
    desc.with_depth = false;
    desc.color.target = GL_TEXTURE_2D;
    desc.color.width = 96;
    desc.color.height = 64;
    desc.color.internal_format = GL_RGBA8;
    desc.color.format = GL_RGBA;
    desc.color.type = GL_UNSIGNED_BYTE;
    desc.color.sampler.min_filter = GL_LINEAR;
    desc.color.sampler.mag_filter = GL_LINEAR;
    desc.color.sampler.wrap_s = GL_CLAMP_TO_EDGE;
    desc.color.sampler.wrap_t = GL_CLAMP_TO_EDGE;

    AnimationAPP::Framebuffer framebuffer;
    ASSERT_TRUE(framebuffer.create("LifecycleFramebuffer", desc));
    EXPECT_TRUE(framebuffer.isValid());
    EXPECT_EQ(framebuffer.getWidth(), 96);
    EXPECT_EQ(framebuffer.getHeight(), 64);
    ASSERT_NE(framebuffer.getColorTexture(), nullptr);
    EXPECT_EQ(
        framebuffer.getColorTexture()->getRestorePolicy(),
        AnimationAPP::GpuResourceRestorePolicy::Transient);
    EXPECT_EQ(framebuffer.getColorTexture()->cpuMirrorBytes(), 0u);
}

TEST_F(GlLifecycleFixture, TextureDescriptorRecreateRestoresKeptData) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 2;
    desc.height = 1;
    desc.internal_format = GL_RGBA8;
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;
    desc.restore_policy = AnimationAPP::GpuResourceRestorePolicy::CpuPayload;
    desc.sampler.min_filter = GL_NEAREST;
    desc.sampler.mag_filter = GL_NEAREST;
    desc.sampler.wrap_s = GL_CLAMP_TO_EDGE;
    desc.sampler.wrap_t = GL_CLAMP_TO_EDGE;

    const unsigned char pixels[] = {
        255, 0, 0, 255,
        0, 255, 0, 255,
    };

    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create("LifecycleTexture", desc, pixels));
    EXPECT_EQ(texture.cpuMirrorBytes(), sizeof(pixels));
    ASSERT_TRUE(texture.recreate());

    const std::vector<unsigned char> readback = texture.read(0, 0, 2, 1);
    ASSERT_EQ(readback.size(), sizeof(pixels));
    EXPECT_EQ(readback[0], 255);
    EXPECT_EQ(readback[1], 0);
    EXPECT_EQ(readback[4], 0);
    EXPECT_EQ(readback[5], 255);
}

TEST_F(GlLifecycleFixture, TextureMovePreservesDescriptorAndRecreateData) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 2;
    desc.height = 1;
    desc.internal_format = GL_RGBA8;
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;
    desc.restore_policy = AnimationAPP::GpuResourceRestorePolicy::CpuPayload;
    desc.sampler.min_filter = GL_NEAREST;
    desc.sampler.mag_filter = GL_NEAREST;

    const unsigned char pixels[] = {
        10, 20, 30, 255,
        40, 50, 60, 255,
    };

    AnimationAPP::Texture source;
    ASSERT_TRUE(source.create("MovedTextureSource", desc, pixels));
    AnimationAPP::Texture moved = std::move(source);
    EXPECT_FALSE(source.isValid());
    ASSERT_TRUE(moved.isValid());
    EXPECT_EQ(moved.getWidth(), 2);
    EXPECT_EQ(moved.getHeight(), 1);

    ASSERT_TRUE(moved.recreate());
    const std::vector<unsigned char> readback = moved.read(0, 0, 2, 1);
    ASSERT_EQ(readback.size(), sizeof(pixels));
    EXPECT_EQ(readback[0], 10);
    EXPECT_EQ(readback[4], 40);
}

TEST_F(GlLifecycleFixture, TextureUploadUsesTightUnpackRowsForOddWidthRgb) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 3;
    desc.height = 2;
    desc.internal_format = GL_RGB8;
    desc.format = GL_RGB;
    desc.type = GL_UNSIGNED_BYTE;
    desc.sampler.min_filter = GL_NEAREST;
    desc.sampler.mag_filter = GL_NEAREST;
    desc.sampler.wrap_s = GL_CLAMP_TO_EDGE;
    desc.sampler.wrap_t = GL_CLAMP_TO_EDGE;

    const unsigned char pixels[] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9,
        10, 11, 12, 13, 14, 15, 16, 17, 18,
    };

    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create("OddWidthRgbTexture", desc, pixels));
    EXPECT_EQ(texture.cpuMirrorBytes(), 0u);

    const std::vector<unsigned char> readback = texture.read(0, 0, 3, 2);
    ASSERT_EQ(readback.size(), sizeof(pixels));
    EXPECT_EQ(readback, std::vector<unsigned char>(
                            pixels,
                            pixels + sizeof(pixels)));
}

TEST_F(GlLifecycleFixture, TextureDefaultPolicyDoesNotKeepCpuMirror) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 2;
    desc.height = 2;
    desc.internal_format = GL_RGBA8;
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;

    const unsigned char pixels[] = {
        1, 2, 3, 4, 5, 6, 7, 8,
        9, 10, 11, 12, 13, 14, 15, 16,
    };

    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create("TransientTexture", desc, pixels));
    EXPECT_EQ(texture.getRestorePolicy(), AnimationAPP::GpuResourceRestorePolicy::Transient);
    EXPECT_EQ(texture.cpuMirrorBytes(), 0u);
    EXPECT_FALSE(texture.recreate());
}

TEST_F(GlLifecycleFixture, BrushTextureLoadsAsRebuildableWithoutCpuMirror) {
    const std::filesystem::path brush_path =
        engine_core_root() / "assets" / "brush_resources" / "brush_noise.png";

    const std::shared_ptr<AnimationAPP::Texture> texture =
        AnimationAPP::load_brush_texture_2d(brush_path.string());
    ASSERT_NE(texture, nullptr);
    EXPECT_EQ(texture->getRestorePolicy(), AnimationAPP::GpuResourceRestorePolicy::Rebuildable);
    EXPECT_EQ(texture->cpuMirrorBytes(), 0u);
    EXPECT_FALSE(texture->recreate());
}

TEST_F(GlLifecycleFixture, KeptTextureRecreateRestoresUpdatedData) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 2;
    desc.height = 2;
    desc.internal_format = GL_RGBA8;
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;
    desc.restore_policy = AnimationAPP::GpuResourceRestorePolicy::CpuPayload;
    desc.sampler.min_filter = GL_NEAREST;
    desc.sampler.mag_filter = GL_NEAREST;

    const unsigned char initial[] = {
        0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
    };
    const unsigned char updated[] = {
        25, 50, 75, 255,
    };

    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create("UpdatedKeptTexture", desc, initial));
    texture.update(updated, 1, 0, 1, 1);
    ASSERT_TRUE(texture.recreate());

    const std::vector<unsigned char> readback = texture.read(1, 0, 1, 1);
    ASSERT_EQ(readback.size(), sizeof(updated));
    EXPECT_EQ(readback, std::vector<unsigned char>(
                            updated,
                            updated + sizeof(updated)));
}

TEST_F(GlLifecycleFixture, KeptTextureRecreateRestoresClear) {
    AnimationAPP::TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = 2;
    desc.height = 1;
    desc.internal_format = GL_R8;
    desc.format = GL_RED;
    desc.type = GL_UNSIGNED_BYTE;
    desc.restore_policy = AnimationAPP::GpuResourceRestorePolicy::CpuPayload;
    desc.sampler.min_filter = GL_NEAREST;
    desc.sampler.mag_filter = GL_NEAREST;

    const unsigned char initial[] = {0, 0};

    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create("ClearedKeptTexture", desc, initial));
    texture.clear(0.5f, 0.0f, 0.0f, 1.0f);
    ASSERT_TRUE(texture.recreate());

    const std::vector<unsigned char> readback = texture.read(0, 0, 2, 1);
    ASSERT_EQ(readback.size(), 2u);
    EXPECT_EQ(readback[0], 128u);
    EXPECT_EQ(readback[1], 128u);
}

TEST_F(GlLifecycleFixture, MeshDefaultPolicyDoesNotMirrorBufferData) {
    const std::vector<float> vertices(2048u, 0.25f);
    std::vector<AnimationAPP::VertexAttribute> layout;
    layout.push_back(AnimationAPP::VertexAttribute{
        0u,
        2,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(2 * sizeof(float)),
        nullptr,
        0u});

    AnimationAPP::Mesh mesh;
    mesh.setName("DefaultPolicyMesh");
    EXPECT_EQ(mesh.getRestorePolicy(), AnimationAPP::GpuResourceRestorePolicy::Rebuildable);
    mesh.setVertexData(
        vertices.data(),
        vertices.size() * sizeof(float),
        layout,
        GL_STATIC_DRAW);
    EXPECT_EQ(mesh.cpuMirrorBytes(), 0u);

    mesh.setRestorePolicy(AnimationAPP::GpuResourceRestorePolicy::CpuPayload);
    mesh.setVertexData(
        vertices.data(),
        vertices.size() * sizeof(float),
        layout,
        GL_STATIC_DRAW);
    EXPECT_EQ(mesh.cpuMirrorBytes(), vertices.size() * sizeof(float));
}

TEST_F(GlLifecycleFixture, UniformBufferPolicyKeepsOnlyCachedStruct) {
    AnimationAPP::UniformBuffer<LifecycleUniformLayout> ubo;
    EXPECT_EQ(ubo.getRestorePolicy(), AnimationAPP::GpuResourceRestorePolicy::CpuPayload);
    EXPECT_EQ(ubo.cpuMirrorBytes(), sizeof(LifecycleUniformLayout));
    EXPECT_EQ(ubo.getDesc().size, sizeof(LifecycleUniformLayout));
}

TEST_F(GlLifecycleFixture, FullscreenTriangleInitializeRecreateShutdown) {
    AnimationAPP::FullscreenTriangle triangle;
    ASSERT_TRUE(triangle.initialize());
    EXPECT_TRUE(triangle.isValid());
    triangle.draw();
    EXPECT_TRUE(triangle.recreate());
    EXPECT_TRUE(triangle.isValid());
    triangle.shutdown();
    EXPECT_FALSE(triangle.isValid());
}

TEST_F(GlLifecycleFixture, GlRenderDeviceSharedStateAcquireRecreateRelease) {
    EXPECT_FALSE(AnimationAPP::GlRenderDevice::sharedStateReady());

    ASSERT_TRUE(AnimationAPP::GlRenderDevice::acquireSharedState());
    EXPECT_TRUE(AnimationAPP::GlRenderDevice::sharedStateReady());

    ASSERT_TRUE(AnimationAPP::GlRenderDevice::acquireSharedState());
    EXPECT_TRUE(AnimationAPP::GlRenderDevice::sharedStateReady());

    ASSERT_TRUE(AnimationAPP::GlRenderDevice::recreateSharedState());
    EXPECT_TRUE(AnimationAPP::GlRenderDevice::sharedStateReady());

    AnimationAPP::GlRenderDevice::releaseSharedState();
    EXPECT_TRUE(AnimationAPP::GlRenderDevice::sharedStateReady());

    AnimationAPP::GlRenderDevice::releaseSharedState();
    EXPECT_FALSE(AnimationAPP::GlRenderDevice::sharedStateReady());
}

TEST_F(GlLifecycleFixture, GlRenderDeviceDrawDoesNotImplicitlyAcquireSharedState) {
    EXPECT_FALSE(AnimationAPP::GlRenderDevice::sharedStateReady());
    AnimationAPP::GlRenderDevice::drawFullscreenTriangle();
    EXPECT_FALSE(AnimationAPP::GlRenderDevice::sharedStateReady());
}

TEST_F(GlLifecycleFixture, MeshRecreateRestoresStaticVertexData) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    const char* vertex_source =
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPos;\n"
        "void main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
    const char* fragment_source =
        "#version 330 core\n"
        "layout(location = 0) out vec4 fragColor;\n"
        "void main() { fragColor = vec4(0.0, 1.0, 0.0, 1.0); }\n";

    AnimationAPP::Shader shader;
    shader.setName("MeshLifecycleShader");
    shader.setSourceNames("mesh_lifecycle.vert", "mesh_lifecycle.frag");
    ASSERT_TRUE(shader.loadFromSource(vertex_source, fragment_source));

    AnimationAPP::Framebuffer framebuffer;
    ASSERT_TRUE(framebuffer.create(
        "MeshLifecycleTarget",
        8,
        8,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE));

    const float vertices[] = {
        -1.0f, -1.0f,
         3.0f, -1.0f,
        -1.0f,  3.0f,
    };
    std::vector<AnimationAPP::VertexAttribute> layout;
    layout.push_back(AnimationAPP::VertexAttribute{
        0u,
        2,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(2 * sizeof(float)),
        nullptr,
        0u});

    AnimationAPP::Mesh mesh;
    mesh.setName("MeshLifecycleTriangle");
    mesh.setRestorePolicy(AnimationAPP::GpuResourceRestorePolicy::CpuPayload);
    mesh.setVertexData(vertices, sizeof(vertices), layout, GL_STATIC_DRAW);

    auto draw_and_read_center = [&]() {
        AnimationAPP::GlRenderDevice::bindFramebuffer(framebuffer, true);
        glDisable(GL_BLEND);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        shader.use();
        mesh.draw(GL_TRIANGLES, 3);
        const std::vector<unsigned char> pixels =
            framebuffer.getColorTexture()->read(4, 4, 1, 1);
        return pixels;
    };

    std::vector<unsigned char> first = draw_and_read_center();
    ASSERT_EQ(first.size(), 4u);
    EXPECT_GT(first[1], 200u);

    ASSERT_TRUE(mesh.recreate());
    std::vector<unsigned char> after_recreate = draw_and_read_center();
    ASSERT_EQ(after_recreate.size(), 4u);
    EXPECT_GT(after_recreate[1], 200u);
}

TEST_F(GlLifecycleFixture, MeshRecreateRestoresLatestInstanceData) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    const char* vertex_source =
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPos;\n"
        "layout(location = 1) in vec2 aOffset;\n"
        "void main() { gl_Position = vec4(aPos + aOffset, 0.0, 1.0); }\n";
    const char* fragment_source =
        "#version 330 core\n"
        "layout(location = 0) out vec4 fragColor;\n"
        "void main() { fragColor = vec4(1.0, 0.0, 0.0, 1.0); }\n";

    AnimationAPP::Shader shader;
    shader.setName("InstanceRestoreShader");
    ASSERT_TRUE(shader.loadFromSource(vertex_source, fragment_source));

    AnimationAPP::Framebuffer framebuffer;
    ASSERT_TRUE(framebuffer.create(
        "InstanceRestoreTarget",
        8,
        8,
        false,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE));

    const float vertices[] = {
        -0.70f, -0.70f,
         0.70f, -0.70f,
         0.00f,  0.70f,
    };
    std::vector<AnimationAPP::VertexAttribute> vertex_layout;
    vertex_layout.push_back(AnimationAPP::VertexAttribute{
        0u,
        2,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(2 * sizeof(float)),
        nullptr,
        0u});
    std::vector<AnimationAPP::VertexAttribute> instance_layout;
    instance_layout.push_back(AnimationAPP::VertexAttribute{
        1u,
        2,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(2 * sizeof(float)),
        nullptr,
        1u});

    float initial_offset[] = {0.0f, 0.0f};
    float updated_offset[] = {0.5f, 0.0f};

    AnimationAPP::Mesh mesh;
    mesh.setName("InstanceRestoreMesh");
    mesh.setRestorePolicy(AnimationAPP::GpuResourceRestorePolicy::CpuPayload);
    mesh.setVertexData(vertices, sizeof(vertices), vertex_layout, GL_STATIC_DRAW);
    mesh.setInstanceData(initial_offset, sizeof(initial_offset), instance_layout, GL_DYNAMIC_DRAW);
    mesh.updateInstanceData(updated_offset, sizeof(updated_offset));
    ASSERT_TRUE(mesh.recreate());

    AnimationAPP::GlRenderDevice::bindFramebuffer(framebuffer, true);
    glDisable(GL_BLEND);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    shader.use();
    mesh.drawInstanced(GL_TRIANGLES, 3, 1);

    const std::vector<unsigned char> right_pixel =
        framebuffer.getColorTexture()->read(6, 4, 1, 1);
    ASSERT_EQ(right_pixel.size(), 4u);
    EXPECT_GT(right_pixel[0], 200u);
}

TEST_F(GlLifecycleFixture, FramebufferMovePreservesDescriptorForRecreate) {
    AnimationAPP::FramebufferDesc desc;
    desc.with_depth = false;
    desc.color.target = GL_TEXTURE_2D;
    desc.color.width = 16;
    desc.color.height = 9;
    desc.color.internal_format = GL_RGBA8;
    desc.color.format = GL_RGBA;
    desc.color.type = GL_UNSIGNED_BYTE;
    desc.color.sampler.min_filter = GL_NEAREST;
    desc.color.sampler.mag_filter = GL_NEAREST;

    AnimationAPP::Framebuffer source;
    ASSERT_TRUE(source.create("MovedFramebufferSource", desc));
    AnimationAPP::Framebuffer moved = std::move(source);
    EXPECT_FALSE(source.isValid());
    ASSERT_TRUE(moved.isValid());
    EXPECT_EQ(moved.getWidth(), 16);
    EXPECT_EQ(moved.getHeight(), 9);
    ASSERT_TRUE(moved.recreate());
    EXPECT_TRUE(moved.isValid());
    EXPECT_EQ(moved.getWidth(), 16);
    EXPECT_EQ(moved.getHeight(), 9);
}

TEST_F(GlLifecycleFixture, EnsureFramebufferTargetRecreatesIncompatibleSameSizeDesc) {
    AnimationAPP::Framebuffer target;
    const AnimationAPP::FramebufferDesc rgba8_desc =
        AnimationAPP::make_output_rgba8_desc(8, 8);
    ASSERT_TRUE(AnimationAPP::ensure_framebuffer_target(
        target,
        "DescriptorCompatibilityTarget",
        rgba8_desc));
    EXPECT_EQ(target.getDesc().color.internal_format, GL_RGBA8);

    AnimationAPP::FramebufferDesc float_desc =
        AnimationAPP::make_composition_output_desc(8, 8);
    ASSERT_TRUE(AnimationAPP::ensure_framebuffer_target(
        target,
        "DescriptorCompatibilityTarget",
        float_desc));
    EXPECT_EQ(target.getDesc().color.internal_format, GL_RGBA16F);
    EXPECT_EQ(target.getDesc().color.type, GL_FLOAT);
}

TEST_F(GlLifecycleFixture, BrushProgramSetCachesUniformLocations) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::BrushProgramSet programs;
    ASSERT_TRUE(programs.initialize());

    AnimationAPP::BrushSettings settings;
    const AnimationAPP::BrushProgramSelection selection =
        programs.currentBrushProgram(settings, /*scratch_stores_color=*/false);
    ASSERT_NE(selection.shader, nullptr);
    ASSERT_NE(selection.uniforms, nullptr);

    const AnimationAPP::BrushProgramSelection soft_selection =
        programs.softMaskSegmentProgram();
    EXPECT_NE(soft_selection.shader, nullptr);
    EXPECT_NE(soft_selection.uniforms, nullptr);
}

TEST_F(GlLifecycleFixture, RasterTargetsAndProgramsRecreateSmoke) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::RasterPaintTargets targets;
    ASSERT_TRUE(targets.initialize(128, 96));
    ASSERT_TRUE(targets.scratch && targets.scratch->isValid());
    ASSERT_TRUE(targets.clean_source && targets.clean_source->isValid());
    ASSERT_TRUE(targets.work_dest && targets.work_dest->isValid());

    AnimationAPP::BrushProgramSet programs;
    ASSERT_TRUE(programs.initialize());
    ASSERT_TRUE(programs.recreate());
    ASSERT_TRUE(targets.recreate(128, 96));
}

TEST_F(GlLifecycleFixture, WindowsContextLostSkipsRasterPlatformBackupReadback) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    constexpr int kSize = 64;
    AnimationAPP::EngineInstance engine;
    const std::string assets_base = shader_assets_base_path();
    const std::string docs_base = std::filesystem::temp_directory_path().string();

    EngineInitParams params{};
    params.viewport_width = kSize;
    params.viewport_height = kSize;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    ASSERT_TRUE(engine.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = kSize;
    settings.height = kSize;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(engine.createProject(settings));

    std::uint32_t raster_layer_id = 0u;
    const std::uint32_t composition_id = engine.activeCompositionId();
    ASSERT_NE(composition_id, 0u);
    ASSERT_TRUE(engine.createRasterLayer(
        composition_id,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &raster_layer_id));
    ASSERT_TRUE(engine.createBlankFrame(
        composition_id,
        raster_layer_id,
        AnimationAPP::FrameTime{0}));
    ASSERT_TRUE(engine.setActiveLayer(composition_id, raster_layer_id));
    ASSERT_NE(engine.getActivePaintLayerRuntime(), nullptr);

    AnimationAPP::PaintLayerRuntime::debugResetGpuReadbackCount();
    engine.renderer().onContextLost();
    EXPECT_EQ(AnimationAPP::PaintLayerRuntime::debugGpuReadbackCount(), 0u);
}

TEST_F(GlLifecycleFixture, BrushSettingsRejectInvalidTextureWithoutChangingSettings) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::PaintLayerRuntime canvas;
    ASSERT_TRUE(canvas.initialize(32, 32));

    const AnimationAPP::BrushSettings before = canvas.getBrushSettings();
    AnimationAPP::BrushSettings invalid = before;
    invalid.name = "Invalid Texture Brush";
    invalid.type = AnimationAPP::BrushType::Texture;
    invalid.brushTipURI = "assets://brush_resources/does_not_exist.png";

    EXPECT_NE(canvas.applyBrushSettings(invalid), 0);
    EXPECT_EQ(canvas.getBrushSettings().name, before.name);
    EXPECT_EQ(canvas.getBrushSettings().brushTipURI, before.brushTipURI);
    EXPECT_EQ(canvas.getBrushSettings().type, before.type);
}

TEST_F(GlLifecycleFixture, PaintLayerRuntimeDirectContextRestoreKeepsPaintingUsable) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::PaintLayerRuntime canvas;
    ASSERT_TRUE(canvas.initialize(64, 64));

    AnimationAPP::BrushSettings brush;
    brush.name = "Restore Smoke Brush";
    brush.type = AnimationAPP::BrushType::Standard;
    brush.blendMode = AnimationAPP::BlendMode::Normal;
    brush.size = AnimationAPP::ParameterSettings(18.0f, AnimationAPP::InputSource::Constant);
    brush.opacity = AnimationAPP::ParameterSettings(1.0f, AnimationAPP::InputSource::Constant);
    brush.flow = AnimationAPP::ParameterSettings(1.0f, AnimationAPP::InputSource::Constant);
    brush.hardness = AnimationAPP::ParameterSettings(1.0f, AnimationAPP::InputSource::Constant);
    brush.spacing = AnimationAPP::ParameterSettings(0.05f, AnimationAPP::InputSource::Constant);
    brush.rotationMode = AnimationAPP::RotationMode::Fixed;
    brush.color = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    ASSERT_EQ(canvas.applyBrushSettings(brush), 0);

    canvas.beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(18.0f, 18.0f),
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u,
        0.0));
    canvas.update();
    canvas.endStroke();

    canvas.backup();
    canvas.releaseGpuResourcesForContextLoss();
    canvas.onResourcesRecreated();

    canvas.beginStroke(AnimationAPP::StrokePoint(
        glm::vec2(46.0f, 46.0f),
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u,
        0.1));
    canvas.update();
    canvas.endStroke();

    std::vector<std::uint8_t> pixels;
    ASSERT_TRUE(canvas.exportSrgbRgba8(&pixels));
    ASSERT_EQ(pixels.size(), 64u * 64u * 4u);

    int dark_pixels = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4u) {
        if (pixels[i] < 96u && pixels[i + 1u] < 96u && pixels[i + 2u] < 96u) {
            ++dark_pixels;
        }
    }
    EXPECT_GT(dark_pixels, 40);
}

#endif // _WIN32


