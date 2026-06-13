#pragma once

// Shared base for EngineCore GL-backed tests on Windows.
//
// The harness owns:
//   - WGL context creation / makeCurrent()
//   - shader-asset base path injection (Utilities::setBasePaths)
//   - GL error drain before and after each test
//   - small public helpers (e.g. solidTileRestore) for behavior tests
//     that previously bypassed runtime APIs to reach internal state.
//
// The harness does NOT own:
//   - per-test resource setup (derived tests create their own)
//   - WGL context lifetime beyond the test process (released at exit)
//
// The WGL context is created lazily on the first SetUpTestSuite and
// outlives every test suite in the binary. The previous per-fixture
// "destroy + recreate" pattern made the hidden WGL context a recurring
// source of order-dependent state leaks; one shared context keeps that
// class of bugs in one place.
//
// All inputs in this header are Windows-only. On other platforms the
// include is empty and the file compiles through.

#ifdef _WIN32

#include "common/utilities.h"
#include "gpu/gl_helpers.h"
#include "gpu/gl_includes.h"
#include "gpu/wgl_context.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <glad/glad.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace animationapp_test {

class GlTestFixture : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        if (!s_context) {
            s_context = std::make_unique<AnimationAPP::WglContext>();
            s_context_ready = s_context->initialize();
        }
    }

    // Intentionally a no-op. The WGL context outlives every test suite
    // and is released at process exit. Resetting per-suite forces the
    // next fixture to recreate the hidden WGL window/context, which is
    // the class of behavior this fixture is trying to remove.
    static void TearDownTestSuite() {}

    void SetUp() override {
        if (!s_context_ready || !s_context || !s_context->makeCurrent()) {
            GTEST_SKIP() << "WGL test context unavailable";
        }
        AnimationAPP::Utilities::setBasePaths(shaderAssetsBasePath(), "");
        drainGlErrors();
    }

    void TearDown() override { drainGlErrors(); }

    // Shared WGL context. Use for ad-hoc context touches that need to
    // outlive a single test (e.g. context-loss simulation in lifecycle
    // tests). Most tests should not need this.
    static const std::unique_ptr<AnimationAPP::WglContext>& sharedContext() {
        return s_context;
    }

    // EngineCore root relative to this header. Resolves through
    // __FILE__ in the including translation unit, so the returned path
    // always points at the real EngineCore tree regardless of which test
    // cpp built this header instance.
    static std::string shaderAssetsBasePath() {
        std::string path =
            (std::filesystem::path(__FILE__).parent_path().parent_path() /
             "assets")
                .string();
        std::replace(path.begin(), path.end(), '\\', '/');
        if (!path.empty() && path.back() != '/') {
            path.push_back('/');
        }
        return path;
    }

    static void drainGlErrors() {
        while (glGetError() != GL_NO_ERROR) {
        }
    }

private:
    // inline static (C++17) keeps a single shared instance across every
    // translation unit that includes this header, which is what makes
    // the harness actually shared.
    inline static std::unique_ptr<AnimationAPP::WglContext> s_context;
    inline static bool s_context_ready = false;
};

// Fill a tiled-runtime tile with a single solid color by going
// through the public TiledRasterRuntime::restoreTileLinearRgba16
// API. Behavior tests that previously did
// `ensureTile(coord) + GlHelpers::clearFramebuffer(tile->framebuffer,
// ...)` are calling this instead so they exercise the canonical
// import path rather than poking runtime-owned framebuffers.
//
// The tile is created if it does not already exist; the resulting
// pixels are linear half-float with 0x3C00 for "set" and 0x0000 for
// "not set", which matches the half-float RGBA16 storage used by
// TiledRasterRuntime.
//
// Returns true on success.
inline bool solidTileRestore(
    AnimationAPP::TiledRasterRuntime& runtime,
    AnimationAPP::RasterTileCoord coord,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue,
    std::uint8_t alpha) {
    const AnimationAPP::RasterIntRect bounds =
        AnimationAPP::raster_tile_bounds(coord, runtime.width(), runtime.height());
    if (AnimationAPP::raster_rect_empty(bounds)) {
        return false;
    }
    const std::uint16_t linear_red = red ? 0x3C00u : 0x0000u;
    const std::uint16_t linear_green = green ? 0x3C00u : 0x0000u;
    const std::uint16_t linear_blue = blue ? 0x3C00u : 0x0000u;
    const std::uint16_t linear_alpha = alpha ? 0x3C00u : 0x0000u;
    std::vector<std::uint16_t> pixels(
        static_cast<std::size_t>(bounds.width) *
        static_cast<std::size_t>(bounds.height) * 4u);
    for (std::size_t index = 0; index < pixels.size(); index += 4u) {
        pixels[index + 0u] = linear_red;
        pixels[index + 1u] = linear_green;
        pixels[index + 2u] = linear_blue;
        pixels[index + 3u] = linear_alpha;
    }
    return runtime.restoreTileLinearRgba16(
        coord,
        pixels.data(),
        bounds.width,
        bounds.height,
        true);
}

inline void resetScratchFboStatsForTest() {
    AnimationAPP::GlHelpers::debugResetScratchFboStatsForTest();
}

inline std::array<unsigned char, 4u> readTexturePixelTopLeft(
    GLuint texture_id,
    int texture_height,
    int x,
    int y) {
    if (!AnimationAPP::GlHelpers::bindScratchFramebuffer(texture_id)) {
        return {};
    }

    std::array<unsigned char, 4u> pixel{};
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        AnimationAPP::ScopedPackAlignment pack_alignment(1);
        glReadPixels(
            x,
            texture_height - 1 - y,
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel.data());
        if (glGetError() != GL_NO_ERROR) {
            pixel = {};
        }
    }

    AnimationAPP::GlHelpers::unbindScratchFramebuffer();
    return pixel;
}

inline std::array<unsigned char, 4u> readTexturePixelBottomLeft(
    GLuint texture_id,
    int x,
    int y) {
    if (!AnimationAPP::GlHelpers::bindScratchFramebuffer(texture_id)) {
        return {};
    }

    std::array<unsigned char, 4u> pixel{};
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        AnimationAPP::ScopedPackAlignment pack_alignment(1);
        glReadPixels(
            x,
            y,
            1,
            1,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            pixel.data());
        if (glGetError() != GL_NO_ERROR) {
            pixel = {};
        }
    }

    AnimationAPP::GlHelpers::unbindScratchFramebuffer();
    return pixel;
}

}  // namespace animationapp_test

#endif  // _WIN32
