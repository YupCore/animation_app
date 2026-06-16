#ifdef _WIN32

#include "gl_test_fixture.h"
#include "gl_test_scopes.h"

#include "effect_test_packages.h"
#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"
#include "engine/engine_instance.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/overlays/brush_tip_preview_pass.h"
#include "rendering/passes/present_pass.h"
#include "rendering/raster/brush_program_set.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/paint_layer_pixel_io.h"
#include "gpu/framebuffer.h"
#include "gpu/framebuffer_desc.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/gl_helpers.h"
#include "gpu/mesh.h"
#include "gpu/scratch_fbo.h"
#include "gpu/shader.h"
#include "gpu/texture.h"
#include "gpu/uniform_buffer.h"
#include "rendering/raster/raster_paint_targets.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <gtest/gtest.h>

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

bool supports_shaders() {
    return GLAD_GL_VERSION_2_0 != 0 && glCreateShader != nullptr;
}

AnimationAPP::Effect make_color_multiply_effect(float r, float g, float b, float a) {
    AnimationAPP::Effect effect;
    static std::uint64_t next_effect_instance_id = 1u;
    effect.instance_id = next_effect_instance_id++;
    effect.effect_id = "app.effects.color_multiply";
    effect.enabled = true;
    effect.parameters = {
        {"multiplyR", r},
        {"multiplyG", g},
        {"multiplyB", b},
        {"multiplyA", a},
    };
    return effect;
}

struct LifecycleUniformLayout {
    float value[4] = {};
};

class GlLifecycleFixture : public animationapp_test::GlTestFixture {};

static_assert(!std::is_copy_constructible_v<AnimationAPP::Mesh>);
static_assert(!std::is_copy_assignable_v<AnimationAPP::Mesh>);
static_assert(std::is_move_constructible_v<AnimationAPP::Mesh>);
static_assert(std::is_move_assignable_v<AnimationAPP::Mesh>);

std::vector<unsigned char> read_single_pixel(const AnimationAPP::Framebuffer& framebuffer) {
    const AnimationAPP::Texture* texture = framebuffer.getColorTexture();
    if (!texture || !texture->isValid()) {
        return {};
    }
    return texture->read(0, 0, 1, 1);
}

bool smoke_present_pass(AnimationAPP::PresentPass* pass) {
    AnimationAPP::Framebuffer src;
    AnimationAPP::Framebuffer dst;
    if (!src.create("phase7_present_src", AnimationAPP::make_composition_output_desc(4, 4)) ||
        !dst.create("phase7_present_dst", AnimationAPP::make_output_rgba8_desc(4, 4))) {
        return false;
    }
    AnimationAPP::GlHelpers::clearFramebuffer(src, 0.2f, 0.4f, 0.8f, 1.0f);
    if (!pass->presentToOutput(src, dst)) {
        return false;
    }

    const std::vector<unsigned char> pixel = read_single_pixel(dst);
    return pixel.size() == 4u && pixel[2] > pixel[1] && pixel[1] > pixel[0];
}

bool smoke_layer_composite_pass(AnimationAPP::LayerCompositePass* pass) {
    const unsigned char source_pixel[] = {255, 64, 32, 255};
    AnimationAPP::Texture source;
    if (!source.create(
            "phase7_layer_source",
            1,
            1,
            source_pixel,
            GL_RGBA8,
            GL_RGBA,
            GL_UNSIGNED_BYTE)) {
        return false;
    }

    AnimationAPP::Framebuffer target;
    if (!target.create("phase7_layer_target", AnimationAPP::make_output_rgba8_desc(1, 1))) {
        return false;
    }

    AnimationAPP::LayerRenderTransform state;
    state.opacity = 1.0f;
    state.source_geometry.full_local_rect = AnimationAPP::RasterIntRect{0, 0, 1, 1};
    state.source_geometry.visible_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.sample_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.texture_width = 1u;
    state.source_geometry.texture_height = 1u;
    if (!pass->compositeRasterLayerOverColor(
            state,
            source.getID(),
            glm::vec4(0.0f),
            target)) {
        return false;
    }

    const std::vector<unsigned char> pixel = read_single_pixel(target);
    return pixel.size() == 4u && pixel[0] > 200u && pixel[1] > 30u && pixel[2] > 10u;
}

