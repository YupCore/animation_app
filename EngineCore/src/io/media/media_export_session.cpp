#include "io/media/media_export_session.h"

#include "audio/audio_mixer.h"
#include "audio/audio_source_cache.h"
#include "io/media/ffmpeg_utils.h"
#include "io/media/codec_capability_probe.h"
#include "common/log.h"
#include "common/utilities.h"
#include "project/effect_package_index.h"
#include "project/renderer_project_session.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/renderer_presentation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

template <std::size_t N>
void copy_export_text(char (&destination)[N], const std::string& source)
{
    static_assert(N > 0u, "destination must have room for a terminator");
    std::memset(destination, 0, sizeof(destination));
    if (source.empty()) {
        return;
    }
    const std::size_t count = (std::min)(source.size(), N - 1u);
    std::memcpy(destination, source.data(), count);
    destination[count] = '\0';
}

using CodecContextOwner = ffmpeg_utils::FfmpegCodecContext;
using FormatContextOwner = ffmpeg_utils::FfmpegOutputFormatContext;
using FrameOwner = ffmpeg_utils::FfmpegFrame;
using PacketOwner = ffmpeg_utils::FfmpegPacket;
using SwsContextOwner = ffmpeg_utils::FfmpegSwsContext;
using SwrContextOwner = ffmpeg_utils::FfmpegSwrContext;

struct EncoderCandidateSpec {
    const char* id = nullptr;
    const char* name = nullptr;
    const AVPixelFormat* preferred_pixel_formats = nullptr;
};

struct ExportPairSpec {
    std::uint32_t container = 0u;
    std::uint32_t codec = 0u;
    const char* container_format_name = nullptr;
    AVCodecID codec_id = AV_CODEC_ID_NONE;
    const EncoderCandidateSpec* hardware = nullptr;
    const EncoderCandidateSpec* software = nullptr;
};

struct ResolvedEncoder {
    const ExportPairSpec* pair = nullptr;
    const EncoderCandidateSpec* candidate = nullptr;
    AVPixelFormat pixel_format = AV_PIX_FMT_NONE;
};

struct CapabilitySnapshot {
    std::uint32_t container = 0u;
    std::uint32_t codec = 0u;
    std::string hardware_id;
    std::string hardware_name;
    std::string software_id;
    std::string software_name;
    std::string audio_id;
    std::string audio_name;
};

struct AudioEncoderCandidateSpec {
    const char* id = nullptr;
    const char* name = nullptr;
};

const AVPixelFormat kNvencPixelFormats[] = {
    AV_PIX_FMT_NV12,
    AV_PIX_FMT_YUV420P,
    AV_PIX_FMT_NONE,
};

const AVPixelFormat kYuv420PixelFormats[] = {
    AV_PIX_FMT_YUV420P,
    AV_PIX_FMT_NV12,
    AV_PIX_FMT_NONE,
};

const EncoderCandidateSpec kH264NvencSpec{
    "h264_nvenc",
    "NVIDIA H.264",
    kNvencPixelFormats,
};

const EncoderCandidateSpec kLibOpenH264Spec{
    "libopenh264",
    "OpenH264",
    kYuv420PixelFormats,
};

const EncoderCandidateSpec kAv1NvencSpec{
    "av1_nvenc",
    "NVIDIA AV1",
    kNvencPixelFormats,
};

const EncoderCandidateSpec kLibSvtAv1Spec{
    "libsvtav1",
    "SVT-AV1",
    kYuv420PixelFormats,
};

const EncoderCandidateSpec kLibVpxSpec{
    "libvpx",
    "libvpx",
    kYuv420PixelFormats,
};

const EncoderCandidateSpec kLibVpxVp9Spec{
    "libvpx-vp9",
    "libvpx-vp9",
    kYuv420PixelFormats,
};

const EncoderCandidateSpec kLibAomAv1Spec{
    "libaom-av1",
    "libaom-av1",
    kYuv420PixelFormats,
};

const AudioEncoderCandidateSpec kAacSpec{
    "aac",
    "AAC",
};

const AudioEncoderCandidateSpec kLibOpusSpec{
    "libopus",
    "Opus",
};

constexpr std::array<ExportPairSpec, 5> kExportPairs{{
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264),
        "mp4",
        AV_CODEC_ID_H264,
        &kH264NvencSpec,
        &kLibOpenH264Spec,
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1),
        "mp4",
        AV_CODEC_ID_AV1,
        &kAv1NvencSpec,
        &kLibSvtAv1Spec,
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8),
        "webm",
        AV_CODEC_ID_VP8,
        nullptr,
        &kLibVpxSpec,
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9),
        "webm",
        AV_CODEC_ID_VP9,
        nullptr,
        &kLibVpxVp9Spec,
    },
    {
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM),
        static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1),
        "webm",
        AV_CODEC_ID_AV1,
        &kAv1NvencSpec,
        &kLibAomAv1Spec,
    },
}};

const AudioEncoderCandidateSpec* audio_encoder_for_container(
    std::uint32_t container)
{
    switch (static_cast<EngineMediaExportContainer>(container)) {
    case ENGINE_MEDIA_EXPORT_CONTAINER_MP4:
        return &kAacSpec;
    case ENGINE_MEDIA_EXPORT_CONTAINER_WEBM:
        return &kLibOpusSpec;
    }
    return nullptr;
}

const ExportPairSpec* find_export_pair(
    std::uint32_t container,
    std::uint32_t codec)
{
    for (const ExportPairSpec& pair : kExportPairs) {
        if (pair.container == container && pair.codec == codec) {
            return &pair;
        }
    }
    return nullptr;
}

media::CodecId codec_id_for_export_codec(std::uint32_t codec)
{
    switch (static_cast<EngineMediaExportCodec>(codec)) {
    case ENGINE_MEDIA_EXPORT_CODEC_H264:
        return ffmpeg_utils::codec_id_from_av(AV_CODEC_ID_H264);
    case ENGINE_MEDIA_EXPORT_CODEC_AV1:
        return ffmpeg_utils::codec_id_from_av(AV_CODEC_ID_AV1);
    case ENGINE_MEDIA_EXPORT_CODEC_VP8:
        return ffmpeg_utils::codec_id_from_av(AV_CODEC_ID_VP8);
    case ENGINE_MEDIA_EXPORT_CODEC_VP9:
        return ffmpeg_utils::codec_id_from_av(AV_CODEC_ID_VP9);
    }
    return media::CodecId::None;
}

bool cached_encoder_supported(
    const media::HardwareCapabilities& hardware_caps,
    std::uint32_t codec,
    const EncoderCandidateSpec* candidate)
{
    if (!candidate || !candidate->id) {
        return false;
    }
    const media::CodecId codec_id = codec_id_for_export_codec(codec);
    if (codec_id == media::CodecId::None) {
        return false;
    }
    for (const media::EncodeCapability& cap : hardware_caps.encode) {
        if (cap.codec_id == codec_id &&
            cap.encoder_id == candidate->id &&
            cap.supported) {
            return true;
        }
    }
    return false;
}

AVPixelFormat choose_pixel_format(
    const AVCodec* codec,
    const AVPixelFormat* preferred_formats)
{
    if (!codec) {
        return AV_PIX_FMT_NONE;
    }
    if (!codec->pix_fmts) {
        if (preferred_formats) {
            for (const AVPixelFormat* next = preferred_formats;
                 *next != AV_PIX_FMT_NONE;
                 ++next) {
                return *next;
            }
        }
        return AV_PIX_FMT_YUV420P;
    }
    if (preferred_formats) {
        for (const AVPixelFormat* preferred = preferred_formats;
             *preferred != AV_PIX_FMT_NONE;
             ++preferred) {
            for (const AVPixelFormat* supported = codec->pix_fmts;
                 *supported != AV_PIX_FMT_NONE;
                 ++supported) {
                if (*preferred == *supported) {
                    return *preferred;
                }
            }
        }
    }
    return codec->pix_fmts[0];
}

