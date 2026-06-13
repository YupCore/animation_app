#ifdef _WIN32

#include "gl_test_fixture.h"

#include "gpu/framebuffer.h"
#include "gpu/framebuffer_desc.h"
#include "gpu/gl_helpers.h"
#include "rendering/media/media_frame_upload_cache.h"
#include "rendering/render_target_desc.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>

namespace {

struct GlStateSnapshot {
    GLint read_binding = 0;
    GLint draw_binding = 0;
    GLint blend = 0;
    GLint scissor = 0;
    GLint depth = 0;
    GLint cull = 0;
    GLint framebuffer_srgb = 0;
    GLint viewport[4] = {0, 0, 0, 0};
};

GlStateSnapshot capture_state() {
    GlStateSnapshot state;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &state.read_binding);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &state.draw_binding);
    glGetIntegerv(GL_BLEND, &state.blend);
    glGetIntegerv(GL_SCISSOR_TEST, &state.scissor);
    glGetIntegerv(GL_DEPTH_TEST, &state.depth);
    glGetIntegerv(GL_CULL_FACE, &state.cull);
    glGetIntegerv(GL_FRAMEBUFFER_SRGB, &state.framebuffer_srgb);
    glGetIntegerv(GL_VIEWPORT, state.viewport);
    return state;
}

std::string describe_state_diff(
    const GlStateSnapshot& before,
    const GlStateSnapshot& after) {
    std::string diff;
    if (before.read_binding != after.read_binding) {
        diff += " read " + std::to_string(before.read_binding) + "->" +
                std::to_string(after.read_binding);
    }
    if (before.draw_binding != after.draw_binding) {
        diff += " draw " + std::to_string(before.draw_binding) + "->" +
                std::to_string(after.draw_binding);
    }
    if (before.blend != after.blend) {
        diff += " blend " + std::to_string(before.blend) + "->" +
                std::to_string(after.blend);
    }
    if (before.scissor != after.scissor) {
        diff += " scissor " + std::to_string(before.scissor) + "->" +
                std::to_string(after.scissor);
    }
    if (before.depth != after.depth) {
        diff += " depth " + std::to_string(before.depth) + "->" +
                std::to_string(after.depth);
    }
    if (before.cull != after.cull) {
        diff += " cull " + std::to_string(before.cull) + "->" +
                std::to_string(after.cull);
    }
    if (before.framebuffer_srgb != after.framebuffer_srgb) {
        diff += " framebuffer_srgb " +
                std::to_string(before.framebuffer_srgb) + "->" +
                std::to_string(after.framebuffer_srgb);
    }
    for (int index = 0; index < 4; ++index) {
        if (before.viewport[index] != after.viewport[index]) {
            diff += " viewport[" + std::to_string(index) + "] " +
                    std::to_string(before.viewport[index]) + "->" +
                    std::to_string(after.viewport[index]);
        }
    }
    return diff.empty() ? " (no diff)" : diff;
}

void expect_state_contract(
    const GlStateSnapshot& before,
    const GlStateSnapshot& after,
    GLint expected_bound_framebuffer,
    GLint expected_viewport_width,
    GLint expected_viewport_height) {
    EXPECT_EQ(after.read_binding, expected_bound_framebuffer)
        << "read binding must land on the uploaded cache target; diff:"
        << describe_state_diff(before, after);
    EXPECT_EQ(after.draw_binding, expected_bound_framebuffer)
        << "draw binding must land on the uploaded cache target; diff:"
        << describe_state_diff(before, after);
    EXPECT_EQ(after.blend, before.blend)
        << "blend must be restored; diff:" << describe_state_diff(before, after);
    EXPECT_EQ(after.scissor, before.scissor)
        << "scissor must be restored; diff:" << describe_state_diff(before, after);
    EXPECT_EQ(after.depth, before.depth)
        << "depth must be restored; diff:" << describe_state_diff(before, after);
    EXPECT_EQ(after.cull, before.cull)
        << "cull must be restored; diff:" << describe_state_diff(before, after);
    EXPECT_EQ(after.framebuffer_srgb, before.framebuffer_srgb)
        << "framebuffer_srgb must be restored; diff:" << describe_state_diff(before, after);
    EXPECT_EQ(after.viewport[0], 0)
        << "viewport x must be reset to target origin; diff:"
        << describe_state_diff(before, after);
    EXPECT_EQ(after.viewport[1], 0)
        << "viewport y must be reset to target origin; diff:"
        << describe_state_diff(before, after);
    EXPECT_EQ(after.viewport[2], expected_viewport_width)
        << "viewport width must match uploaded target; diff:"
        << describe_state_diff(before, after);
    EXPECT_EQ(after.viewport[3], expected_viewport_height)
        << "viewport height must match uploaded target; diff:"
        << describe_state_diff(before, after);
}