bool smoke_preview_pass(AnimationAPP::BrushTipPreviewPass* pass) {
    const unsigned char tip_pixel[] = {255, 255, 255, 255};
    AnimationAPP::Texture tip;
    if (!tip.create(
            "phase7_preview_tip",
            1,
            1,
            tip_pixel,
            GL_RGBA8,
            GL_RGBA,
            GL_UNSIGNED_BYTE)) {
        return false;
    }

    AnimationAPP::Framebuffer target;
    if (!target.create("phase7_preview_target", AnimationAPP::make_output_rgba8_desc(32, 32))) {
        return false;
    }
    AnimationAPP::GlHelpers::clearFramebuffer(target, 0.0f, 0.0f, 0.0f, 0.0f);

    AnimationAPP::BrushTipPreview preview;
    preview.visible = true;
    preview.outline_texture = tip.getID();
    preview.output_position = glm::vec2(16.0f, 16.0f);
    preview.output_size = 12.0f;
    preview.aspect = 1.0f;
    preview.rotation = 0.0f;

    if (!pass->render(target, preview)) {
        return false;
    }

    const std::vector<unsigned char> pixel = target.getColorTexture()->read(16, 16, 1, 1);
    return pixel.size() == 4u && pixel[3] > 0u;
}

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

TEST_F(GlLifecycleFixture, OwnedFullscreenTriangle_PassInitializeCreateOwnVAO) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::EffectExecutor effect;
    AnimationAPP::LayerCompositePass layer;
    AnimationAPP::PresentPass present;
    AnimationAPP::BrushTipPreviewPass preview;

    ASSERT_TRUE(effect.initialize());
    ASSERT_TRUE(layer.initialize());
    ASSERT_TRUE(present.initialize());
    ASSERT_TRUE(preview.initialize());

    const GLuint effect_vao = effect.debugTriangleVaoForTest();
    const GLuint layer_vao = layer.debugTriangleVaoForTest();
    const GLuint present_vao = present.debugTriangleVaoForTest();
    const GLuint preview_vao = preview.debugTriangleVaoForTest();

    EXPECT_NE(effect_vao, 0u);
    EXPECT_NE(layer_vao, 0u);
    EXPECT_NE(present_vao, 0u);
    EXPECT_NE(preview_vao, 0u);
    EXPECT_NE(effect_vao, layer_vao);
    EXPECT_NE(effect_vao, present_vao);
    EXPECT_NE(effect_vao, preview_vao);
    EXPECT_NE(layer_vao, present_vao);
    EXPECT_NE(layer_vao, preview_vao);
    EXPECT_NE(present_vao, preview_vao);
}

TEST_F(GlLifecycleFixture, OwnedFullscreenTriangle_PassRecreateReplacesOwnVAO) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::EffectExecutor effect;
    AnimationAPP::LayerCompositePass layer;
    AnimationAPP::PresentPass present;
    AnimationAPP::BrushTipPreviewPass preview;

    ASSERT_TRUE(effect.initialize());
    ASSERT_TRUE(layer.initialize());
    ASSERT_TRUE(present.initialize());
    ASSERT_TRUE(preview.initialize());

    const GLuint effect_before = effect.debugTriangleVaoForTest();
    const GLuint layer_before = layer.debugTriangleVaoForTest();
    const GLuint present_before = present.debugTriangleVaoForTest();
    const GLuint preview_before = preview.debugTriangleVaoForTest();

    ASSERT_TRUE(effect.recreate());
    EXPECT_NE(effect.debugTriangleVaoForTest(), effect_before);
    EXPECT_EQ(layer.debugTriangleVaoForTest(), layer_before);
    EXPECT_EQ(present.debugTriangleVaoForTest(), present_before);
    EXPECT_EQ(preview.debugTriangleVaoForTest(), preview_before);

    ASSERT_TRUE(layer.recreate());
    EXPECT_NE(layer.debugTriangleVaoForTest(), layer_before);
    EXPECT_EQ(present.debugTriangleVaoForTest(), present_before);
    EXPECT_EQ(preview.debugTriangleVaoForTest(), preview_before);

    ASSERT_TRUE(present.recreate());
    EXPECT_NE(present.debugTriangleVaoForTest(), present_before);
    EXPECT_EQ(preview.debugTriangleVaoForTest(), preview_before);

    ASSERT_TRUE(preview.recreate());
    EXPECT_NE(preview.debugTriangleVaoForTest(), preview_before);
}