AVSampleFormat choose_audio_sample_format(const AVCodec* codec)
{
    if (!codec || !codec->sample_fmts) {
        return AV_SAMPLE_FMT_FLTP;
    }
    static constexpr std::array<AVSampleFormat, 5> preferred_formats{{
        AV_SAMPLE_FMT_FLTP,
        AV_SAMPLE_FMT_FLT,
        AV_SAMPLE_FMT_S16P,
        AV_SAMPLE_FMT_S16,
        AV_SAMPLE_FMT_NONE,
    }};
    for (const AVSampleFormat preferred : preferred_formats) {
        if (preferred == AV_SAMPLE_FMT_NONE) {
            break;
        }
        for (const AVSampleFormat* supported = codec->sample_fmts;
             *supported != AV_SAMPLE_FMT_NONE;
             ++supported) {
            if (*supported == preferred) {
                return preferred;
            }
        }
    }
    return codec->sample_fmts[0];
}

std::int64_t bitrate_bits_per_second(float bitrate_mbps)
{
    const double clamped_mbps =
        std::max(0.1, static_cast<double>(bitrate_mbps));
    const double bitrate_bps = clamped_mbps * 1000.0 * 1000.0;
    return static_cast<std::int64_t>(std::llround(bitrate_bps));
}

int cq_quality_value(const AVCodecID codec_id)
{
    switch (codec_id) {
    case AV_CODEC_ID_H264:
        return 23;
    case AV_CODEC_ID_AV1:
        return 32;
    case AV_CODEC_ID_VP8:
    case AV_CODEC_ID_VP9:
        return 30;
    default:
        return 28;
    }
}

bool encoder_id_is(const EncoderCandidateSpec& candidate, const char* id)
{
    return candidate.id && std::strcmp(candidate.id, id) == 0;
}

bool encoder_id_contains(const EncoderCandidateSpec& candidate, const char* text)
{
    return candidate.id && std::strstr(candidate.id, text) != nullptr;
}

bool is_crf_encoder(const EncoderCandidateSpec& candidate)
{
    return encoder_id_is(candidate, "libsvtav1") ||
           encoder_id_is(candidate, "libaom-av1") ||
           encoder_id_is(candidate, "libvpx") ||
           encoder_id_is(candidate, "libvpx-vp9");
}

bool supports_rate_control(
    const EncoderCandidateSpec& candidate,
    std::uint32_t rate_control)
{
    if (encoder_id_is(candidate, "libsvtav1") &&
        rate_control !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ)) {
        return false;
    }
    return true;
}

std::uint32_t probe_rate_control_for_candidate(
    const EncoderCandidateSpec& candidate)
{
    if (is_crf_encoder(candidate)) {
        return static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ);
    }
    return static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR);
}

void apply_encoder_defaults(
    AVCodecContext* codec_context,
    const EncoderCandidateSpec& candidate)
{
    if (!codec_context || !codec_context->priv_data) {
        return;
    }

    if (encoder_id_is(candidate, "libsvtav1")) {
        av_opt_set_int(codec_context->priv_data, "preset", 12, 0);
    } else if (encoder_id_is(candidate, "libaom-av1")) {
        av_opt_set_int(codec_context->priv_data, "cpu-used", 8, 0);
        av_opt_set_int(codec_context->priv_data, "row-mt", 1, 0);
    } else if (encoder_id_is(candidate, "libvpx") ||
               encoder_id_is(candidate, "libvpx-vp9")) {
        av_opt_set(codec_context->priv_data, "deadline", "realtime", 0);
        av_opt_set_int(codec_context->priv_data, "cpu-used", 8, 0);
    } else if (encoder_id_contains(candidate, "_nvenc")) {
        av_opt_set(codec_context->priv_data, "preset", "p4", 0);
    }
}

void apply_rate_control(
    AVCodecContext* codec_context,
    const EncoderCandidateSpec& candidate,
    std::uint32_t rate_control,
    float bitrate_mbps)
{
    if (!codec_context) {
        return;
    }

    const std::int64_t bitrate = bitrate_bits_per_second(bitrate_mbps);
    codec_context->bit_rate = bitrate;
    codec_context->rc_buffer_size =
        static_cast<int>(std::min<std::int64_t>(
            bitrate,
            static_cast<std::int64_t>((std::numeric_limits<int>::max)())));
    codec_context->rc_max_rate = 0;
    codec_context->rc_min_rate = 0;

    switch (static_cast<EngineMediaExportRateControl>(rate_control)) {
    case ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR:
        codec_context->rc_max_rate = bitrate;
        codec_context->rc_min_rate = bitrate;
        if (encoder_id_contains(candidate, "_nvenc")) {
            av_opt_set(codec_context->priv_data, "rc", "cbr", 0);
        }
        break;
    case ENGINE_MEDIA_EXPORT_RATE_CONTROL_VBR:
        codec_context->rc_max_rate = bitrate;
        if (encoder_id_contains(candidate, "_nvenc")) {
            av_opt_set(codec_context->priv_data, "rc", "vbr", 0);
        }
        break;
    case ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ: {
        const int quality = cq_quality_value(codec_context->codec_id);
        if (encoder_id_contains(candidate, "_nvenc")) {
            codec_context->bit_rate = bitrate;
            av_opt_set(codec_context->priv_data, "rc", "vbr", 0);
            av_opt_set_int(codec_context->priv_data, "cq", quality, 0);
        } else if (is_crf_encoder(candidate)) {
            codec_context->bit_rate = 0;
            codec_context->rc_buffer_size = 0;
            av_opt_set_int(codec_context->priv_data, "crf", quality, 0);
        } else {
            av_opt_set_int(codec_context->priv_data, "cq", quality, 0);
            codec_context->bit_rate = bitrate;
        }
        break;
    }
    default:
        break;
    }
}

bool prepare_encoder_context(
    const ExportPairSpec& pair,
    const EncoderCandidateSpec& candidate,
    int width,
    int height,
    AVRational time_base,
    std::uint32_t rate_control,
    float bitrate_mbps,
    int global_header_flags,
    CodecContextOwner* out_context,
    AVPixelFormat* out_pixel_format,
    std::string* out_error)
{
    if (!out_context || !out_pixel_format) {
        return false;
    }

    if (!supports_rate_control(candidate, rate_control)) {
        if (out_error) {
            *out_error = std::string(candidate.id) +
                         " does not support the requested rate control mode";
        }
        return false;
    }

    const AVCodec* codec = avcodec_find_encoder_by_name(candidate.id);
    if (!codec) {
        if (out_error) {
            *out_error = std::string("encoder not found: ") + candidate.id;
        }
        return false;
    }

    CodecContextOwner context(avcodec_alloc_context3(codec));
    if (!context.ctx) {
        if (out_error) {
            *out_error = std::string("failed to allocate codec context for ") +
                         candidate.id;
        }
        return false;
    }

    const AVPixelFormat pixel_format = choose_pixel_format(
        codec,
        candidate.preferred_pixel_formats);
    if (pixel_format == AV_PIX_FMT_NONE) {
        if (out_error) {
            *out_error = std::string("failed to choose pixel format for ") +
                         candidate.id;
        }
        return false;
    }

    context.ctx->codec_type = AVMEDIA_TYPE_VIDEO;
    context.ctx->codec_id = pair.codec_id;
    context.ctx->width = width;
    context.ctx->height = height;
    context.ctx->pix_fmt = pixel_format;
    context.ctx->time_base = time_base;
    context.ctx->framerate = AVRational{time_base.den, time_base.num};
    context.ctx->gop_size = std::max(
        1,
        time_base.den / (time_base.num > 0 ? time_base.num : 1));
    context.ctx->max_b_frames = 0;
    context.ctx->flags |= global_header_flags;
    context.ctx->color_range = AVCOL_RANGE_JPEG;

    apply_encoder_defaults(context.ctx, candidate);
    apply_rate_control(
        context.ctx,
        candidate,
        rate_control,
        bitrate_mbps);

    AVDictionary* options = nullptr;
    const int open_result = avcodec_open2(context.ctx, codec, &options);
    av_dict_free(&options);
    if (open_result < 0) {
        if (out_error) {
            *out_error = std::string(candidate.id) + ": " +
                         ffmpeg_utils::error_string(open_result);
        }
        return false;
    }

    *out_pixel_format = pixel_format;
    *out_context = std::move(context);
    return true;
}

