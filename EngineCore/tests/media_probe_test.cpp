#include "io/media/media_probe.h"
#include "test_image_write.h"
#include "io/media/media_importer.h"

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

AnimationAPP::ImageRgba8 make_solid(int width, int height, std::uint8_t r,
                                    std::uint8_t g, std::uint8_t b) {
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
  if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png")) {
    return std::filesystem::path();
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  out.close();
  return file;
}

std::filesystem::path engine_core_root() {
  return fs::path(__FILE__).parent_path().parent_path();
}

std::filesystem::path ffmpeg_exe_path() {
  return engine_core_root() / "vendor" / "ffmpeg-win64-lgpl" / "bin" /
         "ffmpeg.exe";
}

bool write_test_video(const fs::path& file) {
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
    if (write_png(frame_folder / name,
                  make_solid(16, 12, static_cast<std::uint8_t>(i * 10), 20,
                             40))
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
      "ffv1",
      "-pix_fmt",
      "yuv420p",
      file.string(),
  };
  std::vector<const char*> argv;
  argv.reserve(args.size() + 1u);
  for (const auto& arg : args) {
    argv.push_back(arg.c_str());
  }
  argv.push_back(nullptr);
  return _spawnv(_P_WAIT, ffmpeg.string().c_str(), argv.data()) == 0;
}

bool write_test_wav(const fs::path& file) {
  constexpr std::uint32_t kSampleRate = 48000u;
  constexpr std::uint16_t kChannels = 2u;
  constexpr std::uint16_t kBitsPerSample = 16u;
  constexpr std::uint32_t kFrameCount = 4800u;
  constexpr double kFrequency = 440.0;

  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    return false;
  }
  const std::uint32_t data_bytes =
      kFrameCount * kChannels * (kBitsPerSample / 8u);
  const std::uint32_t riff_bytes = 36u + data_bytes;
  const std::uint32_t byte_rate =
      kSampleRate * kChannels * (kBitsPerSample / 8u);
  const std::uint16_t block_align =
      static_cast<std::uint16_t>(kChannels * (kBitsPerSample / 8u));
  out.write("RIFF", 4);
  out.write(reinterpret_cast<const char*>(&riff_bytes), sizeof(riff_bytes));
  out.write("WAVE", 4);
  out.write("fmt ", 4);
  const std::uint32_t fmt_size = 16u;
  const std::uint16_t format_tag = 1u;
  out.write(reinterpret_cast<const char*>(&fmt_size), sizeof(fmt_size));
  out.write(reinterpret_cast<const char*>(&format_tag), sizeof(format_tag));
  out.write(reinterpret_cast<const char*>(&kChannels), sizeof(kChannels));
  out.write(reinterpret_cast<const char*>(&kSampleRate), sizeof(kSampleRate));
  out.write(reinterpret_cast<const char*>(&byte_rate), sizeof(byte_rate));
  out.write(reinterpret_cast<const char*>(&block_align), sizeof(block_align));
  out.write(
      reinterpret_cast<const char*>(&kBitsPerSample),
      sizeof(kBitsPerSample));
  out.write("data", 4);
  out.write(reinterpret_cast<const char*>(&data_bytes), sizeof(data_bytes));
  for (std::uint32_t frame = 0u; frame < kFrameCount; ++frame) {
    const double phase =
        6.28318530717958647692 * kFrequency * static_cast<double>(frame) /
        static_cast<double>(kSampleRate);
    const std::int16_t sample = static_cast<std::int16_t>(
        std::sin(phase) * 12000.0);
    out.write(reinterpret_cast<const char*>(&sample), sizeof(sample));
    out.write(reinterpret_cast<const char*>(&sample), sizeof(sample));
  }
  return out.good();
}

bool write_test_flac_with_attached_cover_art(const fs::path& file) {
  const fs::path ffmpeg = ffmpeg_exe_path();
  if (!fs::is_regular_file(ffmpeg)) {
    return false;
  }
  const fs::path work_folder = file.parent_path() / "cover_art_audio";
  std::error_code ec;
  fs::remove_all(work_folder, ec);
  fs::create_directories(work_folder, ec);
  if (ec) {
    return false;
  }
  const fs::path audio_file = work_folder / "tone.wav";
  const fs::path cover_file = work_folder / "cover.png";
  if (!write_test_wav(audio_file) ||
      write_png(cover_file, make_solid(8, 8, 10, 40, 200)).empty()) {
    fs::remove_all(work_folder, ec);
    return false;
  }
  const std::vector<std::string> args = {
      ffmpeg.string(),
      "-y",
      "-loglevel",
      "error",
      "-i",
      audio_file.string(),
      "-i",
      cover_file.string(),
      "-map",
      "0:a",
      "-map",
      "1:v",
      "-c:a",
      "flac",
      "-c:v",
      "png",
      "-disposition:v:0",
      "attached_pic",
      file.string(),
  };
  std::vector<const char*> argv;
  argv.reserve(args.size() + 1u);
  for (const auto& arg : args) {
    argv.push_back(arg.c_str());
  }
  argv.push_back(nullptr);
  const bool ok = _spawnv(_P_WAIT, ffmpeg.string().c_str(), argv.data()) == 0;
  fs::remove_all(work_folder, ec);
  return ok;
}

}  // namespace

