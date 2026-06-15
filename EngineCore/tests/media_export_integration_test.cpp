#ifdef _WIN32

#include "engine/engine_instance.h"
#include "gl_test_fixture.h"
#include "io/media/media_export_session.h"
#include "io/media/media_probe.h"
#include "rendering/raster/paint_layer_runtime.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

namespace fs = std::filesystem;

namespace AnimationAPP {
bool import_paint_layer_rgba8_for_test(PaintLayerRuntime &runtime,
                                       const std::uint8_t *pixels, int width,
                                       int height, bool pixels_top_to_bottom);
}

namespace {

struct CodecContextOwner {
  AVCodecContext *ctx = nullptr;
  ~CodecContextOwner() { avcodec_free_context(&ctx); }
};

struct FormatContextOwner {
  AVFormatContext *ctx = nullptr;
  ~FormatContextOwner() {
    if (ctx) {
      avformat_close_input(&ctx);
    }
  }
};

struct FrameOwner {
  AVFrame *frame = nullptr;
  ~FrameOwner() { av_frame_free(&frame); }
};

struct PacketOwner {
  AVPacket *packet = nullptr;
  ~PacketOwner() { av_packet_free(&packet); }
};

struct SwsContextOwner {
  SwsContext *ctx = nullptr;
  ~SwsContextOwner() { sws_freeContext(ctx); }
};

struct DecodedFrame {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
};

fs::path engine_core_root() {
  return fs::path(__FILE__).parent_path().parent_path();
}

std::string engine_assets_path() {
  std::string path = (engine_core_root() / "assets").string();
  std::replace(path.begin(), path.end(), '\\', '/');
  if (!path.empty() && path.back() != '/') {
    path.push_back('/');
  }
  return path;
}

std::string unique_docs_path() {
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  std::string path =
      (fs::temp_directory_path() /
       ("animationapp_media_export_integration_" + std::to_string(stamp)))
          .string();
  std::replace(path.begin(), path.end(), '\\', '/');
  return path;
}

fs::path unique_output_path(const char *stem, const char *ext) {
  const auto stamp = static_cast<unsigned long long>(
      std::chrono::steady_clock::now().time_since_epoch().count());
  return fs::temp_directory_path() /
         (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

std::vector<std::uint8_t>
make_solid_rgba8_pixels(int width, int height, std::uint8_t r, std::uint8_t g,
                        std::uint8_t b, std::uint8_t a = 255u) {
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4),
                                   0u);
  for (int i = 0; i < width * height; ++i) {
    const std::size_t index = static_cast<std::size_t>(i) * 4u;
    pixels[index + 0u] = r;
    pixels[index + 1u] = g;
    pixels[index + 2u] = b;
    pixels[index + 3u] = a;
  }
  return pixels;
}

std::vector<std::uint8_t> make_half_mask_rgba8_pixels(int width, int height) {
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 4),
                                   0u);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const std::size_t index = static_cast<std::size_t>((y * width + x) * 4);
      const bool white = x < (width / 2);
      pixels[index + 0u] = white ? 255u : 0u;
      pixels[index + 1u] = white ? 255u : 0u;
      pixels[index + 2u] = white ? 255u : 0u;
      pixels[index + 3u] = white ? 255u : 0u;
    }
  }
  return pixels;
}

bool supports_mp4_h264(AnimationAPP::MediaExportSession &session) {
  EngineMediaExportCapabilities capabilities =
      engine_media_export_capabilities_defaults_v1();
  if (!session.getCapabilities(&capabilities, nullptr, 0u) ||
      capabilities.capability_count == 0u) {
    return false;
  }
  std::vector<EngineMediaExportCapability> entries(
      capabilities.capability_count);
  for (EngineMediaExportCapability &entry : entries) {
    entry = engine_media_export_capability_defaults_v1();
  }
  if (!session.getCapabilities(&capabilities, entries.data(),
                               static_cast<std::uint32_t>(entries.size()))) {
    return false;
  }
  for (const EngineMediaExportCapability &entry : entries) {
    if (entry.container ==
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4) &&
        entry.codec ==
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264) &&
        (entry.has_hardware_encoder != 0u ||
         entry.has_software_encoder != 0u)) {
      return true;
    }
  }
  return false;
}