AnimationAPP::Framebuffer make_probe_fbo(const char* name) {
    AnimationAPP::Framebuffer framebuffer;
    EXPECT_TRUE(framebuffer.create(name, AnimationAPP::make_output_rgba8_desc(8, 8)));
    return framebuffer;
}

AnimationAPP::ImageRgba8 make_rgba_image(
    int width,
    int height,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0u] = red;
            image.pixels[index + 1u] = green;
            image.pixels[index + 2u] = blue;
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

AnimationAPP::DecodedVideoFrame make_nv12_gray_frame() {
    AnimationAPP::DecodedVideoFrame frame;
    frame.width = 4;
    frame.height = 4;
    frame.has_yuv_planes = true;
    frame.color_range = AnimationAPP::MediaColorRange::Limited;
    frame.color_matrix = AnimationAPP::MediaColorMatrix::BT709;
    frame.color_transfer = AnimationAPP::MediaColorTransfer::Unknown;
    frame.plane_widths[0] = 4;
    frame.plane_heights[0] = 4;
    frame.plane_strides[0] = 4;
    frame.plane_widths[1] = 2;
    frame.plane_heights[1] = 2;
    frame.plane_strides[1] = 4;
    frame.plane_offsets[0] = 0u;
    frame.plane_offsets[1] = 16u;
    frame.plane_data.assign(16u, 128u);
    frame.plane_data.insert(
        frame.plane_data.end(),
        {128u, 128u, 128u, 128u, 128u, 128u, 128u, 128u});
    return frame;
}

class MediaFrameUploadContractFixture : public animationapp_test::GlTestFixture {};

TEST_F(MediaFrameUploadContractFixture, RgbaUploadLeavesCacheTargetBoundAndRestoresAmbientToggles) {
    AnimationAPP::Framebuffer prior = make_probe_fbo("MediaUploadContractPriorRgba");
    ASSERT_TRUE(prior.isValid());
    AnimationAPP::GlHelpers::bindFramebuffer(prior, true);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glViewport(2, 3, 4, 5);
    const GlStateSnapshot before = capture_state();

    AnimationAPP::MediaFrameUploadCache cache;
    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "rgba_contract";
    key.width = 2u;
    key.height = 2u;
    key.color_transfer = AnimationAPP::Nv12ColorTransfer::Srgb;
    const AnimationAPP::Framebuffer* uploaded = nullptr;
    ASSERT_TRUE(cache.upload(
        key,
        make_rgba_image(2, 2, 200u, 40u, 20u),
        &uploaded));
    ASSERT_NE(uploaded, nullptr);
    ASSERT_TRUE(uploaded->isValid());

    const GlStateSnapshot after = capture_state();
    expect_state_contract(
        before,
        after,
        static_cast<GLint>(uploaded->getID()),
        uploaded->getWidth(),
        uploaded->getHeight());

    const AnimationAPP::Texture* texture = uploaded->getColorTexture();
    ASSERT_NE(texture, nullptr);
    const std::array<unsigned char, 4u> pixel =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), uploaded->getHeight(), 0, 0);
    EXPECT_GT(pixel[0], pixel[1]);
    EXPECT_GT(pixel[1], pixel[2]);
    EXPECT_GT(pixel[3], 240u);
}