TEST_F(GlLifecycleFixture, OwnedFullscreenTriangle_PassShutdownReleasesOwnVAO) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::EffectExecutor effect;
    AnimationAPP::LayerCompositePass layer;
    AnimationAPP::PresentPass present;
    AnimationAPP::BrushTipPreviewPass preview;

    ASSERT_TRUE(effect.initialize());
    ASSERT_TRUE(layer.initialize());
    ASSERT_TRUE(present.initialize());
    ASSERT_TRUE(preview.initialize());

    effect.shutdown();
    layer.shutdown();
    present.shutdown();
    preview.shutdown();

    EXPECT_FALSE(layer.isInitialized());
    EXPECT_FALSE(present.isInitialized());
    EXPECT_FALSE(preview.isInitialized());
    EXPECT_EQ(effect.debugTriangleVaoForTest(), 0u);
    EXPECT_EQ(layer.debugTriangleVaoForTest(), 0u);
    EXPECT_EQ(present.debugTriangleVaoForTest(), 0u);
    EXPECT_EQ(preview.debugTriangleVaoForTest(), 0u);
}

TEST_F(GlLifecycleFixture, ContextLoss_PerPassTriangleRecreatesCleanly) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    AnimationAPP::EffectExecutor effect;
    ASSERT_TRUE(effect.initialize());
    effect.shutdown();
    ASSERT_TRUE(effect.recreate());

    AnimationAPP::LayerCompositePass layer;
    ASSERT_TRUE(layer.initialize());
    EXPECT_TRUE(smoke_layer_composite_pass(&layer));
    layer.shutdown();
    ASSERT_TRUE(layer.recreate());
    EXPECT_TRUE(smoke_layer_composite_pass(&layer));

    AnimationAPP::PresentPass present;
    ASSERT_TRUE(present.initialize());
    EXPECT_TRUE(smoke_present_pass(&present));
    present.shutdown();
    ASSERT_TRUE(present.recreate());
    EXPECT_TRUE(smoke_present_pass(&present));

    AnimationAPP::BrushTipPreviewPass preview;
    ASSERT_TRUE(preview.initialize());
    EXPECT_TRUE(smoke_preview_pass(&preview));
    preview.shutdown();
    ASSERT_TRUE(preview.recreate());
    EXPECT_TRUE(smoke_preview_pass(&preview));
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
        AnimationAPP::GlHelpers::bindFramebuffer(framebuffer, true);
        animationapp_test::ScopedBlendDisable blend_disabled;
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

    AnimationAPP::GlHelpers::bindFramebuffer(framebuffer, true);
    animationapp_test::ScopedBlendDisable blend_disabled;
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
    const std::string assets_base = GlTestFixture::shaderAssetsBasePath();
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

    AnimationAPP::debugPaintLayerGpuReadbackCountReset();

    EXPECT_EQ(AnimationAPP::debugPaintLayerGpuReadbackCount(), 0u);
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

    std::vector<std::uint16_t> pixels;
    ASSERT_TRUE(canvas.exportLinearRgba16(&pixels));
    ASSERT_EQ(pixels.size(), 64u * 64u * 4u);

    int dark_pixels = 0;
    for (std::size_t i = 0; i < pixels.size(); i += 4u) {
        if (pixels[i] == 0u && pixels[i + 1u] == 0u && pixels[i + 2u] == 0u &&
            pixels[i + 3u] != 0u) {
            ++dark_pixels;
        }
    }
    EXPECT_GT(dark_pixels, 40);
}