bool write_test_wav_file(const fs::path &file) {
  constexpr std::uint32_t kSampleRate = 48000u;
  constexpr std::uint16_t kChannels = 2u;
  constexpr std::uint16_t kBitsPerSample = 16u;
  constexpr std::uint32_t kFrameCount = 48000u;
  constexpr double kFrequency = 440.0;
  constexpr double kTwoPi = 6.28318530717958647692;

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
  const std::uint16_t format_tag = 1u;
  const std::uint32_t fmt_size = 16u;

  out.write("RIFF", 4);
  out.write(reinterpret_cast<const char *>(&riff_bytes), sizeof(riff_bytes));
  out.write("WAVE", 4);
  out.write("fmt ", 4);
  out.write(reinterpret_cast<const char *>(&fmt_size), sizeof(fmt_size));
  out.write(reinterpret_cast<const char *>(&format_tag), sizeof(format_tag));
  out.write(reinterpret_cast<const char *>(&kChannels), sizeof(kChannels));
  out.write(reinterpret_cast<const char *>(&kSampleRate), sizeof(kSampleRate));
  out.write(reinterpret_cast<const char *>(&byte_rate), sizeof(byte_rate));
  out.write(reinterpret_cast<const char *>(&block_align), sizeof(block_align));
  out.write(reinterpret_cast<const char *>(&kBitsPerSample),
            sizeof(kBitsPerSample));
  out.write("data", 4);
  out.write(reinterpret_cast<const char *>(&data_bytes), sizeof(data_bytes));

  for (std::uint32_t frame = 0u; frame < kFrameCount; ++frame) {
    const double phase = kTwoPi * kFrequency * static_cast<double>(frame) /
                         static_cast<double>(kSampleRate);
    const std::int16_t sample =
        static_cast<std::int16_t>(std::sin(phase) * 12000.0);
    out.write(reinterpret_cast<const char *>(&sample), sizeof(sample));
    out.write(reinterpret_cast<const char *>(&sample), sizeof(sample));
  }
  return out.good();
}

bool export_has_audio_stream(const fs::path &path) {
  FormatContextOwner format_context;
  if (avformat_open_input(&format_context.ctx, path.string().c_str(), nullptr,
                          nullptr) < 0) {
    return false;
  }
  if (avformat_find_stream_info(format_context.ctx, nullptr) < 0) {
    return false;
  }
  return av_find_best_stream(format_context.ctx, AVMEDIA_TYPE_AUDIO, -1, -1,
                             nullptr, 0) >= 0;
}