TEST(MediaProbeTest, ProbePngFileClassifiesAsStaticImage) {
  const fs::path folder = unique_folder("media_probe_png");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "still.png";
  const AnimationAPP::ImageRgba8 image = make_solid(6, 4, 200, 100, 50);
  ASSERT_FALSE(write_png(file, image).empty());

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::StaticImage);
  EXPECT_EQ(result.width, 6u);
  EXPECT_EQ(result.height, 4u);
  EXPECT_TRUE(result.isValid());
  EXPECT_TRUE(result.format_name.empty() ||
              result.format_name.find("image") != std::string::npos ||
              !result.codec_name.empty());
  EXPECT_EQ(result.codec_name, "png");
  // A standalone image is treated as a single-frame "sequence" so the
  // pipeline has a uniform metadata shape. The kind still says StaticImage
  // because the family has no siblings.
  EXPECT_LE(result.sequence.entries.size(), 1u);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaProbeTest, ProbeJpegFileClassifiesAsStaticImage) {
  const fs::path folder = unique_folder("media_probe_jpg");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "still.jpg";
  const AnimationAPP::ImageRgba8 image = make_solid(4, 4, 50, 200, 100);
  std::vector<std::uint8_t> bytes;
  ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&bytes, image, "jpg"));
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  out.close();

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::StaticImage);
  EXPECT_EQ(result.width, 4u);
  EXPECT_EQ(result.height, 4u);
  EXPECT_EQ(result.codec_name, "mjpeg");

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaProbeTest, ProbeNumberedFrameFileClassifiesAsImageSequence) {
  const fs::path folder = unique_folder("media_probe_sequence");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i = 0; i < 4; ++i) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "frame_%04d.png", i);
    ASSERT_FALSE(
        write_png(folder / name, make_solid(3, 3, 10 * i, 0, 0)).empty());
  }
  const fs::path anchor = folder / "frame_0002.png";
  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(anchor.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::ImageSequence);
  EXPECT_EQ(result.width, 3u);
  EXPECT_EQ(result.height, 3u);
  ASSERT_TRUE(result.isValid());
  EXPECT_EQ(result.sequence.entries.size(), 4u);
  EXPECT_EQ(result.sequence.pattern.first_index, 0);
  EXPECT_EQ(result.sequence.pattern.last_index, 3);
  EXPECT_EQ(result.sequence.pattern.extension, ".png");
  EXPECT_EQ(result.sequence.pattern.prefix, "frame_");
  fs::remove_all(folder);
}

TEST(MediaProbeTest, ProbeNumberedSingleFileFallsBackToStaticImage) {
  // A single numbered file with no siblings is treated as a static image
  // because expand_sequence_from_file cannot form a sequence. Phase 4 leaves
  // the family decision to the caller; the probe should not invent siblings.
  const fs::path folder = unique_folder("media_probe_single");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "frame_0001.png";
  ASSERT_FALSE(write_png(file, make_solid(2, 2, 0, 0, 0)).empty());

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::StaticImage);
  EXPECT_EQ(result.width, 2u);
  EXPECT_EQ(result.height, 2u);
  fs::remove_all(folder);
}

TEST(MediaProbeTest, ProbeGappedNumberedFamilyReturnsUnknown) {
  const fs::path folder = unique_folder("media_probe_gap");
  fs::remove_all(folder);
  fs::create_directories(folder);
  for (int i : {0, 1, 3}) {
    char name[64] = {};
    std::snprintf(name, sizeof(name), "shot_%02d.png", i);
    ASSERT_FALSE(
        write_png(folder / name, make_solid(3, 2, 10 * i, 0, 0)).empty());
  }

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file((folder / "shot_00.png").string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Unknown);
  EXPECT_FALSE(result.isValid());
  fs::remove_all(folder);
}

