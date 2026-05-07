#include "assets/asset_uri.h"

#include <gtest/gtest.h>

using AnimationAPP::AssetScheme;
using AnimationAPP::AssetURI;

TEST(AssetURITest, ParsesResourceUriCaseInsensitivelyAndDecodesPath) {
    const AssetURI uri = AssetURI::parse("  ASSETS://brush%20tips/circle.png  ");

    EXPECT_EQ(uri.scheme, AssetScheme::Resources);
    EXPECT_EQ(uri.path, "brush tips/circle.png");
    EXPECT_TRUE(uri.isValid());
    EXPECT_TRUE(uri.isLocal());
    EXPECT_FALSE(uri.isRemote());
    EXPECT_EQ(uri.toString(), "assets://brush tips/circle.png");
}

TEST(AssetURITest, RejectsResourceTraversal) {
    const AssetURI uri = AssetURI::parse("assets://brushes/../secret.png");

    EXPECT_EQ(uri.scheme, AssetScheme::Invalid);
    EXPECT_FALSE(uri.isValid());
}

TEST(AssetURITest, NormalizesWindowsFileUri) {
    const AssetURI uri = AssetURI::parse("file:///C:/Users/Test/My%20Texture.png");

    EXPECT_EQ(uri.scheme, AssetScheme::File);
    EXPECT_EQ(uri.path, "C:/Users/Test/My Texture.png");
    EXPECT_TRUE(uri.isValid());
    EXPECT_TRUE(uri.isLocal());
    EXPECT_EQ(uri.toString(), "file:///C:/Users/Test/My Texture.png");
}

TEST(AssetURITest, ParsesImplicitAbsolutePathAsFile) {
    const AssetURI uri = AssetURI::parse("C:\\Users\\Test\\Texture.png");

    EXPECT_EQ(uri.scheme, AssetScheme::File);
    EXPECT_EQ(uri.path, "C:/Users/Test/Texture.png");
    EXPECT_TRUE(uri.isValid());
}

TEST(AssetURITest, ParsesUidAsRemoteAsset) {
    const AssetURI uri = AssetURI::parse("uid://a1b2c3d4-e5f6");

    EXPECT_EQ(uri.scheme, AssetScheme::UID);
    EXPECT_EQ(uri.path, "a1b2c3d4-e5f6");
    EXPECT_TRUE(uri.isValid());
    EXPECT_FALSE(uri.isLocal());
    EXPECT_TRUE(uri.isRemote());
    EXPECT_EQ(uri.toString(), "uid://a1b2c3d4-e5f6");
}

TEST(AssetURITest, RejectsEmptyAndRelativeInputs) {
    EXPECT_FALSE(AssetURI::parse("").isValid());
    EXPECT_FALSE(AssetURI::parse("textures/noise.png").isValid());
}