bool decode_first_frame_rgba8(const fs::path &path, DecodedFrame *out_frame) {
  if (!out_frame) {
    return false;
  }

  FormatContextOwner format_context;
  if (avformat_open_input(&format_context.ctx, path.string().c_str(), nullptr,
                          nullptr) < 0) {
    return false;
  }
  if (avformat_find_stream_info(format_context.ctx, nullptr) < 0) {
    return false;
  }

  const int stream_index = av_find_best_stream(
      format_context.ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (stream_index < 0) {
    return false;
  }

  AVStream *stream = format_context.ctx->streams[stream_index];
  const AVCodec *decoder = avcodec_find_decoder(stream->codecpar->codec_id);
  if (!decoder) {
    return false;
  }

  CodecContextOwner codec_context;
  codec_context.ctx = avcodec_alloc_context3(decoder);
  if (!codec_context.ctx) {
    return false;
  }
  if (avcodec_parameters_to_context(codec_context.ctx, stream->codecpar) < 0) {
    return false;
  }
  if (avcodec_open2(codec_context.ctx, decoder, nullptr) < 0) {
    return false;
  }

  FrameOwner decoded_frame{av_frame_alloc()};
  FrameOwner rgba_frame{av_frame_alloc()};
  PacketOwner packet{av_packet_alloc()};
  if (!decoded_frame.frame || !rgba_frame.frame || !packet.packet) {
    return false;
  }

  SwsContextOwner sws_context;
  sws_context.ctx =
      sws_getContext(codec_context.ctx->width, codec_context.ctx->height,
                     codec_context.ctx->pix_fmt, codec_context.ctx->width,
                     codec_context.ctx->height, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                     nullptr, nullptr, nullptr);
  if (!sws_context.ctx) {
    return false;
  }

  rgba_frame.frame->format = AV_PIX_FMT_RGBA;
  rgba_frame.frame->width = codec_context.ctx->width;
  rgba_frame.frame->height = codec_context.ctx->height;
  if (av_frame_get_buffer(rgba_frame.frame, 32) < 0) {
    return false;
  }

  while (av_read_frame(format_context.ctx, packet.packet) >= 0) {
    if (packet.packet->stream_index != stream_index) {
      av_packet_unref(packet.packet);
      continue;
    }

    if (avcodec_send_packet(codec_context.ctx, packet.packet) < 0) {
      av_packet_unref(packet.packet);
      return false;
    }
    av_packet_unref(packet.packet);

    while (true) {
      const int receive_result =
          avcodec_receive_frame(codec_context.ctx, decoded_frame.frame);
      if (receive_result == AVERROR(EAGAIN) || receive_result == AVERROR_EOF) {
        break;
      }
      if (receive_result < 0) {
        return false;
      }

      const int scaled_rows =
          sws_scale(sws_context.ctx, decoded_frame.frame->data,
                    decoded_frame.frame->linesize, 0, codec_context.ctx->height,
                    rgba_frame.frame->data, rgba_frame.frame->linesize);
      if (scaled_rows != codec_context.ctx->height) {
        return false;
      }

      out_frame->width = codec_context.ctx->width;
      out_frame->height = codec_context.ctx->height;
      out_frame->pixels.assign(static_cast<std::size_t>(out_frame->width) *
                                   static_cast<std::size_t>(out_frame->height) *
                                   4u,
                               0u);
      for (int y = 0; y < out_frame->height; ++y) {
        std::memcpy(
            out_frame->pixels.data() +
                static_cast<std::size_t>(y * out_frame->width * 4),
            rgba_frame.frame->data[0] +
                static_cast<std::size_t>(y * rgba_frame.frame->linesize[0]),
            static_cast<std::size_t>(out_frame->width * 4));
      }
      return true;
    }
  }

  return false;
}

class MediaExportIntegrationFixture : public animationapp_test::GlTestFixture {
protected:
  std::unique_ptr<AnimationAPP::EngineInstance> create_engine() {
    std::string assets_path = engine_assets_path();
    docs_path_ = unique_docs_path();
    EngineInitParams params{};
    params.viewport_width = 32;
    params.viewport_height = 32;
    params.assets_path = assets_path.c_str();
    params.docs_path = docs_path_.c_str();
    auto engine = AnimationAPP::EngineInstance::create(&params);
    EXPECT_NE(engine, nullptr);
    return engine;
  }

  void TearDown() override {
    std::error_code error_code;
    if (!docs_path_.empty()) {
      fs::remove_all(fs::path(docs_path_), error_code);
      docs_path_.clear();
    }
    GlTestFixture::TearDown();
  }

  std::string docs_path_;
};

} // namespace

