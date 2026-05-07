#ifdef _WIN32

#include "wgl_test_context.h"

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/gl_resource.h"
#include "rendering/gl/shader.h"
#include "rendering/gl/texture.h"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace {

bool supportsShaders() {
    return GLAD_GL_VERSION_2_0 != 0 && glCreateShader != nullptr;
}

bool supportsFramebuffers() {
    return glGenFramebuffers != nullptr &&
           glBindFramebuffer != nullptr &&
           glCheckFramebufferStatus != nullptr;
}

class RecreateProbeResource final : public AnimationAPP::IGLResource {
public:
    explicit RecreateProbeResource(std::string name) : m_name(std::move(name)) {}

    bool recreate() override {
        ++recreateCalls;
        m_valid = true;
        return true;
    }

    void destroy() override {
        ++destroyCalls;
        m_valid = false;
    }

    [[nodiscard]] bool isValid() const override {
        return m_valid;
    }

    [[nodiscard]] AnimationAPP::ResourceType getResourceType() const override {
        return AnimationAPP::ResourceType::Texture;
    }

    [[nodiscard]] std::string getResourceName() const override {
        return m_name;
    }

    int recreateCalls = 0;
    int destroyCalls = 0;

private:
    std::string m_name;
    bool m_valid = true;
};

class WglOpenGLFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        s_context = std::make_unique<AnimationAPP::WglTestContext>();
        s_contextReady = s_context->initialize();
    }

    static void TearDownTestSuite() {
        s_context.reset();
        s_contextReady = false;
    }

    void SetUp() override {
        if (!s_contextReady || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }

        while (glGetError() != GL_NO_ERROR) {
        }
    }

    static std::unique_ptr<AnimationAPP::WglTestContext> s_context;
    static bool s_contextReady;
};

std::unique_ptr<AnimationAPP::WglTestContext> WglOpenGLFixture::s_context;
bool WglOpenGLFixture::s_contextReady = false;

} // namespace

TEST_F(WglOpenGLFixture, ShaderCompilesValidSource) {
    if (!supportsShaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    const char* vertexSource =
        "#version 120\n"
        "attribute vec2 aPos;\n"
        "void main() {\n"
        "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
        "}\n";

    const char* fragmentSource =
        "#version 120\n"
        "void main() {\n"
        "  gl_FragColor = vec4(0.25, 0.5, 0.75, 1.0);\n"
        "}\n";

    AnimationAPP::Shader shader;
    shader.setName("valid_shader_test");
    EXPECT_TRUE(shader.loadFromSource(vertexSource, fragmentSource));
    EXPECT_NE(shader.getID(), 0u);
}

TEST_F(WglOpenGLFixture, ShaderRecreateKeepsProgramUsable) {
    if (!supportsShaders()) {
        GTEST_SKIP() << "Shader API unavailable on this OpenGL implementation";
    }

    const char* vertexSource =
        "#version 120\n"
        "attribute vec2 aPos;\n"
        "void main() {\n"
        "  gl_Position = vec4(aPos, 0.0, 1.0);\n"
        "}\n";

    const char* fragmentSource =
        "#version 120\n"
        "uniform float uMix;\n"
        "void main() {\n"
        "  gl_FragColor = vec4(uMix, uMix, uMix, 1.0);\n"
        "}\n";

    AnimationAPP::Shader shader;
    shader.setName("recreate_shader_test");
    ASSERT_TRUE(shader.loadFromSource(vertexSource, fragmentSource));
    ASSERT_NE(shader.getID(), 0u);

    shader.use();
    shader.setFloat("uMix", 0.35f);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);

    ASSERT_TRUE(shader.recreate());
    ASSERT_NE(shader.getID(), 0u);

    shader.use();
    GLint currentProgram = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
    EXPECT_EQ(static_cast<GLuint>(currentProgram), shader.getID());

    shader.setFloat("uMix", 0.65f);
    EXPECT_EQ(glGetError(), GL_NO_ERROR);
}