TEST_F(MediaFrameUploadContractFixture, Nv12UploadLeavesCacheTargetBoundAndRestoresAmbientToggles) {
    AnimationAPP::Framebuffer prior = make_probe_fbo("MediaUploadContractPriorNv12");
    ASSERT_TRUE(prior.isValid());
    AnimationAPP::GlHelpers::bindFramebuffer(prior, true);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glViewport(5, 6, 7, 8);
    const GlStateSnapshot before = capture_state();

    AnimationAPP::MediaFrameUploadCache cache;
    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "nv12_contract";
    key.width = 4u;
    key.height = 4u;
    key.color_transfer = AnimationAPP::Nv12ColorTransfer::Unknown;
    const AnimationAPP::Framebuffer* uploaded = nullptr;
    ASSERT_TRUE(cache.upload(key, make_nv12_gray_frame(), &uploaded));
    ASSERT_NE(uploaded, nullptr);
    ASSERT_TRUE(uploaded->isValid());

    const GlStateSnapshot after = capture_state();
    expect_state_contract(
        before,
        after,
        static_cast<GLint>(uploaded->getID()),
        uploaded->getWidth(),
        uploaded->getHeight());

    const AnimationAPP::Texture* texture = uploaded->getColorTexture();
    ASSERT_NE(texture, nullptr);
    const std::array<unsigned char, 4u> pixel =
        animationapp_test::readTexturePixelTopLeft(
            texture->getID(), uploaded->getHeight(), 0, 0);
    EXPECT_GT(pixel[0], 0u);
    EXPECT_GT(pixel[1], 0u);
    EXPECT_GT(pixel[2], 0u);
    EXPECT_GT(pixel[3], 240u);
}

TEST_F(MediaFrameUploadContractFixture, UploadBudgetCountsHalfFloatCacheStorage) {
    AnimationAPP::MediaFrameUploadCacheConfig config;
    config.max_entries = 4u;
    config.max_bytes = 4u * 4u * 8u;
    AnimationAPP::MediaFrameUploadCache cache(config);

    AnimationAPP::MediaFrameUploadKey key1;
    key1.source_id = "budget_rgba_1";
    key1.width = 4u;
    key1.height = 4u;
    key1.color_transfer = AnimationAPP::Nv12ColorTransfer::Srgb;

    AnimationAPP::MediaFrameUploadKey key2 = key1;
    key2.source_id = "budget_rgba_2";

    const AnimationAPP::Framebuffer* uploaded = nullptr;
    ASSERT_TRUE(cache.upload(
        key1,
        make_rgba_image(4, 4, 10u, 20u, 30u),
        &uploaded));
    ASSERT_NE(uploaded, nullptr);

    ASSERT_TRUE(cache.upload(
        key2,
        make_rgba_image(4, 4, 30u, 20u, 10u),
        &uploaded));
    ASSERT_NE(uploaded, nullptr);

    EXPECT_EQ(cache.find(key1), nullptr);
    EXPECT_NE(cache.find(key2), nullptr);
}

TEST_F(MediaFrameUploadContractFixture, UploadRejectsSingleFrameOverByteBudget) {
    AnimationAPP::MediaFrameUploadCacheConfig config;
    config.max_entries = 4u;
    config.max_bytes = (4u * 4u * 8u) - 1u;
    AnimationAPP::MediaFrameUploadCache cache(config);

    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "budget_rgba_oversized";
    key.width = 4u;
    key.height = 4u;
    key.color_transfer = AnimationAPP::Nv12ColorTransfer::Srgb;

    const AnimationAPP::Framebuffer* uploaded = nullptr;
    EXPECT_FALSE(cache.upload(
        key,
        make_rgba_image(4, 4, 20u, 40u, 60u),
        &uploaded));
    EXPECT_EQ(uploaded, nullptr);
    EXPECT_EQ(cache.find(key), nullptr);
}

TEST_F(MediaFrameUploadContractFixture, DiscardSourceDropsUploadedFrame) {
    AnimationAPP::MediaFrameUploadCache cache;

    AnimationAPP::MediaFrameUploadKey key;
    key.source_id = "discard_uploaded_source";
    key.width = 2u;
    key.height = 2u;
    key.color_transfer = AnimationAPP::Nv12ColorTransfer::Srgb;

    const AnimationAPP::Framebuffer* uploaded = nullptr;
    ASSERT_TRUE(cache.upload(
        key,
        make_rgba_image(2, 2, 70u, 80u, 90u),
        &uploaded));
    ASSERT_NE(uploaded, nullptr);
    EXPECT_NE(cache.find(key), nullptr);

    cache.discardSource(key.source_id);

    EXPECT_EQ(cache.find(key), nullptr);
}

}  // namespace

#endif  // _WIN32