TEST_F(MediaExportIntegrationFixture,
       ExportWritesRequestedCompositionWithoutChangingActiveState) {
  auto engine = create_engine();
  ASSERT_NE(engine, nullptr);

  AnimationAPP::MediaExportSession session;
  if (!supports_mp4_h264(session)) {
    GTEST_SKIP() << "usable MP4/H.264 encoder unavailable";
  }

  AnimationAPP::CompositionCreateParams project_params;
  project_params.width = 32u;
  project_params.height = 24u;
  project_params.duration_frames = 5u;
  project_params.bg_rgba = {0.0f, 0.0f, 1.0f, 1.0f};
  ASSERT_TRUE(engine->createProject(project_params));
  ASSERT_TRUE(engine->setActiveFrame(1u, AnimationAPP::FrameTime(2)));

  AnimationAPP::CompositionCreateParams export_params;
  export_params.width = 32u;
  export_params.height = 24u;
  export_params.duration_frames = 4u;
  export_params.bg_rgba = {1.0f, 0.0f, 0.0f, 0.0f};
  std::uint32_t export_composition_id = 0u;
  ASSERT_TRUE(engine->createComposition(export_params, &export_composition_id));
  ASSERT_NE(export_composition_id, 0u);

  const std::uint32_t active_before = engine->activeCompositionId();
  const std::int64_t frame_before = engine->activeFrameIndex();

  const fs::path output =
      unique_output_path("animationapp_export_integration", ".mp4");
  EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
  request.composition_id = export_composition_id;
  const std::string output_string = output.string();
  request.output_path = output_string.c_str();

  std::string error_text;
  ASSERT_TRUE(session.start(engine->projectSession(), request, &error_text))
      << error_text;

  EngineMediaExportProgress progress =
      engine_media_export_progress_defaults_v1();
  for (int guard = 0; guard < 16 && session.isActive(); ++guard) {
    ASSERT_TRUE(session.poll(engine->projectSession(), &progress));
  }

  ASSERT_EQ(progress.state,
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED));
  EXPECT_EQ(progress.completed_frames, 4);
  EXPECT_EQ(engine->activeCompositionId(), active_before);
  EXPECT_EQ(engine->activeFrameIndex(), frame_before);

  const AnimationAPP::MediaProbeResult probe =
      AnimationAPP::probe_media_file(output.string());
  ASSERT_EQ(probe.kind, AnimationAPP::MediaProbeKind::Video);
  EXPECT_EQ(probe.width, 32u);
  EXPECT_EQ(probe.height, 24u);
  EXPECT_TRUE(probe.codec_name.find("h264") != std::string::npos);

  DecodedFrame decoded;
  ASSERT_TRUE(decode_first_frame_rgba8(output, &decoded));
  ASSERT_EQ(decoded.width, 32);
  ASSERT_EQ(decoded.height, 24);

  const std::size_t center_index = static_cast<std::size_t>(
      ((decoded.height / 2) * decoded.width + (decoded.width / 2)) * 4);
  ASSERT_LT(center_index + 3u, decoded.pixels.size());
  EXPECT_GE(decoded.pixels[center_index + 0u], 180u);
  EXPECT_LE(decoded.pixels[center_index + 1u], 40u);
  EXPECT_LE(decoded.pixels[center_index + 2u], 40u);

  std::error_code error_code;
  fs::remove(output, error_code);
}