TEST_F(WglOpenGLFixture, TextureClearAndReadbackMatchesExpectedColor) {
    if (!supportsFramebuffers()) {
        GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
    }

    AnimationAPP::Texture2D texture;
    ASSERT_TRUE(texture.create("clear_readback_test", 4, 4, nullptr, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));

    texture.clear(1.0f, 0.0f, 0.0f, 1.0f);
    const std::vector<unsigned char> pixels = texture.read();

    ASSERT_EQ(pixels.size(), 4u * 4u * 4u);
    EXPECT_EQ(pixels[0], 255u);
    EXPECT_EQ(pixels[1], 0u);
    EXPECT_EQ(pixels[2], 0u);
    EXPECT_EQ(pixels[3], 255u);
}

TEST_F(WglOpenGLFixture, TextureSubRegionUpdateRoundTrips) {
    if (!supportsFramebuffers()) {
        GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
    }

    AnimationAPP::Texture2D texture;
    ASSERT_TRUE(texture.create("sub_update_test", 2, 2, nullptr, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE));
    texture.clear(0.0f, 0.0f, 0.0f, 1.0f);

    const std::array<unsigned char, 4> pixel = {10, 20, 30, 40};
    texture.update(pixel.data(), 1, 1, 1, 1);

    const std::vector<unsigned char> readback = texture.read(1, 1, 1, 1);
    ASSERT_EQ(readback.size(), 4u);
    EXPECT_EQ(readback[0], pixel[0]);
    EXPECT_EQ(readback[1], pixel[1]);
    EXPECT_EQ(readback[2], pixel[2]);
    EXPECT_EQ(readback[3], pixel[3]);
}

TEST_F(WglOpenGLFixture, FramebufferRecreatePreservesAttachmentConfiguration) {
    if (!supportsFramebuffers()) {
        GTEST_SKIP() << "Framebuffer API unavailable on this OpenGL implementation";
    }

    AnimationAPP::Framebuffer framebuffer;
    ASSERT_TRUE(framebuffer.create("framebuffer_recreate_test", 8, 6, true, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST, GL_REPEAT));
    ASSERT_TRUE(framebuffer.isValid());
    EXPECT_EQ(framebuffer.getWidth(), 8);
    EXPECT_EQ(framebuffer.getHeight(), 6);

    glBindTexture(GL_TEXTURE_2D, framebuffer.getColorTexture()->getID());
    GLint minFilter = 0;
    GLint magFilter = 0;
    GLint wrapS = 0;
    GLint wrapT = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
    EXPECT_EQ(minFilter, GL_NEAREST);
    EXPECT_EQ(magFilter, GL_NEAREST);
    EXPECT_EQ(wrapS, GL_REPEAT);
    EXPECT_EQ(wrapT, GL_REPEAT);

    framebuffer.bind(false);
    GLint depthAttachmentType = GL_NONE;
    glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &depthAttachmentType);
    EXPECT_EQ(depthAttachmentType, GL_RENDERBUFFER);
    AnimationAPP::Framebuffer::bindDefault();

    ASSERT_TRUE(framebuffer.recreate());
    EXPECT_TRUE(framebuffer.isValid());
    EXPECT_EQ(framebuffer.getWidth(), 8);
    EXPECT_EQ(framebuffer.getHeight(), 6);

    glBindTexture(GL_TEXTURE_2D, framebuffer.getColorTexture()->getID());
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
    EXPECT_EQ(minFilter, GL_NEAREST);
    EXPECT_EQ(magFilter, GL_NEAREST);
    EXPECT_EQ(wrapS, GL_REPEAT);
    EXPECT_EQ(wrapT, GL_REPEAT);

    framebuffer.bind(false);
    EXPECT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
    AnimationAPP::Framebuffer::bindDefault();

    framebuffer.clear(0.0f, 1.0f, 0.0f, 1.0f);
    std::vector<unsigned char> readback = framebuffer.getColorTexture()->read(0, 0, 1, 1);

    ASSERT_EQ(readback.size(), 4u);
    EXPECT_EQ(readback[0], 0u);
    EXPECT_EQ(readback[1], 255u);
    EXPECT_EQ(readback[2], 0u);
    EXPECT_EQ(readback[3], 255u);
}