bool allocate_video_frame(
    AVPixelFormat pixel_format,
    int width,
    int height,
    FrameOwner* out_frame,
    std::string* out_error)
{
    if (!out_frame) {
        return false;
    }
    FrameOwner frame(av_frame_alloc());
    if (!frame.frame) {
        if (out_error) {
            *out_error = "failed to allocate video frame";
        }
        return false;
    }
    frame.frame->format = static_cast<int>(pixel_format);
    frame.frame->width = width;
    frame.frame->height = height;
    const int buffer_result = av_frame_get_buffer(frame.frame, 32);
    if (buffer_result < 0) {
        if (out_error) {
            *out_error = std::string("failed to allocate video frame buffer: ") +
                         ffmpeg_utils::error_string(buffer_result);
        }
        return false;
    }
    *out_frame = std::move(frame);
    return true;
}

bool drain_encoder_packets(
    AVCodecContext* codec_context,
    AVFormatContext* format_context,
    AVStream* stream,
    AVPacket* packet,
    std::string* out_error)
{
    if (!codec_context || !format_context || !stream || !packet) {
        return false;
    }

    while (true) {
        const int receive_result = avcodec_receive_packet(codec_context, packet);
        if (receive_result == AVERROR(EAGAIN) || receive_result == AVERROR_EOF) {
            return true;
        }
        if (receive_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to receive encoded packet: ") +
                             ffmpeg_utils::error_string(receive_result);
            }
            return false;
        }

        av_packet_rescale_ts(packet, codec_context->time_base, stream->time_base);
        packet->stream_index = stream->index;
        const int write_result = av_interleaved_write_frame(format_context, packet);
        if (write_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to write encoded packet: ") +
                             ffmpeg_utils::error_string(write_result);
            }
            return false;
        }
    }
}

bool probe_encoder_candidate(
    const ExportPairSpec& pair,
    const EncoderCandidateSpec& candidate,
    int width,
    int height,
    std::uint32_t rate_control,
    float bitrate_mbps,
    AVPixelFormat* out_pixel_format,
    std::string* out_error)
{
    CodecContextOwner codec_context;
    AVPixelFormat pixel_format = AV_PIX_FMT_NONE;
    std::string error;
    if (!prepare_encoder_context(
            pair,
            candidate,
            width,
            height,
            AVRational{1, ffmpeg_utils::kProbeFps},
            rate_control,
            bitrate_mbps,
            0,
            &codec_context,
            &pixel_format,
            &error)) {
        if (out_error) {
            *out_error = error.empty()
                ? std::string("failed to prepare encoder context for ") +
                      candidate.id
                : error;
        }
        return false;
    }

    FrameOwner frame;
    if (!allocate_video_frame(
            pixel_format,
            width,
            height,
            &frame,
            &error)) {
        if (out_error) {
            *out_error = error.empty()
                ? std::string("failed to allocate probe frame for ") +
                      candidate.id
                : error;
        }
        return false;
    }

    if (av_frame_make_writable(frame.frame) < 0) {
        if (out_error) {
            *out_error = std::string("failed to make probe frame writable for ") +
                         candidate.id;
        }
        return false;
    }
    for (int plane = 0; plane < AV_NUM_DATA_POINTERS; ++plane) {
        if (!frame.frame->data[plane] || frame.frame->linesize[plane] <= 0) {
            continue;
        }
        const int plane_height =
            plane == 0 ? frame.frame->height : std::max(1, frame.frame->height / 2);
        std::memset(
            frame.frame->data[plane],
            0,
            static_cast<std::size_t>(frame.frame->linesize[plane]) *
                static_cast<std::size_t>(plane_height));
    }
    frame.frame->pts = 0;

    const int send_result = avcodec_send_frame(codec_context.ctx, frame.frame);
    if (send_result < 0) {
        if (out_error) {
            *out_error = std::string("failed to send probe frame: ") +
                         ffmpeg_utils::error_string(send_result);
        }
        return false;
    }

    PacketOwner packet(av_packet_alloc());
    if (!packet.packet) {
        if (out_error) {
            *out_error = std::string("failed to allocate probe packet for ") +
                         candidate.id;
        }
        return false;
    }

    bool produced_packet = false;
    while (true) {
        const int receive_result =
            avcodec_receive_packet(codec_context.ctx, packet.packet);
        if (receive_result == AVERROR(EAGAIN) || receive_result == AVERROR_EOF) {
            break;
        }
        if (receive_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to receive probe packet: ") +
                             ffmpeg_utils::error_string(receive_result);
            }
            return false;
        }
        produced_packet = true;
        av_packet_unref(packet.packet);
        break;
    }

    if (!produced_packet) {
        const int flush_result = avcodec_send_frame(codec_context.ctx, nullptr);
        if (flush_result < 0 && flush_result != AVERROR_EOF) {
            if (out_error) {
                *out_error = std::string("failed to flush probe encoder: ") +
                             ffmpeg_utils::error_string(flush_result);
            }
            return false;
        }
        while (true) {
            const int receive_result =
                avcodec_receive_packet(codec_context.ctx, packet.packet);
            if (receive_result == AVERROR(EAGAIN) ||
                receive_result == AVERROR_EOF) {
                break;
            }
            if (receive_result < 0) {
                if (out_error) {
                    *out_error = std::string("failed to receive flushed probe packet: ") +
                                 ffmpeg_utils::error_string(receive_result);
                }
                return false;
            }
            produced_packet = true;
            av_packet_unref(packet.packet);
            break;
        }
    }

    if (!produced_packet) {
        if (out_error) {
            *out_error = std::string("encoder produced no probe packet: ") +
                         candidate.id;
        }
        return false;
    }

    if (out_pixel_format) {
        *out_pixel_format = pixel_format;
    }
    return true;
}

bool probe_audio_encoder_candidate(
    const AudioEncoderCandidateSpec& candidate,
    std::string* out_error)
{
    const AVCodec* codec = avcodec_find_encoder_by_name(candidate.id);
    if (!codec) {
        if (out_error) {
            *out_error = std::string("audio encoder not found: ") + candidate.id;
        }
        return false;
    }

    CodecContextOwner context(avcodec_alloc_context3(codec));
    if (!context.ctx) {
        if (out_error) {
            *out_error = std::string("failed to allocate audio codec context for ") +
                candidate.id;
        }
        return false;
    }

    context.ctx->codec_type = AVMEDIA_TYPE_AUDIO;
    context.ctx->codec_id = codec->id;
    context.ctx->sample_fmt = choose_audio_sample_format(codec);
    context.ctx->sample_rate = static_cast<int>(kAudioPreviewSampleRate);
    context.ctx->time_base = AVRational{1, static_cast<int>(kAudioPreviewSampleRate)};
    AVChannelLayout stereo_layout = AV_CHANNEL_LAYOUT_STEREO;
    if (av_channel_layout_copy(&context.ctx->ch_layout, &stereo_layout) < 0) {
        if (out_error) {
            *out_error = std::string("failed to set channel layout for ") +
                candidate.id;
        }
        return false;
    }
    context.ctx->bit_rate = 192000;

    const int open_result = avcodec_open2(context.ctx, codec, nullptr);
    if (open_result < 0) {
        if (out_error) {
            *out_error = std::string(candidate.id) + ": " +
                ffmpeg_utils::error_string(open_result);
        }
        return false;
    }
    return true;
}