TEST(MediaProbeTest, ProbeVideoFileClassifiesAsVideo) {
  const fs::path folder = unique_folder("media_probe_video");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "clip.mkv";
  ASSERT_TRUE(write_test_video(file));

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Video);
  EXPECT_EQ(result.width, 16u);
  EXPECT_EQ(result.height, 12u);
  EXPECT_TRUE(result.isValid());
  EXPECT_EQ(result.source_fps_num, 12u);
  EXPECT_EQ(result.source_fps_den, 1u);
  EXPECT_GT(result.duration_seconds, 0.0);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaProbeTest, ProbeWavFileClassifiesAsAudio) {
  const fs::path folder = unique_folder("media_probe_audio");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "tone.wav";
  ASSERT_TRUE(write_test_wav(file));

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Audio);
  EXPECT_TRUE(result.isValid());
  EXPECT_TRUE(result.has_audio);
  EXPECT_FALSE(result.has_video);
  EXPECT_EQ(result.audio_sample_rate, 48000u);
  EXPECT_EQ(result.audio_channel_count, 2u);
  EXPECT_GT(result.audio_duration_seconds, 0.0);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaProbeTest, ProbeAudioWithAttachedCoverArtStillClassifiesAsAudio) {
  const fs::path folder = unique_folder("media_probe_audio_cover");
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "tone.flac";
  ASSERT_TRUE(write_test_flac_with_attached_cover_art(file));

  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(file.string());
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Audio);
  EXPECT_TRUE(result.isValid());
  EXPECT_TRUE(result.has_audio);
  EXPECT_FALSE(result.has_video);
  EXPECT_EQ(result.width, 0u);
  EXPECT_EQ(result.height, 0u);
  EXPECT_EQ(result.audio_sample_rate, 48000u);
  EXPECT_EQ(result.audio_channel_count, 2u);
  EXPECT_GT(result.audio_duration_seconds, 0.0);

  std::error_code ec;
  fs::remove_all(folder, ec);
}

TEST(MediaProbeTest, ProbeCorruptBytesReturnsUnknown) {
  const std::vector<std::uint8_t> garbage(64u, 0xCD);
  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_bytes(garbage.data(), garbage.size(),
                                      "garbage.bin");
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Unknown);
  EXPECT_FALSE(result.isValid());
}

TEST(MediaProbeTest, ProbeEmptyBufferReturnsUnknown) {
  AnimationAPP::MediaProbeResult result;
  result = AnimationAPP::probe_media_bytes(nullptr, 0u, "<memory>");
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Unknown);
  const std::uint8_t dummy = 0;
  result = AnimationAPP::probe_media_bytes(&dummy, 0u, "zero.png");
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Unknown);
}

TEST(MediaProbeTest, ProbeMemoryPngClassifiesAsStaticImage) {
  const AnimationAPP::ImageRgba8 image = make_solid(5, 5, 0, 0, 200);
  std::vector<std::uint8_t> bytes;
  ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png"));
  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_bytes(bytes.data(), bytes.size(),
                                      "memory.png");
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::StaticImage);
  EXPECT_EQ(result.width, 5u);
  EXPECT_EQ(result.height, 5u);
  EXPECT_EQ(result.codec_name, "png");
}

TEST(MediaProbeTest, ProbeMissingFileReturnsUnknown) {
  const AnimationAPP::MediaProbeResult result =
      AnimationAPP::probe_media_file(
          "D:/source/animation_app/EngineCore/tests/__definitely_missing__.png");
  EXPECT_EQ(result.kind, AnimationAPP::MediaProbeKind::Unknown);
  EXPECT_FALSE(result.isValid());
}

TEST(MediaProbeTest, IsSupportedImageExtensionMatchesFFmpegList) {
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("png"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension(".jpg"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("JPEG"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("bmp"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("tga"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("tif"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("pgmyuv"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("sun"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("webp"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("xface"));
  EXPECT_TRUE(AnimationAPP::is_supported_image_extension("yuv10"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("gif"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("mp4"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("psd"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("avif"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("heic"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension("xyz"));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension(""));
  EXPECT_FALSE(AnimationAPP::is_supported_image_extension(nullptr));
}

TEST(MediaProbeTest, PathHasSupportedImageExtensionHonoursLeadingDot) {
  EXPECT_TRUE(AnimationAPP::path_has_supported_image_extension(
      "D:/media/frame_0001.png"));
  EXPECT_TRUE(AnimationAPP::path_has_supported_image_extension(
      "C:/Users/x/Shot.JPG"));
  EXPECT_FALSE(AnimationAPP::path_has_supported_image_extension(
      "D:/media/clip.mp4"));
  EXPECT_FALSE(AnimationAPP::path_has_supported_image_extension(""));
}

TEST(MediaProbeTest, FilenameIsNumberedSequencePatternDelegatesToFFmpeg) {
  EXPECT_TRUE(AnimationAPP::filename_is_numbered_sequence_pattern(
      "frame_%04d.png"));
  EXPECT_TRUE(
      AnimationAPP::filename_is_numbered_sequence_pattern("frame_%d.png"));
  EXPECT_FALSE(AnimationAPP::filename_is_numbered_sequence_pattern(
      "frame_0001.png"));
  EXPECT_FALSE(AnimationAPP::filename_is_numbered_sequence_pattern(""));
}
