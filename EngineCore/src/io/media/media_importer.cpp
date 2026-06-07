#include "io/media/media_decoder.h"
#include "io/media/ffmpeg_memory_format.h"
#include "io/media/ffmpeg_utils.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libavutil/error.h>
#include <libswscale/swscale.h>
}

#include "common/log.h"
#include "rendering/render_debug.h"

namespace AnimationAPP {

namespace {

using FfmpegFormatContext = ffmpeg_utils::FfmpegInputFormatContext;
using FfmpegCodecContext = ffmpeg_utils::FfmpegCodecContext;
using FfmpegFrame = ffmpeg_utils::FfmpegFrame;
using FfmpegPacket = ffmpeg_utils::FfmpegPacket;
using FfmpegSwsContext = ffmpeg_utils::FfmpegSwsContext;
using AvOwnedBuffer = ffmpeg_utils::FfmpegAvOwnedBuffer;

// --- shared image layout check ---------------------------------------------

bool image_layout_is_valid(const ImageRgba8& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    if (width > (std::numeric_limits<std::size_t>::max() / 4u)) {
        return false;
    }
    const std::size_t row_bytes = width * 4u;
    if (height > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
        return false;
    }
    return image.pixels.size() == row_bytes * height;
}

// --- decode one frame to RGBA8 ---------------------------------------------

struct DecodedImage {
    ImageRgba8 image;
};

enum class DecodeStepResult {
    NeedMoreInput,
    DecodedFrame,
    EndOfStream,
    Error,
};

// Returns false on any decode failure or non-image stream.
bool decode_first_frame_to_rgba8(
    AVFormatContext* fmt,
    DecodedImage* out_decoded) {
    if (!fmt || !out_decoded) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - null output");
        return false;
    }
    const int stream_info_ret = avformat_find_stream_info(fmt, nullptr);
    if (stream_info_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - stream info failed: %s",
            ffmpeg_utils::error_string(stream_info_ret).c_str());
        return false;
    }