std::vector<CapabilitySnapshot> conservative_capability_snapshots()
{
    std::vector<CapabilitySnapshot> snapshots;
    snapshots.reserve(kExportPairs.size());
    for (const ExportPairSpec& pair : kExportPairs) {
        CapabilitySnapshot snapshot;
        snapshot.container = pair.container;
        snapshot.codec = pair.codec;
        if (pair.software) {
            snapshot.software_id = pair.software->id;
            snapshot.software_name = pair.software->name;
        }
        if (const AudioEncoderCandidateSpec* audio =
                audio_encoder_for_container(pair.container)) {
            std::string audio_error;
            if (probe_audio_encoder_candidate(*audio, &audio_error)) {
                snapshot.audio_id = audio->id;
                snapshot.audio_name = audio->name;
            }
        }
        if (!snapshot.software_id.empty()) {
            snapshots.push_back(std::move(snapshot));
        }
    }
    return snapshots;
}

std::vector<CapabilitySnapshot> cached_capability_snapshots(
    const media::HardwareCapabilities* hardware_caps)
{
    if (!hardware_caps || hardware_caps->encode.empty()) {
        return conservative_capability_snapshots();
    }

    std::vector<CapabilitySnapshot> snapshots;
    snapshots.reserve(kExportPairs.size());
    for (const ExportPairSpec& pair : kExportPairs) {
        CapabilitySnapshot snapshot;
        snapshot.container = pair.container;
        snapshot.codec = pair.codec;

        if (cached_encoder_supported(*hardware_caps, pair.codec, pair.hardware)) {
            snapshot.hardware_id = pair.hardware->id;
            snapshot.hardware_name = pair.hardware->name;
        }
        if (cached_encoder_supported(*hardware_caps, pair.codec, pair.software)) {
            snapshot.software_id = pair.software->id;
            snapshot.software_name = pair.software->name;
        }
        if (const AudioEncoderCandidateSpec* audio =
                audio_encoder_for_container(pair.container)) {
            std::string audio_error;
            if (probe_audio_encoder_candidate(*audio, &audio_error)) {
                snapshot.audio_id = audio->id;
                snapshot.audio_name = audio->name;
            }
        }
        if (!snapshot.hardware_id.empty() || !snapshot.software_id.empty()) {
            snapshots.push_back(std::move(snapshot));
        }
    }
    return snapshots;
}

const AudioEncoderCandidateSpec* resolve_audio_encoder_for_container(
    std::uint32_t container,
    std::string* out_error)
{
    const AudioEncoderCandidateSpec* candidate =
        audio_encoder_for_container(container);
    if (!candidate) {
        if (out_error) {
            *out_error = "selected export container does not support audio";
        }
        return nullptr;
    }
    std::string audio_error;
    if (!probe_audio_encoder_candidate(*candidate, &audio_error)) {
        if (out_error) {
            *out_error = audio_error.empty()
                ? std::string("required audio encoder is unavailable for selected container")
                : audio_error;
        }
        return nullptr;
    }
    return candidate;
}

bool resolve_encoder_for_request(
    const EngineMediaExportRequest& request,
    int width,
    int height,
    std::string* out_error,
    ResolvedEncoder* out_resolved)
{
    if (!out_resolved) {
        return false;
    }

    const ExportPairSpec* pair = find_export_pair(request.container, request.codec);
    if (!pair) {
        if (out_error) {
            *out_error = "unsupported media export container/codec pair";
        }
        return false;
    }

    ResolvedEncoder resolved;
    resolved.pair = pair;
    std::string hardware_failure;
    std::string software_failure;

    const auto try_candidate =
        [&](const EncoderCandidateSpec* candidate, std::string* out_failure) -> bool {
        if (!candidate) {
            if (out_failure) {
                *out_failure = "encoder candidate is unavailable";
            }
            return false;
        }
        AVPixelFormat pixel_format = AV_PIX_FMT_NONE;
        if (!probe_encoder_candidate(
                *pair,
                *candidate,
                width,
                height,
                request.rate_control,
                request.bitrate_mbps,
                &pixel_format,
                out_failure)) {
            if (out_failure && out_failure->empty()) {
                *out_failure = std::string("probe failed for encoder ") +
                               candidate->id;
            }
            return false;
        }
        resolved.candidate = candidate;
        resolved.pixel_format = pixel_format;
        return true;
    };

    switch (static_cast<EngineMediaExportEncoderMode>(request.encoder_mode)) {
    case ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO:
        if (!try_candidate(pair->hardware, &hardware_failure) &&
            !try_candidate(pair->software, &software_failure)) {
            if (out_error) {
                *out_error =
                    "no usable encoder found for requested export; hardware " +
                    std::string(pair->hardware ? pair->hardware->id : "<none>") +
                    " failed: " +
                    (hardware_failure.empty() ? std::string("unavailable")
                                              : hardware_failure) +
                    "; software " +
                    std::string(pair->software ? pair->software->id : "<none>") +
                    " failed: " +
                    (software_failure.empty() ? std::string("unavailable")
                                              : software_failure);
            }
            return false;
        }
        break;
    case ENGINE_MEDIA_EXPORT_ENCODER_MODE_HARDWARE:
        if (!try_candidate(pair->hardware, &hardware_failure)) {
            if (out_error) {
                *out_error =
                    "requested hardware encoder is unavailable for export: " +
                    std::string(pair->hardware ? pair->hardware->id : "<none>") +
                    " (" +
                    (hardware_failure.empty() ? std::string("unavailable")
                                              : hardware_failure) +
                    ")";
            }
            return false;
        }
        break;
    case ENGINE_MEDIA_EXPORT_ENCODER_MODE_SOFTWARE:
        if (!try_candidate(pair->software, &software_failure)) {
            if (out_error) {
                *out_error =
                    "requested software encoder is unavailable for export: " +
                    std::string(pair->software ? pair->software->id : "<none>") +
                    " (" +
                    (software_failure.empty() ? std::string("unavailable")
                                              : software_failure) +
                    ")";
            }
            return false;
        }
        break;
    default:
        if (out_error) {
            *out_error = "unsupported encoder mode";
        }
        return false;
    }

    *out_resolved = resolved;
    return true;
}

bool ensure_parent_directory(
    const std::string& output_path,
    std::string* out_error)
{
    if (output_path.empty()) {
        if (out_error) {
            *out_error = "media export output path is empty";
        }
        return false;
    }

    const fs::path path(output_path);
    const fs::path parent = path.parent_path();
    if (parent.empty()) {
        return true;
    }

    std::error_code error_code;
    fs::create_directories(parent, error_code);
    if (error_code) {
        if (out_error) {
            *out_error = std::string("failed to create export directory: ") +
                         error_code.message();
        }
        return false;
    }
    return true;
}

std::int64_t composition_frame_to_audio_sample(
    std::uint32_t fps_num,
    std::uint32_t fps_den,
    std::int64_t frame_index)
{
    if (fps_num == 0u || fps_den == 0u || frame_index <= 0) {
        return 0;
    }
    const double seconds =
        static_cast<double>(frame_index) *
        static_cast<double>(fps_den) /
        static_cast<double>(fps_num);
    return static_cast<std::int64_t>(std::llround(
        seconds * static_cast<double>(kAudioPreviewSampleRate)));
}

bool mix_items_have_audible_audio(
    const std::vector<AudioLayerMixItem>& layers)
{
    return std::any_of(
        layers.begin(),
        layers.end(),
        [](const AudioLayerMixItem& layer) {
            return layer.source_id != 0u &&
                layer.timeline_end_sample > layer.timeline_start_sample;
        });
}

