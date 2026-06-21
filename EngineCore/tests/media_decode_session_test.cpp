#include "io/media/media_decode_session.h"
#include "test_image_write.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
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
  if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png")) {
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

// Render a single RGBA8 sample from a YUV DecodedVideoFrame. Supports both
// NV12-style (single interleaved UV plane) and YUV420P (separate U/V
// planes) layouts produced by the new decode pipeline. The math mirrors the
// GPU shader so the test is verifying the same coefficients.
std::uint8_t sample_yuv_plane_byte(
    const AnimationAPP::DecodedVideoFrame& frame,
    int plane,
    int x,
    int y) {
  if (plane < 0 || plane >= 4) {
    return 0u;
  }
  const int stride = frame.plane_strides[plane];
  if (stride <= 0) {
    return 0u;
  }
  const std::uint8_t* plane_data = frame.planeData(plane);
  if (!plane_data) {
    return 0u;
  }
  const std::size_t offset = static_cast<std::size_t>(y) *
                                 static_cast<std::size_t>(stride) +
                             static_cast<std::size_t>(x);
  return plane_data[offset];
}

bool sample_decoded_pixel(
    const AnimationAPP::DecodedVideoFrame& frame,
    int x,
    int y,
    std::uint8_t* out_r,
    std::uint8_t* out_g,
    std::uint8_t* out_b) {
  if (x < 0 || y < 0 || x >= frame.width || y >= frame.height) {
    return false;
  }
  if (!frame.has_yuv_planes) {
    const std::uint8_t* rgba = frame.rgbaData();
    if (!rgba || frame.rgba_stride < frame.width * 4) {
      return false;
    }
    const std::size_t index =
        static_cast<std::size_t>(y) *
            static_cast<std::size_t>(frame.rgba_stride) +
        static_cast<std::size_t>(x) * 4u;
    *out_r = rgba[index + 0u];
    *out_g = rgba[index + 1u];
    *out_b = rgba[index + 2u];
    return true;
  }
  const std::uint8_t y_byte = sample_yuv_plane_byte(frame, 0, x, y);
  // U/V indices depend on whether the source is interleaved chroma
  // (NV12: plane 1 has U,V pairs) or planar chroma (YUV420P: plane 1=U,
  // plane 2=V).
  int u_plane = 1;
  int v_plane = 1;
  bool interleaved = frame.plane_heights[2] <= 0;
  if (interleaved) {
    u_plane = 1;
    v_plane = 1;
  } else {
    u_plane = 1;
    v_plane = 2;
  }
  const int chroma_x = x / 2;
  const int chroma_y = y / 2;
  std::uint8_t u_byte = 128u;
  std::uint8_t v_byte = 128u;
  if (interleaved) {
    const std::uint8_t uv = sample_yuv_plane_byte(frame, 1, chroma_x, chroma_y);
    u_byte = uv;
    if (frame.plane_strides[1] > 0) {
      const std::uint8_t* uv_plane = frame.planeData(1);
      if (uv_plane) {
        const std::size_t uv_offset =
            static_cast<std::size_t>(chroma_y) *
                static_cast<std::size_t>(frame.plane_strides[1]) +
            static_cast<std::size_t>(chroma_x) * 2u;
        u_byte = uv_plane[uv_offset + 0u];
        v_byte = uv_plane[uv_offset + 1u];
      }
    }
  } else {
    u_byte = sample_yuv_plane_byte(frame, u_plane, chroma_x, chroma_y);
    v_byte = sample_yuv_plane_byte(frame, v_plane, chroma_x, chroma_y);
  }
  const bool full_range = frame.color_range == AnimationAPP::MediaColorRange::Full;
  const float y_full = full_range
      ? static_cast<float>(y_byte) / 255.0f
      : (static_cast<float>(y_byte) - 16.0f) / 219.0f;
  const float u_centered = (static_cast<float>(u_byte) - 128.0f) /
      (full_range ? 256.0f : 224.0f);
  const float v_centered = (static_cast<float>(v_byte) - 128.0f) /
      (full_range ? 256.0f : 224.0f);
  float r;
  float g;
  float b;
  if (frame.color_matrix == AnimationAPP::MediaColorMatrix::BT601) {
    r = y_full + 1.402f * v_centered;
    g = y_full - 0.344136f * u_centered - 0.714136f * v_centered;
    b = y_full + 1.772f * u_centered;
  } else {
    r = y_full + 1.5748f * v_centered;
    g = y_full - 0.1873f * u_centered - 0.4681f * v_centered;
    b = y_full + 1.8556f * u_centered;
  }
  r = std::clamp(r, 0.0f, 1.0f);
  g = std::clamp(g, 0.0f, 1.0f);
  b = std::clamp(b, 0.0f, 1.0f);
  *out_r = static_cast<std::uint8_t>(r * 255.0f + 0.5f);
  *out_g = static_cast<std::uint8_t>(g * 255.0f + 0.5f);
  *out_b = static_cast<std::uint8_t>(b * 255.0f + 0.5f);
  return true;
}

