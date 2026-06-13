#pragma once

// Shared base for EngineCore GL-backed tests on Windows.
//
// The harness owns:
//   - WGL context creation / makeCurrent()
//   - shader-asset base path injection (Utilities::setBasePaths)
//   - GL error drain before and after each test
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
#include "gpu/gl_includes.h"
#include "gpu/wgl_context.h"

#include <glad/glad.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>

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

}  // namespace animationapp_test

#endif  // _WIN32
