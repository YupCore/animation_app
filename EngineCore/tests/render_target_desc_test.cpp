#include "rendering/render_target_desc.h"

#include <gtest/gtest.h>

TEST(RenderTargetDescTest, OutputRgba8UsesDisplayFormat) {
    const AnimationAPP::FramebufferDesc desc =
        AnimationAPP::make_output_rgba8_desc(320, 180);

    EXPECT_FALSE(desc.with_depth);
    EXPECT_EQ(desc.color.width, 320);
    EXPECT_EQ(desc.color.height, 180);
    EXPECT_EQ(desc.color.internal_format, GL_RGBA8);
    EXPECT_EQ(desc.color.format, GL_RGBA);
    EXPECT_EQ(desc.color.type, GL_UNSIGNED_BYTE);
    EXPECT_EQ(desc.color.sampler.min_filter, GL_LINEAR);
    EXPECT_EQ(desc.color.sampler.wrap_s, GL_CLAMP_TO_EDGE);
    EXPECT_EQ(desc.color.usage_intent, AnimationAPP::ResourceUsageIntent::ReadbackTarget);
}

TEST(RenderTargetDescTest, LinearCanvasUsesFloatNearestStorage) {
    const AnimationAPP::FramebufferDesc desc =
        AnimationAPP::make_linear_canvas_desc(64, 32);

    EXPECT_FALSE(desc.with_depth);
    EXPECT_EQ(desc.color.internal_format, GL_RGBA16F);
    EXPECT_EQ(desc.color.format, GL_RGBA);
    EXPECT_EQ(desc.color.type, GL_FLOAT);
    EXPECT_EQ(desc.color.sampler.min_filter, GL_NEAREST);
    EXPECT_EQ(desc.color.usage_intent, AnimationAPP::ResourceUsageIntent::WorkspaceScratch);
}

TEST(RenderTargetDescTest, CompositionOutputUsesLinearFloatStorage) {
    const AnimationAPP::FramebufferDesc desc =
        AnimationAPP::make_composition_output_desc(1920, 1080);

    EXPECT_FALSE(desc.with_depth);
    EXPECT_EQ(desc.color.width, 1920);
    EXPECT_EQ(desc.color.height, 1080);
    EXPECT_EQ(desc.color.internal_format, GL_RGBA16F);
    EXPECT_EQ(desc.color.format, GL_RGBA);
    EXPECT_EQ(desc.color.type, GL_FLOAT);
    EXPECT_EQ(desc.color.sampler.min_filter, GL_LINEAR);
    EXPECT_EQ(desc.color.usage_intent, AnimationAPP::ResourceUsageIntent::TransientRenderTarget);
}

TEST(RenderTargetDescTest, ScratchFormatReflectsStoredPayload) {
    const AnimationAPP::FramebufferDesc coverage =
        AnimationAPP::make_scratch_desc(64, 32, false);
    const AnimationAPP::FramebufferDesc color =
        AnimationAPP::make_scratch_desc(64, 32, true);

    EXPECT_EQ(coverage.color.internal_format, GL_R16F);
    EXPECT_EQ(coverage.color.format, GL_RED);
    EXPECT_EQ(color.color.internal_format, GL_RGBA16F);
    EXPECT_EQ(color.color.format, GL_RGBA);
}

TEST(RenderTargetDescTest, StorageByteSizeCountsInternalFormat) {
    const AnimationAPP::FramebufferDesc output =
        AnimationAPP::make_output_rgba8_desc(8, 8);
    const AnimationAPP::FramebufferDesc composition =
        AnimationAPP::make_composition_output_desc(8, 8);
    const AnimationAPP::FramebufferDesc coverage =
        AnimationAPP::make_scratch_desc(8, 8, false);

    EXPECT_EQ(AnimationAPP::texture_desc_storage_byte_size(output.color), 256u);
    EXPECT_EQ(AnimationAPP::texture_desc_storage_byte_size(composition.color), 512u);
    EXPECT_EQ(AnimationAPP::texture_desc_storage_byte_size(coverage.color), 128u);
}