const std::uint8_t* pixel_at_center_rgba(
    const AnimationAPP::DecodedVideoFrame& frame) {
  static std::uint8_t rgba[4] = {0u, 0u, 0u, 255u};
  const int x = frame.width / 2;
  const int y = frame.height / 2;
  if (!sample_decoded_pixel(frame, x, y, &rgba[0], &rgba[1], &rgba[2])) {
    rgba[0] = rgba[1] = rgba[2] = 0u;
  }
  rgba[3] = 255u;
  return rgba;
}

const std::uint8_t* pixel_at_center_rgba(
    const AnimationAPP::ImageRgba8& image) {
  static std::uint8_t rgba[4] = {0u, 0u, 0u, 255u};
  const int x = image.width / 2;
  const int y = image.height / 2;
  const std::size_t index = static_cast<std::size_t>(
      (y * image.width + x) * 4);
  if (index + 2u < image.pixels.size()) {
    rgba[0] = image.pixels[index + 0u];
    rgba[1] = image.pixels[index + 1u];
    rgba[2] = image.pixels[index + 2u];
  } else {
    rgba[0] = rgba[1] = rgba[2] = 0u;
  }
  rgba[3] = 255u;
  return rgba;
}

void expect_pixel_near(
    const AnimationAPP::DecodedVideoFrame& frame,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t alpha_min = 240u) {
  const std::uint8_t* pixel = pixel_at_center_rgba(frame);
  EXPECT_NEAR(static_cast<int>(pixel[0]), static_cast<int>(r), 24);
  EXPECT_NEAR(static_cast<int>(pixel[1]), static_cast<int>(g), 20);
  EXPECT_NEAR(static_cast<int>(pixel[2]), static_cast<int>(b), 20);
  EXPECT_GE(pixel[3], alpha_min);
}

