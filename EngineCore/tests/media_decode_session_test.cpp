#include "io/media_decode_session.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <process.h>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

AnimationAPP::ImageRgba8 make_solid(
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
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

fs::path unique_folder(const char* stem) {
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return fs::temp_directory_path() /
         (std::string(stem) + "_" + std::to_string(stamp));
}

fs::path write_png(
    const fs::path& file,
    const AnimationAPP::ImageRgba8& image) {
  std::vector<std::uint8_t> bytes;
  if (!AnimationAPP::write_image_rgba8(&bytes, image, "png")) {
    return fs::path();
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return fs::path();
  }
  out.write(
      reinterpret_cast<const char*>(bytes.data()),
      static_cast<std::streamsize>(bytes.size()));
  out.close();
  return file;
}

fs::path engine_core_root() {
  return fs::path(__FILE__).parent_path().parent_path();
}

fs::path ffmpeg_exe_path() {
  return engine_core_root() / "vendor" / "ffmpeg-win64-lgpl" / "bin" /
         "ffmpeg.exe";
}

bool write_h264_test_video(const fs::path& file) {
  const fs::path ffmpeg = ffmpeg_exe_path();
  if (!fs::is_regular_file(ffmpeg)) {
    return false;
  }
  const fs::path frame_folder = file.parent_path() / "frames";
  std::error_code ec;
  fs::remove_all(frame_folder, ec);
  fs::create_directories(frame_folder, ec);
  if (ec) {
    return false;
  }
  for (int i = 0; i < 12; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.png", i);
    if (write_png(
            frame_folder / name,
            // Keep the synthetic clip above common Windows hwaccel minimums.
            make_solid(
                64,
                48,
                static_cast<std::uint8_t>(20 + i * 18),
                static_cast<std::uint8_t>(40 + i * 5),
                static_cast<std::uint8_t>(60 + i * 3)))
            .empty()) {
      return false;
    }
  }

  const std::vector<std::string> args = {
      ffmpeg.string(),
      "-y",
      "-loglevel",
      "error",
      "-framerate",
      "12",
      "-i",
      (frame_folder / "frame_%04d.png").string(),
      "-frames:v",
      "12",
      "-c:v",
      "libopenh264",
      "-g",
      "4",
      "-pix_fmt",
      "yuv420p",
      file.string(),
  };
  std::vector<const char*> argv;
  argv.reserve(args.size() + 1u);
  for (const std::string& arg : args) {
    argv.push_back(arg.c_str());
  }
  argv.push_back(nullptr);
  return _spawnv(_P_WAIT, ffmpeg.string().c_str(), argv.data()) == 0;
}

const std::uint8_t* pixel_at_center(const AnimationAPP::ImageRgba8& image) {
  const int center_x = image.width / 2;
  const int center_y = image.height / 2;
  const std::size_t index = static_cast<std::size_t>(
      (center_y * image.width + center_x) * 4);
  return image.pixels.data() + index;
}

void expect_pixel_near(
    const AnimationAPP::ImageRgba8& image,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t alpha_min = 240u) {
  const std::uint8_t* pixel = pixel_at_center(image);
  EXPECT_NEAR(static_cast<int>(pixel[0]), static_cast<int>(r), 24);
  EXPECT_NEAR(static_cast<int>(pixel[1]), static_cast<int>(g), 20);
  EXPECT_NEAR(static_cast<int>(pixel[2]), static_cast<int>(b), 20);
  EXPECT_GE(pixel[3], alpha_min);
}

}  // namespace