    const int stream_index = av_find_best_stream(
        fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - no video/image stream: %s",
            ffmpeg_utils::error_string(stream_index).c_str());
        return false;
    }
    AVStream* stream = fmt->streams[stream_index];
    if (!stream || !stream->codecpar) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - invalid stream metadata index=%d",
            stream_index);
        return false;
    }
    if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - best stream is not video/image index=%d type=%d",
            stream_index,
            static_cast<int>(stream->codecpar->codec_type));
        return false;
    }

    const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!decoder) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - decoder not found codec_id=%d",
            static_cast<int>(stream->codecpar->codec_id));
        return false;
    }

    FfmpegCodecContext codec(avcodec_alloc_context3(decoder));
    if (!codec.ctx) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - codec allocation failed");
        return false;
    }
    const int params_ret = avcodec_parameters_to_context(codec.ctx, stream->codecpar);
    if (params_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - codec params failed: %s",
            ffmpeg_utils::error_string(params_ret).c_str());
        return false;
    }
    codec.ctx->pkt_timebase = stream->time_base;
    const int open_ret = avcodec_open2(codec.ctx, decoder, nullptr);
    if (open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - codec open failed codec=%s error=%s",
            decoder->name ? decoder->name : "<unknown>",
            ffmpeg_utils::error_string(open_ret).c_str());
        return false;
    }

    FfmpegPacket packet(av_packet_alloc());
    FfmpegFrame frame(av_frame_alloc());
    if (!packet.packet || !frame.frame) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - packet/frame allocation failed");
        return false;
    }

    FfmpegSwsContext sws;
    ImageRgba8 result;
    bool decoded = false;

    const auto receive_decoded_frame = [&]() -> DecodeStepResult {
        while (true) {
            const int recv_ret = avcodec_receive_frame(codec.ctx, frame.frame);
            if (recv_ret == AVERROR(EAGAIN)) {
                return DecodeStepResult::NeedMoreInput;
            }
            if (recv_ret == AVERROR_EOF) {
                return DecodeStepResult::EndOfStream;
            }
            if (recv_ret < 0) {
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - receive frame failed: %s",
                    ffmpeg_utils::error_string(recv_ret).c_str());
                return DecodeStepResult::Error;
            }
            const int src_w = frame.frame->width;
            const int src_h = frame.frame->height;
            if (src_w <= 0 || src_h <= 0) {
                av_frame_unref(frame.frame);
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - invalid frame size %dx%d",
                    src_w,
                    src_h);
                return DecodeStepResult::Error;
            }
            const AVPixelFormat src_pix_fmt =
                static_cast<AVPixelFormat>(frame.frame->format);
            sws.ctx = sws_getCachedContext(
                sws.ctx,
                src_w, src_h, src_pix_fmt,
                src_w, src_h, AV_PIX_FMT_RGBA,
                SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!sws.ctx) {
                av_frame_unref(frame.frame);
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - sws context failed size=%dx%d pix_fmt=%d",
                    src_w,
                    src_h,
                    static_cast<int>(src_pix_fmt));
                return DecodeStepResult::Error;
            }
            const std::size_t width_size = static_cast<std::size_t>(src_w);
            const std::size_t height_size = static_cast<std::size_t>(src_h);
            if (width_size > (std::numeric_limits<std::size_t>::max() / 4u)) {
                av_frame_unref(frame.frame);
                return DecodeStepResult::Error;
            }
            const std::size_t row_bytes = width_size * 4u;
            if (height_size > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
                av_frame_unref(frame.frame);
                return DecodeStepResult::Error;
            }
            result.width = src_w;
            result.height = src_h;
            result.pixels.assign(row_bytes * height_size, 0u);
            std::uint8_t* dst_slices[4] = {};
            int dst_strides[4] = {};
            const int alloc_ret = av_image_alloc(
                dst_slices,
                dst_strides,
                src_w,
                src_h,
                AV_PIX_FMT_RGBA,
                32);
            AvOwnedBuffer dst_buffer;
            if (alloc_ret >= 0) {
                dst_buffer.data = dst_slices[0];
            }
            if (alloc_ret < 0 || !dst_slices[0] ||
                dst_strides[0] < static_cast<int>(row_bytes)) {
                av_frame_unref(frame.frame);
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - rgba output allocation failed: %s",
                    ffmpeg_utils::error_string(alloc_ret).c_str());
                return DecodeStepResult::Error;
            }
            const std::uint8_t* src_slices[4] = {
                frame.frame->data[0],
                frame.frame->data[1],
                frame.frame->data[2],
                frame.frame->data[3],
            };
            const int scale_h = sws_scale(
                sws.ctx,
                src_slices,
                frame.frame->linesize,
                0,
                src_h,
                dst_slices,
                dst_strides);
            av_frame_unref(frame.frame);
            if (scale_h != src_h) {
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - sws scale height mismatch got=%d expected=%d",
                    scale_h,
                    src_h);
                return DecodeStepResult::Error;
            }
            for (int y = 0; y < src_h; ++y) {
                std::memcpy(
                    result.pixels.data() + (static_cast<std::size_t>(y) * row_bytes),
                    dst_slices[0] + (static_cast<std::size_t>(y) *
                                     static_cast<std::size_t>(dst_strides[0])),
                    row_bytes);
            }
            out_decoded->image = std::move(result);
            decoded = true;
            return DecodeStepResult::DecodedFrame;
        }
    };

    while (av_read_frame(fmt, packet.packet) >= 0) {
        if (packet.packet->stream_index == stream_index) {
            const int send_ret = avcodec_send_packet(codec.ctx, packet.packet);
            av_packet_unref(packet.packet);
            if (send_ret < 0) {
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - send packet failed: %s",
                    ffmpeg_utils::error_string(send_ret).c_str());
                return false;
            }
            const DecodeStepResult receive_result = receive_decoded_frame();
            if (receive_result == DecodeStepResult::DecodedFrame) {
                break;
            }
            if (receive_result == DecodeStepResult::EndOfStream) {
                break;
            }
            if (receive_result == DecodeStepResult::Error) {
                return false;
            }
        } else {
            av_packet_unref(packet.packet);
        }
    }

    if (!decoded) {
        const int drain_ret = avcodec_send_packet(codec.ctx, nullptr);
        if (drain_ret < 0 && drain_ret != AVERROR_EOF) {
            ENGINE_LOG_ERROR(
                "MediaDecoder::decode_first_frame_to_rgba8 - drain send failed: %s",
                ffmpeg_utils::error_string(drain_ret).c_str());
            return false;
        }
        const DecodeStepResult receive_result = receive_decoded_frame();
        if (receive_result == DecodeStepResult::DecodedFrame) {
            decoded = true;
        } else if (receive_result == DecodeStepResult::Error) {
            return false;
        }
    }

    if (!decoded) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - no decodable frame");
    }
    return decoded;
}

} // namespace