TEST_F(WglOpenGLFixture, GLStateCacheCaptureAndApplyRoundTrip) {
    AnimationAPP::GLStateCache cache;

    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glViewport(3, 4, 23, 17);
    glClearColor(0.2f, 0.4f, 0.6f, 0.8f);

    cache.capture();

    glDisable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ZERO, GL_ONE, GL_ZERO);
    glBlendEquationSeparate(GL_FUNC_SUBTRACT, GL_FUNC_SUBTRACT);
    glDisable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glViewport(0, 0, 1, 1);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);

    cache.apply();

    EXPECT_TRUE(glIsEnabled(GL_BLEND) == GL_TRUE);
    EXPECT_TRUE(glIsEnabled(GL_DEPTH_TEST) == GL_TRUE);

    GLint blendSrcRgb = 0;
    GLint blendDstRgb = 0;
    GLint depthFunc = 0;
    GLint viewport[4] = {0, 0, 0, 0};
    GLboolean depthMask = GL_TRUE;
    GLfloat clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);

    EXPECT_EQ(blendSrcRgb, GL_SRC_ALPHA);
    EXPECT_EQ(blendDstRgb, GL_ONE_MINUS_SRC_ALPHA);
    EXPECT_EQ(depthFunc, GL_GEQUAL);
    EXPECT_EQ(depthMask, GL_FALSE);
    EXPECT_EQ(viewport[0], 3);
    EXPECT_EQ(viewport[1], 4);
    EXPECT_EQ(viewport[2], 23);
    EXPECT_EQ(viewport[3], 17);
    EXPECT_NEAR(clearColor[0], 0.2f, 0.001f);
    EXPECT_NEAR(clearColor[1], 0.4f, 0.001f);
    EXPECT_NEAR(clearColor[2], 0.6f, 0.001f);
    EXPECT_NEAR(clearColor[3], 0.8f, 0.001f);
}

TEST_F(WglOpenGLFixture, ResourceManagerRestoresCallbacksInOrderAndRecreatesResources) {
    AnimationAPP::GLResourceManager& manager = AnimationAPP::GLResourceManager::instance();
    manager.destroyAll();
    manager.setPostRecreateCallback({});
    manager.setRestoreCallback({});

    auto first = std::make_shared<RecreateProbeResource>("probe_first");
    auto second = std::make_shared<RecreateProbeResource>("probe_second");
    manager.registerResource(first);
    manager.registerResource(second);
    manager.registerResource(first);
    EXPECT_EQ(manager.getResourceCount(), 2u);

    std::vector<std::string> callbackOrder;
    manager.setPostRecreateCallback([&callbackOrder]() { callbackOrder.emplace_back("post"); });
    manager.setRestoreCallback([&callbackOrder]() { callbackOrder.emplace_back("restore"); });

    manager.onContextLost();
    EXPECT_TRUE(manager.isContextLost());

    EXPECT_TRUE(manager.onContextRestored());
    EXPECT_FALSE(manager.isContextLost());

    EXPECT_EQ(first->recreateCalls, 1);
    EXPECT_EQ(second->recreateCalls, 1);
    ASSERT_EQ(callbackOrder.size(), 2u);
    EXPECT_EQ(callbackOrder[0], "post");
    EXPECT_EQ(callbackOrder[1], "restore");

    manager.destroyAll();
    manager.setPostRecreateCallback({});
    manager.setRestoreCallback({});
    EXPECT_FALSE(first->isValid());
    EXPECT_FALSE(second->isValid());
    EXPECT_EQ(first->destroyCalls, 1);
    EXPECT_EQ(second->destroyCalls, 1);
}

#endif
