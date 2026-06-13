#include "assets/asset_resolver.h"
#include "assets/asset_uri.h"
#include "common/utilities.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <gtest/gtest.h>

namespace fs = std::filesystem;

using AnimationAPP::AssetFileRevision;
using AnimationAPP::AssetResolver;
using AnimationAPP::AssetScheme;
using AnimationAPP::AssetURI;
using AnimationAPP::Utilities::getAssetsBasePath;
using AnimationAPP::Utilities::getDocsBasePath;
using AnimationAPP::Utilities::setBasePaths;

namespace {

struct DocsBasePathSwap {
    DocsBasePathSwap(const std::string& tempDocsRoot)
        : previousAssets(getAssetsBasePath()),
          previousDocs(getDocsBasePath()) {
        setBasePaths(previousAssets, tempDocsRoot);
    }
    ~DocsBasePathSwap() {
        setBasePaths(previousAssets, previousDocs);
    }
    std::string previousAssets;
    std::string previousDocs;
};

std::string normalizedExpected(const fs::path& root, const std::string& subdir) {
    std::string expected = (root / "AnimationAPP" / subdir).string();
    std::replace(expected.begin(), expected.end(), '\\', '/');
    expected += '/';
    return expected;
}

void writeBytes(const fs::path& file, const std::string& data) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

}  // namespace

TEST(AssetResolverTest, MediaAndFrameCacheRootsLiveUnderInjectedDocsBaseAndStayDistinct) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_cache_roots";
    fs::remove_all(root);

    DocsBasePathSwap swap(root.string());

    auto& resolver = AssetResolver::instance();
    const std::string mediaRoot = resolver.getMediaCacheRoot();
    const std::string frameRoot = resolver.getDiskFrameCacheRoot();

    EXPECT_EQ(mediaRoot, normalizedExpected(root, "media_cache"));
    EXPECT_EQ(frameRoot, normalizedExpected(root, "frame_cache"));
    EXPECT_TRUE(fs::exists(root / "AnimationAPP" / "media_cache"));
    EXPECT_TRUE(fs::exists(root / "AnimationAPP" / "frame_cache"));
    EXPECT_NE(mediaRoot, frameRoot);

    fs::remove_all(root);
}

TEST(AssetResolverTest, MediaAndFrameCacheRootsDoNotReuseBrushCacheDir) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_distinct";
    fs::remove_all(root);

    DocsBasePathSwap swap(root.string());

    auto& resolver = AssetResolver::instance();
    // Brush UID cache directory is captured at singleton construction; rebuild
    // a hypothetical value from getPrefDir so the assertion compares stable
    // expectations regardless of which test ran first in the same process.
    const std::string brushRootExpected =
        AnimationAPP::Utilities::getPrefDir("brush_cache/");
    const std::string mediaRoot = resolver.getMediaCacheRoot();
    const std::string frameRoot = resolver.getDiskFrameCacheRoot();

    EXPECT_FALSE(brushRootExpected.empty());
    EXPECT_FALSE(mediaRoot.empty());
    EXPECT_FALSE(frameRoot.empty());
    EXPECT_NE(brushRootExpected, mediaRoot);
    EXPECT_NE(brushRootExpected, frameRoot);
    EXPECT_NE(mediaRoot, frameRoot);

    EXPECT_NE(mediaRoot.find("media_cache"), std::string::npos);
    EXPECT_NE(frameRoot.find("frame_cache"), std::string::npos);
    EXPECT_NE(brushRootExpected.find("brush_cache"), std::string::npos);

    fs::remove_all(root);
}

TEST(AssetResolverTest, MakeDisposableCachePathConcatenatesHashUnderRoot) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_disposable";
    fs::remove_all(root);

    DocsBasePathSwap swap(root.string());

    auto& resolver = AssetResolver::instance();
    const std::string mediaRoot = resolver.getMediaCacheRoot();

    const std::string path = resolver.makeDisposableCachePath(
        mediaRoot, "deadbeef1234", ".rgba");

    EXPECT_EQ(path, mediaRoot + "deadbeef1234.rgba");

    fs::remove_all(root);
}

TEST(AssetResolverTest, MakeDisposableCachePathAppendsSlashWhenRootMissingSeparator) {
    auto& resolver = AssetResolver::instance();
    const std::string path = resolver.makeDisposableCachePath(
        std::string("C:/cache"), "abc123", ".cache");

    EXPECT_EQ(path, std::string("C:/cache/abc123.cache"));
}

TEST(AssetResolverTest, MakeDisposableCachePathRejectsNonHexHashAndEmptyInputs) {
    auto& resolver = AssetResolver::instance();
    EXPECT_EQ(resolver.makeDisposableCachePath("C:/cache/", "../escape", ".bin"),
              std::string());
    EXPECT_EQ(resolver.makeDisposableCachePath("C:/cache/", "not_hex_g", ".bin"),
              std::string());
    EXPECT_EQ(resolver.makeDisposableCachePath("C:/cache/", "with space", ".bin"),
              std::string());
    EXPECT_EQ(resolver.makeDisposableCachePath("C:/cache/", "", ".bin"),
              std::string());
    EXPECT_EQ(resolver.makeDisposableCachePath("", "deadbeef", ".bin"),
              std::string());
}