TEST_F(MediaExportIntegrationFixture,
       ExportMatchesFeatheredRasterMaskViewportShape) {
  auto engine = create_engine();
  ASSERT_NE(engine, nullptr);

  AnimationAPP::MediaExportSession session;
  if (!supports_mp4_h264(session)) {
    GTEST_SKIP() << "usable MP4/H.264 encoder unavailable";
  }

  constexpr int kWidth = 32;
  constexpr int kHeight = 24;
  AnimationAPP::CompositionCreateParams project_params;
  project_params.width = kWidth;
  project_params.height = kHeight;
  project_params.duration_frames = 4u;
  project_params.bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  ASSERT_TRUE(engine->createProject(project_params));

  std::uint32_t target_layer_id = 0u;
  ASSERT_TRUE(engine->createRasterLayer(
      engine->activeCompositionId(),
      AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u, &target_layer_id));
  ASSERT_TRUE(engine->createBlankFrame(engine->activeCompositionId(),
                                       target_layer_id,
                                       AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(
      engine->setActiveLayer(engine->activeCompositionId(), target_layer_id));
  ASSERT_NE(engine->getActivePaintLayerRuntime(), nullptr);
  const auto target_pixels =
      make_solid_rgba8_pixels(kWidth, kHeight, 255u, 0u, 0u);
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *engine->getActivePaintLayerRuntime(), target_pixels.data(), kWidth,
      kHeight, true));

  std::uint32_t source_layer_id = 0u;
  ASSERT_TRUE(engine->createRasterLayer(
      engine->activeCompositionId(),
      AnimationAPP::ExposureCreationMode::HoldUntilNext, 0u, &source_layer_id));
  ASSERT_TRUE(engine->createBlankFrame(engine->activeCompositionId(),
                                       source_layer_id,
                                       AnimationAPP::FrameTime{0}));
  ASSERT_TRUE(
      engine->setActiveLayer(engine->activeCompositionId(), source_layer_id));
  ASSERT_NE(engine->getActivePaintLayerRuntime(), nullptr);
  const auto source_pixels = make_half_mask_rgba8_pixels(kWidth, kHeight);
  ASSERT_TRUE(AnimationAPP::import_paint_layer_rgba8_for_test(
      *engine->getActivePaintLayerRuntime(), source_pixels.data(), kWidth,
      kHeight, true));

  constexpr std::uint64_t kSlotId = 77u;
  ASSERT_TRUE(engine->assignLayerMask(engine->activeCompositionId(),
                                      target_layer_id, source_layer_id,
                                      kSlotId));
  ASSERT_TRUE(engine->setLayerMaskFeather(engine->activeCompositionId(),
                                          target_layer_id, kSlotId, 2.0f));

  const fs::path output =
      unique_output_path("animationapp_export_mask_feather", ".mp4");
  EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
  request.composition_id = engine->activeCompositionId();
  const std::string output_string = output.string();
  request.output_path = output_string.c_str();

  std::string error_text;
  ASSERT_TRUE(session.start(engine->projectSession(), request, &error_text))
      << error_text;

  EngineMediaExportProgress progress =
      engine_media_export_progress_defaults_v1();
  for (int guard = 0; guard < 48 && session.isActive(); ++guard) {
    ASSERT_TRUE(session.poll(engine->projectSession(), &progress));
  }
  ASSERT_EQ(progress.state,
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED));

  DecodedFrame decoded;
  ASSERT_TRUE(decode_first_frame_rgba8(output, &decoded));
  ASSERT_EQ(decoded.width, kWidth);
  ASSERT_EQ(decoded.height, kHeight);

  const auto red_at = [&](int x, int y) -> std::uint8_t {
    const std::size_t index =
        static_cast<std::size_t>((y * decoded.width + x) * 4);
    return decoded.pixels[index + 0u];
  };

  const std::uint8_t inside = red_at(4, kHeight / 2);
  const std::uint8_t feathered_edge = red_at(kWidth / 2, kHeight / 2);
  const std::uint8_t outside = red_at(kWidth - 4, kHeight / 2);
  EXPECT_GT(inside, 170u);
  EXPECT_LT(outside, 30u);
  EXPECT_GT(feathered_edge, 20u);
  EXPECT_LT(feathered_edge, 170u);

  std::error_code error_code;
  fs::remove(output, error_code);
}