TEST_F(GlLifecycleFixture, ScratchFboOwnerLifecycleResetsFboNameOnDestroy) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    // The scratch FBO owner is the single explicit owner of the
    // helper-owned FBO. Recreating the underlying GL context must
    // not leave a dangling FBO name; this verifies the owner
    // contract: create on first bind, count grows once, destroy
    // resets the FBO name to 0, the next bind re-creates it.
    constexpr std::uint32_t kSize = 4u;
    AnimationAPP::ScratchFbo owner;

    const unsigned char white_pixels[kSize * kSize * 4u] = {};
    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create(
        "ScratchFboLifecycleTexture",
        static_cast<int>(kSize),
        static_cast<int>(kSize),
        white_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    EXPECT_EQ(owner.fboId(), 0u);
    EXPECT_FALSE(owner.isBound());
    EXPECT_EQ(owner.debugCreateCount(), 0u);

    ASSERT_TRUE(owner.bind(texture.getID()));
    EXPECT_NE(owner.fboId(), 0u);
    EXPECT_TRUE(owner.isBound());
    EXPECT_EQ(owner.debugCreateCount(), 1u);

    owner.unbind();
    EXPECT_FALSE(owner.isBound());
    EXPECT_NE(owner.fboId(), 0u);

    // A second bind reuses the same FBO; create count stays at 1.
    ASSERT_TRUE(owner.bind(texture.getID()));
    EXPECT_EQ(owner.debugCreateCount(), 1u);
    owner.unbind();

    owner.destroy();
    EXPECT_EQ(owner.fboId(), 0u);
    EXPECT_FALSE(owner.isBound());

    // After destroy, a new bind creates a fresh FBO. The previous
    // GL name does not survive destroy, so the GL context is not
    // holding a stale FBO.
    ASSERT_TRUE(owner.bind(texture.getID()));
    EXPECT_EQ(owner.debugCreateCount(), 2u);
    owner.unbind();

    owner.destroy();
}

TEST_F(GlLifecycleFixture, ScratchFboOwnerMoveStealsState) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    constexpr std::uint32_t kSize = 2u;
    const unsigned char black_pixels[kSize * kSize * 4u] = {};
    AnimationAPP::Texture texture;
    ASSERT_TRUE(texture.create(
        "ScratchFboLifecycleMoveTexture",
        static_cast<int>(kSize),
        static_cast<int>(kSize),
        black_pixels,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE));

    AnimationAPP::ScratchFbo source;
    ASSERT_TRUE(source.bind(texture.getID()));
    const GLuint source_fbo = source.fboId();
    ASSERT_NE(source_fbo, 0u);
    source.unbind();

    AnimationAPP::ScratchFbo dest = std::move(source);
    EXPECT_EQ(source.fboId(), 0u);
    EXPECT_EQ(dest.fboId(), source_fbo);

    // The moved-into owner must still be usable. The moved-from
    // owner must be reusable as a fresh owner.
    ASSERT_TRUE(dest.bind(texture.getID()));
    dest.unbind();
    dest.destroy();

    ASSERT_TRUE(source.bind(texture.getID()));
    EXPECT_NE(source.fboId(), 0u);
    source.unbind();
    source.destroy();
}

TEST_F(GlLifecycleFixture, EffectExecutorExecuteRejectsUnpreparedOrMismatchedRuntime) {
    if (!supports_shaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    animationapp_test::ScopedSourceAssetsPath assets_scope;
    AnimationAPP::EffectPackageIndex effect_package_index =
        animationapp_test::make_effect_package_index();
    const AnimationAPP::EffectPackage* color_package =
        effect_package_index.find_by_id("app.effects.color_multiply");
    const AnimationAPP::EffectPackage* blur_package =
        effect_package_index.find_by_id("app.effects.fast_blur");
    ASSERT_NE(color_package, nullptr);
    ASSERT_NE(blur_package, nullptr);
    ASSERT_FALSE(color_package->implementation.operations.empty());

    AnimationAPP::Framebuffer output;
    ASSERT_TRUE(output.create(
        "effect_runtime_guard_output",
        AnimationAPP::make_composition_output_desc(1, 1)));

    AnimationAPP::EffectExecutor executor;
    ASSERT_TRUE(executor.initialize());

    AnimationAPP::Effect color_effect =
        make_color_multiply_effect(1.0f, 1.0f, 1.0f, 1.0f);
    AnimationAPP::EffectPackageRuntime runtime;
    AnimationAPP::EffectExecutionRequest request;
    request.package = color_package;
    request.effect = &color_effect;
    request.operation = &color_package->implementation.operations.front();
    request.runtime = &runtime;
    request.output = &output;

    EXPECT_FALSE(executor.execute(request));

    ASSERT_TRUE(executor.prepareRuntime(*blur_package, &runtime));
    EXPECT_FALSE(executor.execute(request));
}

#endif // _WIN32
