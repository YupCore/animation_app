#include "io/media/image_sequence_source.h"
#include "test_image_write.h"
#include "io/media/media_importer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

AnimationAPP::ImageRgba8 make_solid_image(int width, int height,
                                          std::uint8_t r, std::uint8_t g,
                                          std::uint8_t b) {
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
      image.pixels[index + 0u] = r;
      image.pixels[index + 1u] = g;
      image.pixels[index + 2u] = b;
      image.pixels[index + 3u] = 255u;
    }
  }
  return image;
}

std::filesystem::path unique_folder(const char* stem) {
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return std::filesystem::temp_directory_path() /
         (std::string(stem) + "_" + std::to_string(stamp));
}

std::filesystem::path write_png(
    const std::filesystem::path& file,
    const AnimationAPP::ImageRgba8& image) {
  std::vector<std::uint8_t> bytes;
  std::string format_hint = file.extension().string();
  if (!format_hint.empty() && format_hint.front() == '.') {
    format_hint.erase(format_hint.begin());
  }
  if (format_hint.empty()) {
    format_hint = "png";
  }
  if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, format_hint.c_str())) {
    return std::filesystem::path();
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return std::filesystem::path();
  }
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  out.close();
  return file;
}

}  // namespace

TEST(ImageSequenceSourceTest, DetectNumberedFrameParsesPaddingAndDigits) {
  AnimationAPP::SequencePattern pattern;
  std::int64_t index = -1;
  ASSERT_TRUE(AnimationAPP::detect_numbered_frame(
      "frame_0001.png", &pattern, &index));
  EXPECT_EQ(index, 1);
  EXPECT_EQ(pattern.prefix, "frame_");
  EXPECT_EQ(pattern.suffix, "");
  EXPECT_EQ(pattern.extension, ".png");
  EXPECT_EQ(pattern.padding, 4u);
  EXPECT_EQ(pattern.toFfmpegPattern(), "frame_%04d.png");
  EXPECT_EQ(pattern.toDisplayString(), "frame_0001.png");
}

TEST(ImageSequenceSourceTest, DetectNumberedFrameParsesSuffix) {
  AnimationAPP::SequencePattern pattern;
  std::int64_t index = 0;
  ASSERT_TRUE(AnimationAPP::detect_numbered_frame(
      "shot_42_layer.png", &pattern, &index));
  EXPECT_EQ(index, 42);
  EXPECT_EQ(pattern.prefix, "shot_");
  EXPECT_EQ(pattern.suffix, "_layer");
  EXPECT_EQ(pattern.extension, ".png");
  EXPECT_EQ(pattern.padding, 2u);
}

TEST(ImageSequenceSourceTest, DetectNumberedFrameRejectsNonNumericFilenames) {
  AnimationAPP::SequencePattern pattern;
  std::int64_t index = 0;
  EXPECT_FALSE(AnimationAPP::detect_numbered_frame("no_digits.png", &pattern,
                                                   &index));
  EXPECT_FALSE(
      AnimationAPP::detect_numbered_frame("no_extension", &pattern, &index));
  // A bare digit filename is not a sequence pattern.
  EXPECT_FALSE(
      AnimationAPP::detect_numbered_frame("123.png", &pattern, &index));
}

TEST(ImageSequenceSourceTest, IsSupportedStillImageUsesFFmpegList) {
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.png"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.PNG"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.jpg"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.jpeg"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.tga"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.bmp"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.tiff"));
  EXPECT_TRUE(AnimationAPP::filename_is_supported_still_image("a.webp"));
  EXPECT_FALSE(AnimationAPP::filename_is_supported_still_image("a.gif"));
  EXPECT_FALSE(AnimationAPP::filename_is_supported_still_image("a.mp4"));
  EXPECT_FALSE(AnimationAPP::filename_is_supported_still_image("noext"));
  EXPECT_FALSE(AnimationAPP::filename_is_supported_still_image(""));
}

TEST(ImageSequenceSourceTest, ExpandSequenceFromFileFindsContiguousFamily) {
  const fs::path folder = unique_folder("imgseq_expand");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i = 0; i < 5; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.png", i);
    const fs::path file = folder / name;
    ASSERT_FALSE(write_png(file, make_solid_image(4, 4, 0, 0, 0)).empty());
  }
  const fs::path anchor = folder / "frame_0002.png";
  AnimationAPP::ImageSequenceSource source;
  ASSERT_TRUE(AnimationAPP::expand_sequence_from_file(anchor.string(), &source));
  EXPECT_EQ(source.entries.size(), 5u);
  EXPECT_EQ(source.pattern.first_index, 0);
  EXPECT_EQ(source.pattern.last_index, 4);
  EXPECT_EQ(source.pattern.padding, 4u);
  EXPECT_EQ(source.pattern.extension, ".png");
  EXPECT_EQ(source.pattern.prefix, "frame_");
  EXPECT_EQ(source.width, 4u);
  EXPECT_EQ(source.height, 4u);
  EXPECT_EQ(source.entries.front().index, 0);
  EXPECT_EQ(source.entries.back().index, 4);
  EXPECT_TRUE(source.isValid());
  fs::remove_all(folder);
}