// --- public read API --------------------------------------------------------

bool read_image_rgba8(const char* path, ImageRgba8* out_image) {
    if (!path || !*path || !out_image) {
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(path) - invalid arguments");
        return false;
    }
    ffmpeg_utils::init_once();
    *out_image = ImageRgba8{};
    FfmpegFormatContext fmt;
    const int open_ret = avformat_open_input(&fmt.ctx, path, nullptr, nullptr);
    if (open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(path) - open failed path=%s error=%s",
            path,
            ffmpeg_utils::error_string(open_ret).c_str());
        return false;
    }
    DecodedImage decoded;
    if (!decode_first_frame_to_rgba8(fmt.ctx, &decoded)) {
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(path) - decode failed path=%s", path);
        return false;
    }
    *out_image = std::move(decoded.image);
    if (playback_trace_enabled()) {
        ENGINE_LOG(
            "MediaDecoder::read_image_rgba8(path) - decoded path=%s size=%dx%d bytes=%zu",
            path,
            out_image->width,
            out_image->height,
            out_image->pixels.size());
    }
    return true;
}

bool read_image_rgba8(
    const std::uint8_t* bytes,
    std::size_t size,
    ImageRgba8* out_image) {
    return read_image_rgba8(bytes, size, nullptr, out_image);
}

bool read_image_rgba8(
    const std::uint8_t* bytes,
    std::size_t size,
    const char* source_name_hint,
    ImageRgba8* out_image) {
    if (!bytes || size == 0u || !out_image) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(memory) - invalid arguments bytes=%p size=%zu out=%p",
            static_cast<const void*>(bytes),
            size,
            static_cast<void*>(out_image));
        return false;
    }
    ffmpeg_utils::init_once();
    *out_image = ImageRgba8{};

    FfmpegMemoryFormat fmt;
    std::string open_error;
    if (!fmt.open(bytes, size, source_name_hint, &open_error)) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(memory) - open failed source=%s size=%zu error=%s",
            fmt.sourceName().empty() ? "<memory>" : fmt.sourceName().c_str(),
            size,
            open_error.c_str());
        return false;
    }

    DecodedImage decoded;
    const std::string source_name = fmt.sourceName();
    if (!decode_first_frame_to_rgba8(fmt.context(), &decoded)) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(memory) - decode failed source=%s size=%zu",
            source_name.empty() ? "<memory>" : source_name.c_str(),
            size);
        return false;
    }
    *out_image = std::move(decoded.image);
    if (playback_trace_enabled()) {
        ENGINE_LOG(
            "MediaDecoder::read_image_rgba8(memory) - decoded source=%s size=%zu image=%dx%d bytes=%zu",
            source_name.empty() ? "<memory>" : source_name.c_str(),
            size,
            out_image->width,
            out_image->height,
            out_image->pixels.size());
    }
    return true;
}

} // namespace AnimationAPP