TEST_F(MediaExportIntegrationFixture,
       ExportMuxesAudioWhenAudibleAudioLayerExists) {
  auto engine = create_engine();
  ASSERT_NE(engine, nullptr);

  AnimationAPP::MediaExportSession session;
  if (!supports_mp4_h264(session)) {
    GTEST_SKIP() << "usable MP4/H.264 encoder unavailable";
  }

  AnimationAPP::CompositionCreateParams project_params;
  project_params.width = 32u;
  project_params.height = 24u;
  project_params.duration_frames = 24u;
  project_params.bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
  ASSERT_TRUE(engine->createProject(project_params));

  const fs::path wav_path =
      unique_output_path("animationapp_export_audio", ".wav");
  ASSERT_TRUE(write_test_wav_file(wav_path));

  std::vector<AnimationAPP::ImportedMediaSource> imported_sources;
  ASSERT_TRUE(engine->importMediaFile(engine->activeCompositionId(),
                                      wav_path.string(), &imported_sources));
  ASSERT_FALSE(imported_sources.empty());
  const AnimationAPP::ImportedMediaSource &source = imported_sources.front();
  ASSERT_TRUE(source.can_create_audio_layer);

  AnimationAPP::AudioLayerContent content;
  content.imported_source_id = source.source_id;
  content.stream_index = source.audio_stream_index;
  content.gain = 1.0f;
  content.pan = 0.0f;
  std::uint32_t audio_layer_id = 0u;
  ASSERT_TRUE(engine->createAudioLayer(engine->activeCompositionId(), content,
                                       true, 0, project_params.duration_frames,
                                       0u, "Tone", &audio_layer_id));
  ASSERT_NE(audio_layer_id, 0u);

  const fs::path output =
      unique_output_path("animationapp_export_muxed", ".mp4");
  EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
  request.composition_id = engine->activeCompositionId();
  request.include_audio = 1u;
  const std::string output_string = output.string();
  request.output_path = output_string.c_str();

  std::string error_text;
  ASSERT_TRUE(session.start(engine->projectSession(), request, &error_text))
      << error_text;

  EngineMediaExportProgress progress =
      engine_media_export_progress_defaults_v1();
  for (int guard = 0; guard < 48 && session.isActive(); ++guard) {
    ASSERT_TRUE(session.poll(engine->projectSession(), &progress));
  }

  ASSERT_EQ(progress.state,
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED));
  EXPECT_TRUE(export_has_audio_stream(output));

  std::error_code error_code;
  fs::remove(output, error_code);
  fs::remove(wav_path, error_code);
}

TEST_F(MediaExportIntegrationFixture,
       ExportFailsEarlyWhenAudibleAudioSourceIsMissing) {
  auto engine = create_engine();
  ASSERT_NE(engine, nullptr);

  AnimationAPP::MediaExportSession session;
  if (!supports_mp4_h264(session)) {
    GTEST_SKIP() << "usable MP4/H.264 encoder unavailable";
  }

  AnimationAPP::CompositionCreateParams project_params;
  project_params.width = 32u;
  project_params.height = 24u;
  project_params.duration_frames = 24u;
  ASSERT_TRUE(engine->createProject(project_params));

  const fs::path wav_path =
      unique_output_path("animationapp_export_missing_audio", ".wav");
  ASSERT_TRUE(write_test_wav_file(wav_path));

  std::vector<AnimationAPP::ImportedMediaSource> imported_sources;
  ASSERT_TRUE(engine->importMediaFile(engine->activeCompositionId(),
                                      wav_path.string(), &imported_sources));
  ASSERT_FALSE(imported_sources.empty());

  AnimationAPP::AudioLayerContent content;
  content.imported_source_id = imported_sources.front().source_id;
  content.stream_index = imported_sources.front().audio_stream_index;
  std::uint32_t audio_layer_id = 0u;
  ASSERT_TRUE(engine->createAudioLayer(engine->activeCompositionId(), content,
                                       true, 0, project_params.duration_frames,
                                       0u, "Missing Tone", &audio_layer_id));
  ASSERT_NE(audio_layer_id, 0u);

  std::error_code error_code;
  fs::remove(wav_path, error_code);

  const fs::path output =
      unique_output_path("animationapp_export_missing_audio_out", ".mp4");
  EngineMediaExportRequest request = engine_media_export_request_defaults_v1();
  request.composition_id = engine->activeCompositionId();
  request.include_audio = 1u;
  const std::string output_string = output.string();
  request.output_path = output_string.c_str();

  std::string error_text;
  EXPECT_FALSE(session.start(engine->projectSession(), request, &error_text));
  EXPECT_NE(error_text.find("audio"), std::string::npos);
}

#endif