bool prepare_audio_encoder_context(
    const AudioEncoderCandidateSpec& candidate,
    int global_header_flags,
    CodecContextOwner* out_context,
    std::string* out_error)
{
    if (!out_context) {
        return false;
    }
    const AVCodec* codec = avcodec_find_encoder_by_name(candidate.id);
    if (!codec) {
        if (out_error) {
            *out_error = std::string("audio encoder not found: ") + candidate.id;
        }
        return false;
    }

    CodecContextOwner context(avcodec_alloc_context3(codec));
    if (!context.ctx) {
        if (out_error) {
            *out_error = std::string("failed to allocate audio codec context for ") +
                candidate.id;
        }
        return false;
    }

    context.ctx->codec_type = AVMEDIA_TYPE_AUDIO;
    context.ctx->codec_id = codec->id;
    context.ctx->sample_fmt = choose_audio_sample_format(codec);
    context.ctx->sample_rate = static_cast<int>(kAudioPreviewSampleRate);
    context.ctx->time_base = AVRational{1, static_cast<int>(kAudioPreviewSampleRate)};
    context.ctx->flags |= global_header_flags;
    context.ctx->bit_rate = 192000;
    AVChannelLayout stereo_layout = AV_CHANNEL_LAYOUT_STEREO;
    if (av_channel_layout_copy(&context.ctx->ch_layout, &stereo_layout) < 0) {
        if (out_error) {
            *out_error = std::string("failed to set audio channel layout for ") +
                candidate.id;
        }
        return false;
    }

    const int open_result = avcodec_open2(context.ctx, codec, nullptr);
    if (open_result < 0) {
        if (out_error) {
            *out_error = std::string(candidate.id) + ": " +
                ffmpeg_utils::error_string(open_result);
        }
        return false;
    }

    *out_context = std::move(context);
    return true;
}

void remove_output_file_if_present(const std::string& output_path)
{
    if (output_path.empty()) {
        return;
    }
    std::error_code error_code;
    fs::remove(fs::path(output_path), error_code);
}

} // namespace