TEST(MediaDecodeSessionTest, ReadImageSequenceFrameDecodesRequestedEntry) {
  const fs::path folder = unique_folder("media_decode_sequence");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i = 0; i < 3; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "shot_%04d.png", i);
    ASSERT_FALSE(
        write_png(folder / name, make_solid(8, 6, 10 * i, 20, 30)).empty());
  }

  AnimationAPP::ImageSequenceSource source;
  ASSERT_EQ(
      AnimationAPP::expand_sequence_from_file_detailed(
          (folder / "shot_0001.png").string(),
          &source),
      AnimationAPP::ImageSequenceExpandResult::Sequence);

  AnimationAPP::ImageRgba8 decoded;
  ASSERT_TRUE(
      AnimationAPP::read_image_sequence_frame_rgba8(source, 2, &decoded));
  EXPECT_EQ(decoded.width, 8);
  EXPECT_EQ(decoded.height, 6);
  expect_pixel_near(decoded, 20, 20, 30);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaDecodeSessionTest, OpenVideoFileReportsBackendAndDecodesFrames) {
  const fs::path folder = unique_folder("media_decode_video");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "clip.mp4";
  ASSERT_TRUE(write_h264_test_video(file));

  AnimationAPP::MediaDecodeSession session;
  ASSERT_TRUE(session.openVideoFile(file.string()));
  ASSERT_TRUE(session.isOpen());

  const AnimationAPP::MediaDecodeSessionInfo& info = session.info();
  EXPECT_EQ(info.width, 64u);
  EXPECT_EQ(info.height, 48u);
  EXPECT_EQ(info.source_fps_num, 12u);
  EXPECT_EQ(info.source_fps_den, 1u);
  EXPECT_FALSE(info.codec_name.empty());
  EXPECT_NE(
      info.selected_backend, AnimationAPP::MediaDecodeBackend::None);
  if (info.selected_backend == AnimationAPP::MediaDecodeBackend::Software) {
    EXPECT_FALSE(info.fallback_reason.empty());
  } else {
    EXPECT_TRUE(AnimationAPP::is_hardware_media_decode_backend(
        info.selected_backend));
  }

  AnimationAPP::ImageRgba8 frame0;
  ASSERT_TRUE(session.decodeFrameAtIndex(0, &frame0));
  expect_pixel_near(frame0, 20, 40, 60);
  EXPECT_FALSE(session.info().last_seek_performed);

  AnimationAPP::ImageRgba8 frame5;
  ASSERT_TRUE(session.decodeFrameAtIndex(5, &frame5));
  expect_pixel_near(frame5, 110, 65, 75);

  AnimationAPP::ImageRgba8 frame10;
  ASSERT_TRUE(session.decodeFrameAtIndex(10, &frame10));
  expect_pixel_near(frame10, 200, 90, 90);

  AnimationAPP::ImageRgba8 frame2;
  ASSERT_TRUE(session.decodeFrameAtSeconds(2.0 / 12.0, &frame2));
  expect_pixel_near(frame2, 56, 50, 66);
  EXPECT_GE(session.info().last_decode_millis, 0.0);
  EXPECT_GE(session.info().last_resolved_seconds, 0.0);
  EXPECT_GE(session.info().last_resolved_frame_index, 0);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaDecodeSessionTest, SequentialSecondRequestsPreservePendingFrameBoundary) {
  const fs::path folder = unique_folder("media_decode_pending_boundary");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "clip.mp4";
  ASSERT_TRUE(write_h264_test_video(file));

  AnimationAPP::MediaDecodeSession session;
  ASSERT_TRUE(session.openVideoFile(file.string()));

  AnimationAPP::ImageRgba8 before_boundary;
  ASSERT_TRUE(session.decodeFrameAtSeconds(2.4 / 12.0, &before_boundary));
  expect_pixel_near(before_boundary, 56, 50, 66);

  AnimationAPP::ImageRgba8 still_before_boundary;
  ASSERT_TRUE(session.decodeFrameAtSeconds(2.9 / 12.0, &still_before_boundary));
  expect_pixel_near(still_before_boundary, 56, 50, 66);
  EXPECT_FALSE(session.info().last_seek_performed);
  EXPECT_EQ(session.info().last_decoded_frame_count, 0u);
  EXPECT_EQ(session.info().last_converted_frame_count, 0u);

  AnimationAPP::ImageRgba8 after_boundary;
  ASSERT_TRUE(session.decodeFrameAtSeconds(3.1 / 12.0, &after_boundary));
  expect_pixel_near(after_boundary, 74, 55, 69);
  EXPECT_FALSE(session.info().last_seek_performed);
  EXPECT_EQ(session.info().last_decoded_frame_count, 0u);
  EXPECT_EQ(session.info().last_converted_frame_count, 0u);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaDecodeSessionTest, ForwardRequestsSkipIntermediateRgbaConversions) {
  const fs::path folder = unique_folder("media_decode_forward_skip");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "clip.mp4";
  ASSERT_TRUE(write_h264_test_video(file));

  AnimationAPP::MediaDecodeSession session;
  ASSERT_TRUE(session.openVideoFile(file.string()));

  AnimationAPP::ImageRgba8 frame2;
  ASSERT_TRUE(session.decodeFrameAtIndex(2, &frame2));
  expect_pixel_near(frame2, 56, 50, 66);

  AnimationAPP::ImageRgba8 frame10;
  ASSERT_TRUE(session.decodeFrameAtIndex(10, &frame10));
  expect_pixel_near(frame10, 200, 90, 90);
  EXPECT_FALSE(session.info().last_seek_performed);
  EXPECT_GT(session.info().last_decoded_frame_count, 0u);
  EXPECT_LE(session.info().last_converted_frame_count, 2u);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaDecodeSessionTest, MissingVideoFileFailsToOpen) {
  AnimationAPP::MediaDecodeSession session;
  EXPECT_FALSE(session.openVideoFile(
      "D:/source/animation_app/EngineCore/tests/__definitely_missing__.mp4"));
  EXPECT_FALSE(session.isOpen());
}