TEST(AssetResolverTest, ResolveFileUriReturnsParsedFilePathForMediaImport) {
    const std::string raw = "file:///D:/media/test.png";
    const AssetURI uri = AssetURI::parse(raw);
    ASSERT_TRUE(uri.isValid());
    EXPECT_EQ(uri.scheme, AssetScheme::File);

    const std::string path = AssetResolver::instance().resolve(uri);
    EXPECT_EQ(path, std::string("D:/media/test.png"));
}

TEST(AssetResolverTest, ResolveFileUriPreservesPlusInPath) {
    const std::string raw =
        "file:///F:/Videos/4K%20Video%20Downloader%2B/Starship%20Velociraptor.mp4";
    const AssetURI uri = AssetURI::parse(raw);
    ASSERT_TRUE(uri.isValid());
    EXPECT_EQ(uri.scheme, AssetScheme::File);

    const std::string path = AssetResolver::instance().resolve(uri);
    EXPECT_EQ(
        path,
        std::string("F:/Videos/4K Video Downloader+/Starship Velociraptor.mp4"));
}

TEST(AssetResolverTest, SourceFileRevisionReturnsSizeAndMtimeForExistingFile) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_revision_valid";
    fs::remove_all(root);
    fs::create_directories(root);

    const fs::path file = root / "media.bin";
    writeBytes(file, std::string("hello"));

    auto& resolver = AssetResolver::instance();
    const AssetFileRevision rev = resolver.sourceFileRevision(file.string());

    EXPECT_TRUE(rev.valid);
    EXPECT_EQ(rev.size_bytes, 5u);
    EXPECT_NE(rev.mtime_ns, 0);
    EXPECT_NE(rev.fingerprint(), std::string("0:0:0"));

    fs::remove_all(root);
}

TEST(AssetResolverTest, SourceFileRevisionChangesWhenFileContentChanges) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_revision_change";
    fs::remove_all(root);
    fs::create_directories(root);

    const fs::path file = root / "media.bin";
    writeBytes(file, std::string("a"));

    auto& resolver = AssetResolver::instance();
    const AssetFileRevision before = resolver.sourceFileRevision(file.string());

    // Sleep so even coarse filesystem mtime resolution can record a new value,
    // and rewrite with a different byte count so size alone proves the change.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    writeBytes(file, std::string("longer-content"));

    const AssetFileRevision after = resolver.sourceFileRevision(file.string());

    EXPECT_TRUE(before.valid);
    EXPECT_TRUE(after.valid);
    EXPECT_NE(before, after);
    EXPECT_NE(before.fingerprint(), after.fingerprint());

    fs::remove_all(root);
}

TEST(AssetResolverTest, SourceFileRevisionReturnsInvalidForMissingFile) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_revision_missing";
    fs::remove_all(root);

    const fs::path missing = root / "never_created.bin";
    auto& resolver = AssetResolver::instance();
    const AssetFileRevision rev = resolver.sourceFileRevision(missing.string());

    EXPECT_FALSE(rev.valid);
    EXPECT_EQ(rev.size_bytes, 0u);
    EXPECT_EQ(rev.mtime_ns, 0);
    EXPECT_EQ(rev.fingerprint(), std::string("0:0:0"));
}

TEST(AssetResolverTest, SourceFileRevisionReturnsInvalidForUidUri) {
    const AssetURI uri = AssetURI::parse("uid://abcd-1234");
    ASSERT_TRUE(uri.isValid());

    const AssetFileRevision rev = AssetResolver::instance().sourceFileRevision(uri);

    EXPECT_FALSE(rev.valid);
}

TEST(AssetResolverTest, SourceFileRevisionResolvesFileUriToLocalPath) {
    const fs::path root =
        fs::temp_directory_path() / "animation_app_asset_resolver_test_revision_uri";
    fs::remove_all(root);
    fs::create_directories(root);

    const fs::path file = root / "media.bin";
    writeBytes(file, std::string("uri-routed"));

    std::string posixPath = file.string();
    std::replace(posixPath.begin(), posixPath.end(), '\\', '/');
    const std::string raw = std::string("file:///") + posixPath;
    const AssetURI uri = AssetURI::parse(raw);
    ASSERT_TRUE(uri.isValid());
    ASSERT_EQ(uri.scheme, AssetScheme::File);

    const AssetFileRevision rev = AssetResolver::instance().sourceFileRevision(uri);

    EXPECT_TRUE(rev.valid);
    EXPECT_EQ(rev.size_bytes, std::string("uri-routed").size());

    fs::remove_all(root);
}

TEST(AssetResolverTest, FingerprintReturnsStableSentinelWhenInvalid) {
    AssetFileRevision rev;
    EXPECT_EQ(rev.fingerprint(), std::string("0:0:0"));
}

TEST(AssetResolverTest, FingerprintEncodesSizeAndMtimeForValidRevision) {
    AssetFileRevision rev;
    rev.valid = true;
    rev.size_bytes = 4096u;
    rev.mtime_ns = 1234567890;

    EXPECT_EQ(rev.fingerprint(), std::string("1:4096:1234567890"));
}