struct MediaExportSession::Impl {
    struct Job {
        bool active = false;
        std::uint32_t state =
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_IDLE);
        bool include_audio = false;
        bool audible_audio_present = false;
        std::uint32_t composition_id = 0u;
        std::uint32_t width = 0u;
        std::uint32_t height = 0u;
        std::uint32_t fps_num = 0u;
        std::uint32_t fps_den = 0u;
        std::uint32_t duration_frames = 0u;
        std::array<float, 4> background_rgba{};
        std::string output_path;
        std::string resolved_encoder_id;
        std::string resolved_encoder_name;
        std::string error_text;
        std::int64_t completed_frames = 0;
        std::int64_t total_audio_samples = 0;
        std::int64_t encoded_audio_samples = 0;
        ResolvedEncoder resolved_encoder;
        bool trailer_written = false;
    };

    LayerCompositePass layer_composite_pass;
    EffectPackageIndex effect_package_index;
    EffectExecutor effect_executor;
    CompositionRenderer composition_renderer{
        &layer_composite_pass,
        &effect_executor,
        &effect_package_index};
    RendererPresentation presentation;
    FrameCache frame_cache;
    FrameCacheConfig frame_cache_config = make_frame_cache_config();
    FormatContextOwner format_context;
    CodecContextOwner codec_context;
    FrameOwner frame;
    PacketOwner packet;
    SwsContextOwner sws_context;
    AVStream* stream = nullptr;
    AudioSourceCache audio_source_cache;
    std::vector<AudioLayerMixItem> audio_mix_items;
    CodecContextOwner audio_codec_context;
    FrameOwner audio_frame;
    PacketOwner audio_packet;
    SwrContextOwner audio_swr_context;
    AVStream* audio_stream = nullptr;
    std::vector<float> mixed_audio;
    std::vector<std::uint8_t> rgba8_pixels;
    Job job;
    bool render_stack_ready = false;

    void fill_progress(EngineMediaExportProgress* out_progress) const
    {
        if (!out_progress) {
            return;
        }

        *out_progress = engine_media_export_progress_defaults_v1();
        out_progress->state = job.state;
        out_progress->composition_id = job.composition_id;
        out_progress->total_frames = static_cast<std::int64_t>(job.duration_frames);
        out_progress->completed_frames = (std::max)(
            std::int64_t{0},
            (std::min)(
                job.completed_frames,
                static_cast<std::int64_t>(job.duration_frames)));
        copy_export_text(out_progress->output_path, job.output_path);
        copy_export_text(
            out_progress->resolved_encoder_id,
            job.resolved_encoder_id);
        copy_export_text(
            out_progress->resolved_encoder_name,
            job.resolved_encoder_name);
        copy_export_text(out_progress->error_text, job.error_text);
    }

    ~Impl()
    {
        reset_runtime_resources();
        if (render_stack_ready) {
            frame_cache.shutdown();
            composition_renderer.shutdown();
            presentation.shutdown();
            effect_executor.shutdown();
            layer_composite_pass.shutdown();
        }
    }

    static FrameCacheConfig make_frame_cache_config()
    {
        FrameCacheConfig config;
        config.max_entries = 8u;
        config.max_megapixels_per_entry = 64u;
        config.allow_layer_source_entries = true;
        config.allow_post_effect_layer_entries = true;
        config.allow_composition_preview_entries = false;
        config.allow_composition_export_entries = true;
        return config;
    }

    void reset_runtime_resources()
    {
        sws_context = SwsContextOwner{};
        packet = PacketOwner{};
        frame = FrameOwner{};
        codec_context = CodecContextOwner{};
        audio_packet = PacketOwner{};
        audio_frame = FrameOwner{};
        audio_codec_context = CodecContextOwner{};
        format_context = FormatContextOwner{};
        audio_swr_context = SwrContextOwner{};
        stream = nullptr;
        audio_stream = nullptr;
        audio_mix_items.clear();
        mixed_audio.clear();
        rgba8_pixels.clear();
    }

    void fail_job(const std::string& error_text)
    {
        if (!error_text.empty()) {
            ENGINE_LOG_ERROR("MediaExportSession - %s", error_text.c_str());
        }
        job.active = false;
        job.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_FAILED);
        job.error_text = error_text;
        const std::string output_path = job.output_path;
        reset_runtime_resources();
        if (!output_path.empty()) {
            remove_output_file_if_present(output_path);
        }
    }

    void cancel_active_job()
    {
        if (!job.active) {
            reset_runtime_resources();
            return;
        }
        job.active = false;
        job.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_FAILED);
        job.error_text = "media export was cancelled";
        const std::string output_path = job.output_path;
        reset_runtime_resources();
        if (!output_path.empty()) {
            remove_output_file_if_present(output_path);
        }
    }

    bool ensure_render_stack_ready()
    {
        if (render_stack_ready) {
            return true;
        }
        if (!layer_composite_pass.initialize()) {
            ENGINE_LOG_ERROR("MediaExportSession - layer composite pass init failed");
            return false;
        }
        effect_package_index.rebuild(
            std::filesystem::path(Utilities::getAssetsBasePath()) / "effects",
            std::filesystem::path(Utilities::getAssetsBasePath()) / "effects" / "user");
        if (!effect_executor.initialize()) {
            ENGINE_LOG_ERROR("MediaExportSession - effect executor init failed");
            return false;
        }
        if (!presentation.initialize()) {
            ENGINE_LOG_ERROR("MediaExportSession - presentation init failed");
            return false;
        }
        if (!composition_renderer.initialize()) {
            ENGINE_LOG_ERROR("MediaExportSession - composition renderer init failed");
            return false;
        }
        if (!frame_cache.initialize(frame_cache_config)) {
            ENGINE_LOG_ERROR("MediaExportSession - frame cache init failed");
            return false;
        }
        render_stack_ready = true;
        return true;
    }

    bool begin_job(
        const RendererProjectSession& project_session,
        const EngineMediaExportRequest& request,
        std::string* out_error)
    {
        ffmpeg_utils::init_once();

        if (job.active) {
            if (out_error) {
                *out_error = "media export already active";
            }
            return false;
        }
        if (!project_session.hasActiveProject()) {
            if (out_error) {
                *out_error = "media export requires an active project";
            }
            return false;
        }

        const ProjectDocument& document = project_session.document();
        const Composition* composition =
            find_composition_by_id(document, request.composition_id);
        if (!composition) {
            if (out_error) {
                *out_error = "media export composition was not found";
            }
            return false;
        }
        if (composition->width == 0u || composition->height == 0u ||
            composition->fps_num == 0u || composition->fps_den == 0u ||
            composition->duration_frames == 0u) {
            if (out_error) {
                *out_error = "media export composition has invalid settings";
            }
            return false;
        }
        if ((composition->width % 2u) != 0u || (composition->height % 2u) != 0u) {
            if (out_error) {
                *out_error =
                    "media export requires even composition dimensions for 4:2:0 encoders";
            }
            return false;
        }

        ResolvedEncoder resolved;
        if (!resolve_encoder_for_request(
                request,
                static_cast<int>(composition->width),
                static_cast<int>(composition->height),
                out_error,
                &resolved)) {
            return false;
        }

        audio_mix_items.clear();
        audio_source_cache.syncImportedSources({});
        const AudioEncoderCandidateSpec* resolved_audio_encoder = nullptr;
        if (request.include_audio != 0u) {
            audio_source_cache.syncImportedSources(document.imported_media);
            if (!project_session.getAudioLayerMixItems(composition->id, &audio_mix_items)) {
                if (out_error) {
                    *out_error = "failed to build audio mix items for export";
                }
                return false;
            }
            const bool has_audible_audio = mix_items_have_audible_audio(audio_mix_items);
            if (has_audible_audio) {
                if (!audio_source_cache.primeForLayers(audio_mix_items)) {
                    if (out_error) {
                        *out_error =
                            "failed to prepare decoded audio sources for export";
                    }
                    return false;
                }
                resolved_audio_encoder = resolve_audio_encoder_for_container(
                    request.container,
                    out_error);
                if (!resolved_audio_encoder) {
                    return false;
                }
            }
        }

        if (!ensure_parent_directory(request.output_path ? request.output_path : "", out_error)) {
            return false;
        }
        if (!ensure_render_stack_ready()) {
            if (out_error) {
                *out_error = "failed to initialize media export render stack";
            }
            return false;
        }

        frame_cache.invalidateAll();
        composition_renderer.setPreviewPlaybackActive(false);
        composition_renderer.setPreviewFrameDropPolicy(false);

        if (!presentation.setViewport(
                0,
                0,
                static_cast<int>(composition->width),
                static_cast<int>(composition->height))) {
            if (out_error) {
                *out_error = "failed to allocate export presentation target";
            }
            return false;
        }
        presentation.setSamplingMode(ViewportSamplingMode::Pixelated);
        presentation.setTransparencyBackground(
            TransparencyBackgroundMode::Solid,
            composition->bg_rgba[0],
            composition->bg_rgba[1],
            composition->bg_rgba[2]);

        AVFormatContext* raw_format_context = nullptr;
        const int alloc_result = avformat_alloc_output_context2(
            &raw_format_context,
            nullptr,
            resolved.pair->container_format_name,
            request.output_path);
        if (alloc_result < 0 || !raw_format_context) {
            if (out_error) {
                *out_error = std::string("failed to allocate export muxer: ") +
                             ffmpeg_utils::error_string(alloc_result);
            }
            return false;
        }
        FormatContextOwner next_format_context(raw_format_context);

        AVStream* created_stream =
            avformat_new_stream(next_format_context.ctx, nullptr);
        if (!created_stream) {
            if (out_error) {
                *out_error = "failed to create export stream";
            }
            return false;
        }

        CodecContextOwner next_codec_context;
        AVPixelFormat encoder_pixel_format = AV_PIX_FMT_NONE;
        const AVRational time_base{
            static_cast<int>(composition->fps_den),
            static_cast<int>(composition->fps_num),
        };
        if (!prepare_encoder_context(
                *resolved.pair,
                *resolved.candidate,
                static_cast<int>(composition->width),
                static_cast<int>(composition->height),
                time_base,
                request.rate_control,
                request.bitrate_mbps,
                (next_format_context.ctx->oformat->flags & AVFMT_GLOBALHEADER)
                    ? AV_CODEC_FLAG_GLOBAL_HEADER
                    : 0,
                &next_codec_context,
                &encoder_pixel_format,
                out_error)) {
            return false;
        }

        const int parameters_result = avcodec_parameters_from_context(
            created_stream->codecpar,
            next_codec_context.ctx);
        if (parameters_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to copy encoder parameters: ") +
                             ffmpeg_utils::error_string(parameters_result);
            }
            return false;
        }
        created_stream->time_base = next_codec_context.ctx->time_base;

        CodecContextOwner next_audio_codec_context;
        FrameOwner next_audio_frame;
        PacketOwner next_audio_packet;
        SwrContextOwner next_audio_swr_context;
        AVStream* created_audio_stream = nullptr;
        if (resolved_audio_encoder) {
            created_audio_stream =
                avformat_new_stream(next_format_context.ctx, nullptr);
            if (!created_audio_stream) {
                if (out_error) {
                    *out_error = "failed to create export audio stream";
                }
                return false;
            }
            if (!prepare_audio_encoder_context(
                    *resolved_audio_encoder,
                    (next_format_context.ctx->oformat->flags & AVFMT_GLOBALHEADER)
                        ? AV_CODEC_FLAG_GLOBAL_HEADER
                        : 0,
                    &next_audio_codec_context,
                    out_error)) {
                return false;
            }

            const int audio_parameters_result = avcodec_parameters_from_context(
                created_audio_stream->codecpar,
                next_audio_codec_context.ctx);
            if (audio_parameters_result < 0) {
                if (out_error) {
                    *out_error = std::string(
                        "failed to copy audio encoder parameters: ") +
                        ffmpeg_utils::error_string(audio_parameters_result);
                }
                return false;
            }
            created_audio_stream->time_base = next_audio_codec_context.ctx->time_base;

            next_audio_frame = FrameOwner(av_frame_alloc());
            if (!next_audio_frame.frame) {
                if (out_error) {
                    *out_error = "failed to allocate export audio frame";
                }
                return false;
            }
            next_audio_frame.frame->format =
                static_cast<int>(next_audio_codec_context.ctx->sample_fmt);
            next_audio_frame.frame->sample_rate =
                next_audio_codec_context.ctx->sample_rate;
            if (av_channel_layout_copy(
                    &next_audio_frame.frame->ch_layout,
                    &next_audio_codec_context.ctx->ch_layout) < 0) {
                if (out_error) {
                    *out_error = "failed to copy export audio channel layout";
                }
                return false;
            }
            const int audio_frame_size =
                next_audio_codec_context.ctx->frame_size > 0
                    ? next_audio_codec_context.ctx->frame_size
                    : 1024;
            next_audio_frame.frame->nb_samples = audio_frame_size;
            const int audio_buffer_result =
                av_frame_get_buffer(next_audio_frame.frame, 0);
            if (audio_buffer_result < 0) {
                if (out_error) {
                    *out_error = std::string("failed to allocate export audio buffer: ") +
                        ffmpeg_utils::error_string(audio_buffer_result);
                }
                return false;
            }

            SwrContext* raw_audio_swr = nullptr;
            AVChannelLayout input_layout = AV_CHANNEL_LAYOUT_STEREO;
            const int swr_result = swr_alloc_set_opts2(
                &raw_audio_swr,
                &next_audio_codec_context.ctx->ch_layout,
                next_audio_codec_context.ctx->sample_fmt,
                next_audio_codec_context.ctx->sample_rate,
                &input_layout,
                AV_SAMPLE_FMT_FLT,
                static_cast<int>(kAudioPreviewSampleRate),
                0,
                nullptr);
            if (swr_result < 0 || !raw_audio_swr) {
                if (out_error) {
                    *out_error = "failed to allocate export audio converter";
                }
                return false;
            }
            next_audio_swr_context = SwrContextOwner(raw_audio_swr);
            if (swr_init(next_audio_swr_context.ctx) < 0) {
                if (out_error) {
                    *out_error = "failed to initialize export audio converter";
                }
                return false;
            }

            next_audio_packet = PacketOwner(av_packet_alloc());
            if (!next_audio_packet.packet) {
                if (out_error) {
                    *out_error = "failed to allocate export audio packet";
                }
                return false;
            }
        }

        if (!(next_format_context.ctx->oformat->flags & AVFMT_NOFILE)) {
            const int open_result = avio_open(
                &next_format_context.ctx->pb,
                request.output_path,
                AVIO_FLAG_WRITE);
            if (open_result < 0) {
                if (out_error) {
                    *out_error = std::string("failed to open export output path: ") +
                                 ffmpeg_utils::error_string(open_result);
                }
                return false;
            }
        }

        const int header_result = avformat_write_header(next_format_context.ctx, nullptr);
        if (header_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to write export header: ") +
                             ffmpeg_utils::error_string(header_result);
            }
            return false;
        }

        FrameOwner next_frame;
        if (!allocate_video_frame(
                encoder_pixel_format,
                static_cast<int>(composition->width),
                static_cast<int>(composition->height),
                &next_frame,
                out_error)) {
            return false;
        }

        SwsContext* raw_sws_context = sws_getContext(
            static_cast<int>(composition->width),
            static_cast<int>(composition->height),
            AV_PIX_FMT_RGBA,
            static_cast<int>(composition->width),
            static_cast<int>(composition->height),
            encoder_pixel_format,
            SWS_BILINEAR,
            nullptr,
            nullptr,
            nullptr);
        if (!raw_sws_context) {
            if (out_error) {
                *out_error = "failed to allocate export color converter";
            }
            return false;
        }

        PacketOwner next_packet(av_packet_alloc());
        if (!next_packet.packet) {
            if (out_error) {
                *out_error = "failed to allocate export packet";
            }
            return false;
        }

        rgba8_pixels.assign(
            static_cast<std::size_t>(composition->width) *
                static_cast<std::size_t>(composition->height) * 4u,
            0u);
        format_context = std::move(next_format_context);
        codec_context = std::move(next_codec_context);
        frame = std::move(next_frame);
        packet = std::move(next_packet);
        sws_context = SwsContextOwner(raw_sws_context);
        stream = created_stream;
        audio_codec_context = std::move(next_audio_codec_context);
        audio_frame = std::move(next_audio_frame);
        audio_packet = std::move(next_audio_packet);
        audio_swr_context = std::move(next_audio_swr_context);
        audio_stream = created_audio_stream;

        job = Job{};
        job.active = true;
        job.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_ACTIVE);
        job.include_audio = request.include_audio != 0u;
        job.audible_audio_present = resolved_audio_encoder != nullptr;
        job.composition_id = composition->id;
        job.width = composition->width;
        job.height = composition->height;
        job.fps_num = composition->fps_num;
        job.fps_den = composition->fps_den;
        job.duration_frames = composition->duration_frames;
        job.total_audio_samples = composition_frame_to_audio_sample(
            composition->fps_num,
            composition->fps_den,
            static_cast<std::int64_t>(composition->duration_frames));
        job.background_rgba = composition->bg_rgba;
        job.output_path = request.output_path ? request.output_path : "";
        job.resolved_encoder = resolved;
        job.resolved_encoder_id = resolved.candidate->id;
        job.resolved_encoder_name = resolved.candidate->name;
        return true;
    }

    bool encode_current_frame(std::string* out_error)
    {
        if (!codec_context.ctx || !frame.frame || !packet.packet || !sws_context.ctx ||
            !stream || rgba8_pixels.empty()) {
            if (out_error) {
                *out_error = "export session is not initialized";
            }
            return false;
        }

        if (av_frame_make_writable(frame.frame) < 0) {
            if (out_error) {
                *out_error = "failed to make export frame writable";
            }
            return false;
        }

        const std::uint8_t* source_slices[4] = {
            rgba8_pixels.data(),
            nullptr,
            nullptr,
            nullptr,
        };
        int source_strides[4] = {
            static_cast<int>(job.width * 4u),
            0,
            0,
            0,
        };
        const int scaled_rows = sws_scale(
            sws_context.ctx,
            source_slices,
            source_strides,
            0,
            static_cast<int>(job.height),
            frame.frame->data,
            frame.frame->linesize);
        if (scaled_rows != static_cast<int>(job.height)) {
            if (out_error) {
                *out_error = "failed to convert export frame to encoder format";
            }
            return false;
        }

        frame.frame->pts = job.completed_frames;
        const int send_result = avcodec_send_frame(codec_context.ctx, frame.frame);
        if (send_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to send export frame: ") +
                             ffmpeg_utils::error_string(send_result);
            }
            return false;
        }

        if (!drain_encoder_packets(
                codec_context.ctx,
                format_context.ctx,
                stream,
                packet.packet,
                out_error)) {
            return false;
        }

        job.completed_frames += 1;
        return true;
    }

    bool encode_audio_until(
        std::int64_t target_sample_cursor,
        std::string* out_error)
    {
        if (!job.audible_audio_present) {
            return true;
        }
        if (!audio_codec_context.ctx || !audio_frame.frame || !audio_packet.packet ||
            !audio_swr_context.ctx || !audio_stream) {
            if (out_error) {
                *out_error = "audio export session is not initialized";
            }
            return false;
        }

        const int frame_size = audio_frame.frame->nb_samples > 0
            ? audio_frame.frame->nb_samples
            : (audio_codec_context.ctx->frame_size > 0
                ? audio_codec_context.ctx->frame_size
                : 1024);
        while (job.encoded_audio_samples < target_sample_cursor) {
            const std::int64_t remaining =
                target_sample_cursor - job.encoded_audio_samples;
            const bool final_audio_chunk =
                target_sample_cursor >= job.total_audio_samples;
            if (!final_audio_chunk &&
                audio_codec_context.ctx->frame_size > 0 &&
                remaining < frame_size) {
                break;
            }
            const int chunk_frames = static_cast<int>((std::min)(
                remaining,
                static_cast<std::int64_t>(frame_size)));
            if (chunk_frames <= 0) {
                break;
            }

            mixed_audio.assign(
                static_cast<std::size_t>(chunk_frames) * kAudioPreviewChannelCount,
                0.0f);
            if (!mix_timeline_audio(
                    audio_source_cache,
                    audio_mix_items,
                    job.encoded_audio_samples,
                    static_cast<std::uint32_t>(chunk_frames),
                    mixed_audio.data())) {
                if (out_error) {
                    *out_error = "failed to mix export audio samples";
                }
                return false;
            }

            audio_frame.frame->nb_samples = chunk_frames;
            if (av_frame_make_writable(audio_frame.frame) < 0) {
                if (out_error) {
                    *out_error = "failed to make export audio frame writable";
                }
                return false;
            }

            const std::uint8_t* input_planes[1] = {
                reinterpret_cast<const std::uint8_t*>(mixed_audio.data()),
            };
            const int converted = swr_convert(
                audio_swr_context.ctx,
                audio_frame.frame->data,
                chunk_frames,
                input_planes,
                chunk_frames);
            if (converted != chunk_frames) {
                if (out_error) {
                    *out_error = "failed to convert mixed audio into encoder format";
                }
                return false;
            }

            audio_frame.frame->pts = job.encoded_audio_samples;
            const int send_result =
                avcodec_send_frame(audio_codec_context.ctx, audio_frame.frame);
            if (send_result < 0) {
                if (out_error) {
                    *out_error = std::string("failed to send export audio frame: ") +
                        ffmpeg_utils::error_string(send_result);
                }
                return false;
            }
            if (!drain_encoder_packets(
                    audio_codec_context.ctx,
                    format_context.ctx,
                    audio_stream,
                    audio_packet.packet,
                    out_error)) {
                return false;
            }
            job.encoded_audio_samples += chunk_frames;
        }
        return true;
    }

    bool flush_encoders(std::string* out_error)
    {
        if (!codec_context.ctx || !format_context.ctx || !stream || !packet.packet) {
            return false;
        }
        if (job.trailer_written) {
            return true;
        }

        if (job.audible_audio_present) {
            if (!encode_audio_until(job.total_audio_samples, out_error)) {
                return false;
            }
            const int audio_send_result =
                avcodec_send_frame(audio_codec_context.ctx, nullptr);
            if (audio_send_result < 0 && audio_send_result != AVERROR_EOF) {
                if (out_error) {
                    *out_error = std::string("failed to flush export audio encoder: ") +
                        ffmpeg_utils::error_string(audio_send_result);
                }
                return false;
            }
            if (!drain_encoder_packets(
                    audio_codec_context.ctx,
                    format_context.ctx,
                    audio_stream,
                    audio_packet.packet,
                    out_error)) {
                return false;
            }
        }

        const int send_result = avcodec_send_frame(codec_context.ctx, nullptr);
        if (send_result < 0 && send_result != AVERROR_EOF) {
            if (out_error) {
                *out_error = std::string("failed to flush export encoder: ") +
                             ffmpeg_utils::error_string(send_result);
            }
            return false;
        }
        if (!drain_encoder_packets(
                codec_context.ctx,
                format_context.ctx,
                stream,
                packet.packet,
                out_error)) {
            return false;
        }

        const int trailer_result = av_write_trailer(format_context.ctx);
        if (trailer_result < 0) {
            if (out_error) {
                *out_error = std::string("failed to finalize export file: ") +
                             ffmpeg_utils::error_string(trailer_result);
            }
            return false;
        }
        job.trailer_written = true;
        return true;
    }

    bool render_current_frame(
        const RendererProjectSession& project_session,
        std::string* out_error)
    {
        const RasterLayerRuntimeLookup lookup =
            project_session.rasterLayerRuntimes().lookup();

        CompositionRenderRequest request;
        request.document = &project_session.document();
        request.composition_id = job.composition_id;
        request.frame = FrameTime(job.completed_frames);
        request.runtime_lookup = &lookup;
        request.quality_tier = 0u;
        request.cache_tier = FrameCacheTier::CompositionExport;
        request.include_onion_skin = false;

        frame_cache.beginFrameTick();
        if (!composition_renderer.renderWithCache(&frame_cache, request)) {
            if (out_error) {
                *out_error = "failed to render export composition frame";
            }
            return false;
        }

        const Framebuffer* composition_output = composition_renderer.currentOutput();
        if (!composition_output) {
            if (out_error) {
                *out_error = "export composition output was not available";
            }
            return false;
        }

        if (!presentation.presentComposition(*composition_output, nullptr)) {
            if (out_error) {
                *out_error = "failed to flatten export frame background";
            }
            return false;
        }

        if (!presentation.readPixelsSync(
                rgba8_pixels.data(),
                static_cast<int>(job.width * 4u))) {
            if (out_error) {
                *out_error = "failed to read export frame pixels";
            }
            return false;
        }
        return true;
    }

    bool step(
        const RendererProjectSession& project_session,
        std::string* out_error)
    {
        if (!job.active) {
            return true;
        }
        if (job.completed_frames >= static_cast<std::int64_t>(job.duration_frames)) {
            if (!flush_encoders(out_error)) {
                return false;
            }
            job.active = false;
            job.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED);
            job.error_text.clear();
            reset_runtime_resources();
            return true;
        }

        if (!render_current_frame(project_session, out_error)) {
            return false;
        }
        if (!encode_current_frame(out_error)) {
            return false;
        }
        if (!encode_audio_until(
                composition_frame_to_audio_sample(
                    job.fps_num,
                    job.fps_den,
                    job.completed_frames),
                out_error)) {
            return false;
        }

        if (job.completed_frames >= static_cast<std::int64_t>(job.duration_frames)) {
            if (!flush_encoders(out_error)) {
                return false;
            }
            job.active = false;
            job.state = static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_STATE_COMPLETED);
            job.error_text.clear();
            reset_runtime_resources();
        }
        return true;
    }
};