void expect_pixel_near(
    const AnimationAPP::ImageRgba8& image,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b,
    std::uint8_t alpha_min = 240u) {
  const std::uint8_t* pixel = pixel_at_center_rgba(image);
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

  const auto sources = AnimationAPP::scan_folder_sequences(folder.string());
  ASSERT_EQ(sources.size(), 1u);
  const AnimationAPP::ImageSequenceSource& source = sources.front();
  ASSERT_TRUE(source.isValid());
  ASSERT_GE(source.entries.size(), 3u);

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

  // The session now hands back raw decoded planes (no swscale) and the
  // test converts them through the same BT.709 limited-range math the
  // GPU shader uses, so we still verify the colors end up close to the
  // source PNGs.
  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame0;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(0, &frame0));
  ASSERT_NE(frame0, nullptr);
  expect_pixel_near(*frame0, 20, 40, 60);
  EXPECT_FALSE(session.info().last_seek_performed);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> shared0a;
  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> shared0b;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(0, &shared0a));
  ASSERT_TRUE(session.decodeFrameAtIndexShared(0, &shared0b));
  ASSERT_NE(shared0a, nullptr);
  EXPECT_EQ(shared0a.get(), shared0b.get());

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame5;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(5, &frame5));
  ASSERT_NE(frame5, nullptr);
  expect_pixel_near(*frame5, 110, 65, 75);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame10;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(10, &frame10));
  ASSERT_NE(frame10, nullptr);
  expect_pixel_near(*frame10, 200, 90, 90);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame2;
  ASSERT_TRUE(session.decodeFrameAtSecondsShared(2.0 / 12.0, &frame2));
  ASSERT_NE(frame2, nullptr);
  expect_pixel_near(*frame2, 56, 50, 66);
  EXPECT_GE(session.info().last_decode_millis, 0.0);
  EXPECT_GE(session.info().last_resolved_seconds, 0.0);
  EXPECT_GE(session.info().last_resolved_frame_index, 0);

  // The decoded frame must carry a recognized color transfer value. The
  // ffmpeg H.264 encoder we drive below doesn't tag a transfer, so the
  // session must fall back to Unknown (the sRGB inverse path). What we
  // are really asserting here is that the field is wired through and
  // holds one of the four model values, not a raw ffmpeg constant.
  using AnimationAPP::MediaColorTransfer;
  EXPECT_TRUE(
      frame0->color_transfer == MediaColorTransfer::Unknown ||
      frame0->color_transfer == MediaColorTransfer::Linear ||
      frame0->color_transfer == MediaColorTransfer::Srgb ||
      frame0->color_transfer == MediaColorTransfer::Bt709)
      << "color_transfer must be a model enum value, got "
      << static_cast<int>(frame0->color_transfer);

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

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> before_boundary;
  ASSERT_TRUE(session.decodeFrameAtSecondsShared(2.4 / 12.0, &before_boundary));
  ASSERT_NE(before_boundary, nullptr);
  expect_pixel_near(*before_boundary, 56, 50, 66);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> still_before_boundary;
  ASSERT_TRUE(session.decodeFrameAtSecondsShared(2.9 / 12.0, &still_before_boundary));
  ASSERT_NE(still_before_boundary, nullptr);
  expect_pixel_near(*still_before_boundary, 56, 50, 66);
  EXPECT_FALSE(session.info().last_seek_performed);
  EXPECT_EQ(session.info().last_decoded_frame_count, 0u);
  EXPECT_EQ(session.info().last_converted_frame_count, 0u);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> after_boundary;
  ASSERT_TRUE(session.decodeFrameAtSecondsShared(3.1 / 12.0, &after_boundary));
  ASSERT_NE(after_boundary, nullptr);
  expect_pixel_near(*after_boundary, 74, 55, 69);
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

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame2;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(2, &frame2));
  ASSERT_NE(frame2, nullptr);
  expect_pixel_near(*frame2, 56, 50, 66);

  std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame10;
  ASSERT_TRUE(session.decodeFrameAtIndexShared(10, &frame10));
  ASSERT_NE(frame10, nullptr);
  expect_pixel_near(*frame10, 200, 90, 90);
  EXPECT_FALSE(session.info().last_seek_performed);
  EXPECT_GT(session.info().last_decoded_frame_count, 0u);
  EXPECT_LE(session.info().last_converted_frame_count, 2u);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaDecodeSessionTest, ScrubLikeRequestsPreserveHardwareBackend) {
  const fs::path file = engine_core_root() / "tests" / "test_assets" /
                        "out.mp4";
  ASSERT_TRUE(fs::is_regular_file(file)) << file.string();

  AnimationAPP::MediaDecodeSession session;
  ASSERT_TRUE(session.openVideoFile(file.string()));
  const AnimationAPP::MediaDecodeBackend opened_backend =
      session.info().selected_backend;

  const std::vector<std::int64_t> requests = {
      0, 120, 240, 360, 60, 900, 1740, 1620, 780, 3300, 640, 120};
  for (const std::int64_t frame_index : requests) {
    std::shared_ptr<const AnimationAPP::DecodedVideoFrame> frame;
    ASSERT_TRUE(session.decodeFrameAtIndexShared(frame_index, &frame))
        << "frame " << frame_index;
    ASSERT_NE(frame, nullptr);
    EXPECT_EQ(frame->width, 1920);
    EXPECT_EQ(frame->height, 1080);
    if (AnimationAPP::is_hardware_media_decode_backend(opened_backend)) {
      EXPECT_EQ(session.info().selected_backend, opened_backend)
          << "hardware backend changed while decoding frame " << frame_index
          << " fallback=" << session.info().fallback_reason;
      EXPECT_TRUE(session.info().fallback_reason.empty())
          << session.info().fallback_reason;
    }
  }
}

TEST(MediaDecodeSessionTest, MissingVideoFileFailsToOpen) {
  AnimationAPP::MediaDecodeSession session;
  EXPECT_FALSE(session.openVideoFile(
      "D:/source/animation_app/EngineCore/tests/__definitely_missing__.mp4"));
  EXPECT_FALSE(session.isOpen());
}