TEST(ImageSequenceSourceTest, ExpandSequenceFromFileRejectsGaps) {
  const fs::path folder = unique_folder("imgseq_gap");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i : {0, 1, 3, 4}) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "shot_%02d.png", i);
    const fs::path file = folder / name;
    ASSERT_FALSE(write_png(file, make_solid_image(2, 2, 0, 0, 0)).empty());
  }
  const fs::path anchor = folder / "shot_00.png";
  AnimationAPP::ImageSequenceSource source;
  // Phase 4 rejects gaps. expand_sequence_from_file should return false
  // because shot_02.png is missing.
  EXPECT_FALSE(
      AnimationAPP::expand_sequence_from_file(anchor.string(), &source));
  fs::remove_all(folder);
}

TEST(ImageSequenceSourceTest, ExpandSequenceFromFileRejectsNonImageExtensions) {
  const fs::path folder = unique_folder("imgseq_badext");
  fs::remove_all(folder);
  fs::create_directories(folder);
  // Use a text file with a numeric suffix to verify the extension gate.
  for (int i = 0; i < 3; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.txt", i);
    const fs::path file = folder / name;
    std::ofstream out(file);
    out << "x";
  }
  const fs::path anchor = folder / "frame_0001.txt";
  AnimationAPP::ImageSequenceSource source;
  EXPECT_FALSE(
      AnimationAPP::expand_sequence_from_file(anchor.string(), &source));
  fs::remove_all(folder);
}

TEST(ImageSequenceSourceTest, ExpandSequenceFromFileRejectsMissingFile) {
  AnimationAPP::ImageSequenceSource source;
  EXPECT_FALSE(AnimationAPP::expand_sequence_from_file(
      "D:/source/animation_app/EngineCore/tests/__missing_seq__.png",
      &source));
  EXPECT_FALSE(AnimationAPP::expand_sequence_from_file("", &source));
}

TEST(ImageSequenceSourceTest, ScanFolderSequencesGroupsByPatternSignature) {
  const fs::path folder = unique_folder("imgseq_scan");
  fs::remove_all(folder);
  fs::create_directories(folder);
  // First family: frame_####.png with 3 contiguous entries.
  for (int i = 10; i < 13; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.png", i);
    ASSERT_FALSE(write_png(folder / name, make_solid_image(3, 3, 0, 0, 0))
                     .empty());
  }
  // Second family: shot_##.jpg with 4 contiguous entries.
  for (int i = 0; i < 4; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "shot_%02d.jpg", i);
    ASSERT_FALSE(write_png(folder / name, make_solid_image(2, 2, 0, 0, 0))
                     .empty());
  }
  // A static image with no number: not part of any sequence.
  ASSERT_FALSE(
      write_png(folder / "static.png", make_solid_image(2, 2, 0, 0, 0))
          .empty());
  // A single numbered file is not enough to form a sequence in phase 4.
  ASSERT_FALSE(
      write_png(folder / "lone_0001.png", make_solid_image(2, 2, 0, 0, 0))
          .empty());
  const auto sources = AnimationAPP::scan_folder_sequences(folder.string());
  ASSERT_EQ(sources.size(), 2u);
  // Find the two families regardless of scan order.
  const AnimationAPP::ImageSequenceSource* frame_source = nullptr;
  const AnimationAPP::ImageSequenceSource* shot_source = nullptr;
  for (const auto& s : sources) {
    if (s.pattern.prefix == "frame_") {
      frame_source = &s;
    } else if (s.pattern.prefix == "shot_") {
      shot_source = &s;
    }
  }
  ASSERT_NE(frame_source, nullptr);
  ASSERT_NE(shot_source, nullptr);
  EXPECT_EQ(frame_source->entries.size(), 3u);
  EXPECT_EQ(frame_source->pattern.first_index, 10);
  EXPECT_EQ(frame_source->pattern.last_index, 12);
  EXPECT_EQ(frame_source->pattern.extension, ".png");
  EXPECT_EQ(shot_source->entries.size(), 4u);
  EXPECT_EQ(shot_source->pattern.first_index, 0);
  EXPECT_EQ(shot_source->pattern.last_index, 3);
  EXPECT_EQ(shot_source->pattern.extension, ".jpg");
  EXPECT_TRUE(frame_source->isValid());
  EXPECT_TRUE(shot_source->isValid());
  fs::remove_all(folder);
}

TEST(ImageSequenceSourceTest, ScanFolderSequencesRejectsMissingFolder) {
  const auto sources = AnimationAPP::scan_folder_sequences(
      "D:/source/animation_app/EngineCore/tests/__missing_folder__");
  EXPECT_TRUE(sources.empty());
  EXPECT_TRUE(AnimationAPP::scan_folder_sequences("").empty());
}

TEST(ImageSequenceSourceTest, ScanFolderSequencesRejectsGapFamily) {
  const fs::path folder = unique_folder("imgseq_multirun");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i : {0, 1, 4, 5}) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.png", i);
    ASSERT_FALSE(write_png(folder / name, make_solid_image(2, 2, 0, 0, 0))
                     .empty());
  }
  const auto sources = AnimationAPP::scan_folder_sequences(folder.string());
  EXPECT_TRUE(sources.empty());
  fs::remove_all(folder);
}