MediaExportSession::MediaExportSession()
    : m_impl(std::make_unique<Impl>())
{
}

MediaExportSession::~MediaExportSession()
{
    cancelActiveExport();
}

MediaExportSession::MediaExportSession(MediaExportSession&&) noexcept = default;

MediaExportSession& MediaExportSession::operator=(MediaExportSession&&) noexcept = default;

bool MediaExportSession::getCapabilities(
    EngineMediaExportCapabilities* out_capabilities,
    EngineMediaExportCapability* out_entries,
    std::uint32_t entry_capacity,
    const media::HardwareCapabilities* hardware_caps) const
{
    if (!out_capabilities) {
        return false;
    }

    const std::vector<CapabilitySnapshot> snapshots =
        cached_capability_snapshots(hardware_caps);
    *out_capabilities = engine_media_export_capabilities_defaults_v1();
    out_capabilities->capability_count =
        static_cast<std::uint32_t>(snapshots.size());

    if (!out_entries) {
        return entry_capacity == 0u;
    }
    if (entry_capacity < out_capabilities->capability_count) {
        return false;
    }

    for (std::uint32_t index = 0u; index < out_capabilities->capability_count; ++index) {
        const CapabilitySnapshot& snapshot = snapshots[index];
        EngineMediaExportCapability capability =
            engine_media_export_capability_defaults_v1();
        capability.container = snapshot.container;
        capability.codec = snapshot.codec;
        capability.has_hardware_encoder =
            snapshot.hardware_id.empty() ? 0u : 1u;
        capability.has_software_encoder =
            snapshot.software_id.empty() ? 0u : 1u;
        capability.supports_audio =
            snapshot.audio_id.empty() ? 0u : 1u;

        copy_export_text(capability.hardware_encoder_id, snapshot.hardware_id);
        copy_export_text(capability.hardware_encoder_name, snapshot.hardware_name);
        copy_export_text(capability.software_encoder_id, snapshot.software_id);
        copy_export_text(capability.software_encoder_name, snapshot.software_name);
        copy_export_text(capability.audio_encoder_id, snapshot.audio_id);
        copy_export_text(capability.audio_encoder_name, snapshot.audio_name);

        out_entries[index] = capability;
    }
    return true;
}

bool MediaExportSession::start(
    const RendererProjectSession& project_session,
    const EngineMediaExportRequest& request,
    std::string* out_error)
{
    if (!m_impl) {
        if (out_error) {
            *out_error = "media export session is unavailable";
        }
        return false;
    }
    return m_impl->begin_job(project_session, request, out_error);
}

bool MediaExportSession::poll(
    const RendererProjectSession& project_session,
    EngineMediaExportProgress* out_progress)
{
    if (!m_impl || !out_progress) {
        return false;
    }

    if (m_impl->job.active) {
        std::string error_text;
        if (!m_impl->step(project_session, &error_text)) {
            m_impl->fail_job(error_text);
        }
    }
    m_impl->fill_progress(out_progress);
    return true;
}

bool MediaExportSession::isActive() const
{
    return m_impl && m_impl->job.active;
}

void MediaExportSession::cancelActiveExport()
{
    if (m_impl) {
        m_impl->cancel_active_job();
    }
}

} // namespace AnimationAPP
