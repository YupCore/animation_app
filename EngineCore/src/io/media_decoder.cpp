#include "io/media_decoder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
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

#include "platform/log.h"

namespace AnimationAPP {

namespace {

// --- ffmpeg RAII wrappers ---------------------------------------------------

struct FfmpegFormatContext {
    AVFormatContext* ctx = nullptr;
    FfmpegFormatContext() = default;
    explicit FfmpegFormatContext(AVFormatContext* c) : ctx(c) {}
    FfmpegFormatContext(const FfmpegFormatContext&) = delete;
    FfmpegFormatContext& operator=(const FfmpegFormatContext&) = delete;
    ~FfmpegFormatContext() {
        if (ctx) {
            avformat_close_input(&ctx);
        }
    }
};

// Owns the AVIO buffer + context for a custom-IO probe. avformat_close_input
// does NOT free the avio buffer when AVFMT_FLAG_CUSTOM_IO is set (per
// avformat_close_input's own logic in demux.c, which nulls pb before calling
// ff_format_io_close). This wrapper mirrors the FFmpeg avio_read_callback.c
// sample: free the current buffer pointer (in case the demuxer reallocated
// it), then free the AVIOContext itself.
struct FfmpegCustomIO {
    AVIOContext* ctx = nullptr;
    ~FfmpegCustomIO() {
        if (ctx) {
            // avio_context_free does not free ctx->buffer; we must.
            av_freep(&ctx->buffer);
            avio_context_free(&ctx);
        }
    }
};

struct FfmpegCodecContext {
    AVCodecContext* ctx = nullptr;
    FfmpegCodecContext() = default;
    explicit FfmpegCodecContext(AVCodecContext* c) : ctx(c) {}
    FfmpegCodecContext(const FfmpegCodecContext&) = delete;
    FfmpegCodecContext& operator=(const FfmpegCodecContext&) = delete;
    ~FfmpegCodecContext() {
        if (ctx) {
            avcodec_free_context(&ctx);
        }
    }
};

struct FfmpegFrame {
    AVFrame* frame = nullptr;
    FfmpegFrame() = default;
    explicit FfmpegFrame(AVFrame* f) : frame(f) {}
    FfmpegFrame(const FfmpegFrame&) = delete;
    FfmpegFrame& operator=(const FfmpegFrame&) = delete;
    ~FfmpegFrame() {
        if (frame) {
            av_frame_free(&frame);
        }
    }
};

struct FfmpegPacket {
    AVPacket* packet = nullptr;
    FfmpegPacket() = default;
    explicit FfmpegPacket(AVPacket* p) : packet(p) {}
    FfmpegPacket(const FfmpegPacket&) = delete;
    FfmpegPacket& operator=(const FfmpegPacket&) = delete;
    ~FfmpegPacket() {
        if (packet) {
            av_packet_free(&packet);
        }
    }
};

struct FfmpegSwsContext {
    SwsContext* ctx = nullptr;
    FfmpegSwsContext() = default;
    explicit FfmpegSwsContext(SwsContext* c) : ctx(c) {}
    FfmpegSwsContext(const FfmpegSwsContext&) = delete;
    FfmpegSwsContext& operator=(const FfmpegSwsContext&) = delete;
    ~FfmpegSwsContext() {
        if (ctx) {
            sws_freeContext(ctx);
        }
    }
};

struct AvOwnedBuffer {
    std::uint8_t* data = nullptr;
    AvOwnedBuffer() = default;
    AvOwnedBuffer(const AvOwnedBuffer&) = delete;
    AvOwnedBuffer& operator=(const AvOwnedBuffer&) = delete;
    ~AvOwnedBuffer() {
        if (data) {
            av_freep(&data);
        }
    }
};

// --- one-time ffmpeg init ---------------------------------------------------

void init_ffmpeg_once() {
    static std::once_flag flag;
    std::call_once(flag, []() {
        av_log_set_level(AV_LOG_ERROR);
    });
}

std::string ffmpeg_error_string(int error_code) {
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
    if (av_strerror(error_code, buffer, sizeof(buffer)) < 0) {
        return std::to_string(error_code);
    }
    return buffer;
}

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

// --- memory input IO callbacks ---------------------------------------------

struct MemoryInput {
    const std::uint8_t* bytes = nullptr;
    std::size_t size = 0u;
    std::size_t offset = 0u;
};

int memory_read_packet(void* opaque, std::uint8_t* buf, int buf_size) {
    if (!opaque || !buf || buf_size <= 0) {
        return AVERROR(EINVAL);
    }
    auto* in = static_cast<MemoryInput*>(opaque);
    if (in->offset >= in->size) {
        return AVERROR_EOF;
    }
    const std::size_t remaining = in->size - in->offset;
    const std::size_t to_read = std::min<std::size_t>(
        remaining, static_cast<std::size_t>(buf_size));
    std::memcpy(buf, in->bytes + in->offset, to_read);
    in->offset += to_read;
    return static_cast<int>(to_read);
}

int64_t memory_seek(void* opaque, int64_t offset, int whence) {
    if (!opaque) {
        return -1;
    }
    auto* in = static_cast<MemoryInput*>(opaque);
    if (whence == AVSEEK_SIZE) {
        return static_cast<int64_t>(in->size);
    }
    std::size_t new_offset = in->offset;
    if (whence == SEEK_SET) {
        if (offset < 0 || static_cast<std::size_t>(offset) > in->size) {
            return -1;
        }
        new_offset = static_cast<std::size_t>(offset);
    } else if (whence == SEEK_CUR) {
        const int64_t current = static_cast<int64_t>(in->offset);
        if (offset < 0 && -offset > current) {
            return -1;
        }
        const int64_t target = current + offset;
        if (target < 0 || static_cast<std::size_t>(target) > in->size) {
            return -1;
        }
        new_offset = static_cast<std::size_t>(target);
    } else if (whence == SEEK_END) {
        if (offset > 0) {
            return -1;
        }
        const std::size_t back = static_cast<std::size_t>(-offset);
        if (back > in->size) {
            return -1;
        }
        new_offset = in->size - back;
    } else {
        return -1;
    }
    in->offset = new_offset;
    return static_cast<int64_t>(new_offset);
}

// --- decode one frame to RGBA8 ---------------------------------------------

struct DecodedImage {
    ImageRgba8 image;
};

// Returns false on any decode failure or non-image stream.
bool decode_first_frame_to_rgba8(
    FfmpegFormatContext& fmt,
    DecodedImage* out_decoded) {
    if (!out_decoded) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - null output");
        return false;
    }
    const int stream_info_ret = avformat_find_stream_info(fmt.ctx, nullptr);
    if (stream_info_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - stream info failed: %s",
            ffmpeg_error_string(stream_info_ret).c_str());
        return false;
    }

    const int stream_index = av_find_best_stream(
        fmt.ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (stream_index < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - no video/image stream: %s",
            ffmpeg_error_string(stream_index).c_str());
        return false;
    }
    AVStream* stream = fmt.ctx->streams[stream_index];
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
            ffmpeg_error_string(params_ret).c_str());
        return false;
    }
    codec.ctx->pkt_timebase = stream->time_base;
    const int open_ret = avcodec_open2(codec.ctx, decoder, nullptr);
    if (open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::decode_first_frame_to_rgba8 - codec open failed codec=%s error=%s",
            decoder->name ? decoder->name : "<unknown>",
            ffmpeg_error_string(open_ret).c_str());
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

    while (av_read_frame(fmt.ctx, packet.packet) >= 0) {
        if (packet.packet->stream_index == stream_index) {
            const int send_ret = avcodec_send_packet(codec.ctx, packet.packet);
            av_packet_unref(packet.packet);
            if (send_ret < 0) {
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - send packet failed: %s",
                    ffmpeg_error_string(send_ret).c_str());
                return false;
            }
            const int recv_ret = avcodec_receive_frame(codec.ctx, frame.frame);
            if (recv_ret == AVERROR(EAGAIN)) {
                continue;
            }
            if (recv_ret == AVERROR_EOF) {
                break;
            }
            if (recv_ret < 0) {
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - receive frame failed: %s",
                    ffmpeg_error_string(recv_ret).c_str());
                return false;
            }
            const int src_w = frame.frame->width;
            const int src_h = frame.frame->height;
            if (src_w <= 0 || src_h <= 0) {
                av_frame_unref(frame.frame);
                ENGINE_LOG_ERROR(
                    "MediaDecoder::decode_first_frame_to_rgba8 - invalid frame size %dx%d",
                    src_w,
                    src_h);
                return false;
            }
            const AVPixelFormat src_pix_fmt =
                static_cast<AVPixelFormat>(frame.frame->format);
            sws.ctx = sws_getContext(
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
                return false;
            }
            const std::size_t width_size = static_cast<std::size_t>(src_w);
            const std::size_t height_size = static_cast<std::size_t>(src_h);
            if (width_size > (std::numeric_limits<std::size_t>::max() / 4u)) {
                av_frame_unref(frame.frame);
                return false;
            }
            const std::size_t row_bytes = width_size * 4u;
            if (height_size > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
                av_frame_unref(frame.frame);
                return false;
            }
            result.width = src_w;
            result.height = src_h;
            result.pixels.assign(row_bytes * height_size, 0u);
            std::uint8_t* dst_slices[4] = {
                result.pixels.data(), nullptr, nullptr, nullptr};
            int dst_strides[4] = {
                static_cast<int>(row_bytes), 0, 0, 0};
            const int scale_h = sws_scale(
                sws.ctx,
                const_cast<const std::uint8_t**>(frame.frame->data),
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
                return false;
            }
            out_decoded->image = std::move(result);
            decoded = true;
            // Drain remaining packets/frames so the decoder is left in a
            // clean state for avcodec_free_context.
            while (avcodec_receive_frame(codec.ctx, frame.frame) == 0) {
                av_frame_unref(frame.frame);
            }
            break;
        } else {
            av_packet_unref(packet.packet);
        }
    }

    if (!decoded) {
        ENGINE_LOG_ERROR("MediaDecoder::decode_first_frame_to_rgba8 - no decodable frame");
    }
    return decoded;
}

// --- format hint table ------------------------------------------------------

struct FormatMapping {
    const char* hint;
    AVCodecID codec_id;
    AVPixelFormat encoder_pix_fmt;  // what the encoder wants to receive
};

// The encoder's preferred pixel format. ffmpeg's image encoders each expect a
// specific pix_fmt; the libavcodec docs list the supported formats in each
// encoder's priv data class. RGBA8 is a common input for the PNG and WebP
// encoders; the JPEG encoder wants YUVJ; BMP / Targa want BGRA. Anything we
// don't get as RGBA from the caller's ImageRgba8 is converted via sws_scale.
const FormatMapping* find_format_mapping(const char* hint) {
    static const FormatMapping mappings[] = {
        {"png",   AV_CODEC_ID_PNG,   AV_PIX_FMT_RGBA},
        {"jpg",   AV_CODEC_ID_MJPEG, AV_PIX_FMT_YUVJ444P},
        {"jpeg",  AV_CODEC_ID_MJPEG, AV_PIX_FMT_YUVJ444P},
        {"bmp",   AV_CODEC_ID_BMP,   AV_PIX_FMT_BGRA},
        {"tga",   AV_CODEC_ID_TARGA, AV_PIX_FMT_BGRA},
        {"targa", AV_CODEC_ID_TARGA, AV_PIX_FMT_BGRA},
        {"webp",  AV_CODEC_ID_WEBP,  AV_PIX_FMT_RGBA},
        {"ppm",   AV_CODEC_ID_PPM,   AV_PIX_FMT_RGB24},
        {"pgm",   AV_CODEC_ID_PGM,   AV_PIX_FMT_GRAY8},
        {"pbm",   AV_CODEC_ID_PBM,   AV_PIX_FMT_MONOBLACK},
        {"tif",   AV_CODEC_ID_TIFF,  AV_PIX_FMT_RGBA},
        {"tiff",  AV_CODEC_ID_TIFF,  AV_PIX_FMT_RGBA},
    };
    if (!hint) {
        return nullptr;
    }
    for (const FormatMapping& m : mappings) {
        if (std::strcmp(m.hint, hint) == 0) {
            return &m;
        }
    }
    return nullptr;
}

// --- write helpers ----------------------------------------------------------

// Append a packet's data to the output buffer. Returns false on a negative
// packet size.
bool append_packet_data(
    std::vector<std::uint8_t>* out_bytes,
    const AVPacket* pkt) {
    if (!out_bytes || !pkt || pkt->size < 0) {
        return false;
    }
    const std::size_t current = out_bytes->size();
    const std::size_t add = static_cast<std::size_t>(pkt->size);
    if (add > (std::numeric_limits<std::size_t>::max() - current)) {
        return false;
    }
    out_bytes->resize(current + add);
    if (add > 0 && pkt->data) {
        std::memcpy(out_bytes->data() + current, pkt->data, add);
    }
    return true;
}

bool encode_single_frame(
    const ImageRgba8& image,
    const FormatMapping& mapping,
    std::vector<std::uint8_t>* out_bytes) {
    out_bytes->clear();

    const AVCodec* encoder = avcodec_find_encoder(mapping.codec_id);
    if (!encoder) {
        return false;
    }
    FfmpegCodecContext enc(avcodec_alloc_context3(encoder));
    if (!enc.ctx) {
        return false;
    }
    enc.ctx->width = image.width;
    enc.ctx->height = image.height;
    enc.ctx->pix_fmt = mapping.encoder_pix_fmt;
    enc.ctx->time_base = AVRational{1, 1};
    enc.ctx->framerate = AVRational{1, 1};
    enc.ctx->color_range = AVCOL_RANGE_JPEG;
    // Some image encoders want a non-zero global_quality / qscale; AV_CODEC_FLAG_QSCALE
    // is the universal way to enable that for encoders that support it.
    enc.ctx->flags |= AV_CODEC_FLAG_QSCALE;

    // Format-specific tuning. ffmpeg silently ignores options the encoder
    // doesn't understand, so these are best-effort.
    if (mapping.codec_id == AV_CODEC_ID_PNG) {
        // Match the prior libpng writer: highest compression level. The PNG
        // encoder does not expose per-filter selection through the public API.
        av_opt_set_int(enc.ctx->priv_data, "compression_level", 9, 0);
    } else if (mapping.codec_id == AV_CODEC_ID_MJPEG) {
        av_opt_set_int(enc.ctx->priv_data, "quality", 90, 0);
    } else if (mapping.codec_id == AV_CODEC_ID_WEBP) {
        av_opt_set_int(enc.ctx->priv_data, "lossless", 1, 0);
    }

    if (avcodec_open2(enc.ctx, encoder, nullptr) < 0) {
        return false;
    }

    // Build the source frame in the encoder's preferred format. We always
    // route through sws_scale so the conversion is centralized.
    FfmpegFrame src_frame(av_frame_alloc());
    FfmpegSwsContext sws;
    if (!src_frame.frame) {
        return false;
    }
    src_frame.frame->format = mapping.encoder_pix_fmt;
    src_frame.frame->width = image.width;
    src_frame.frame->height = image.height;
    src_frame.frame->pts = 0;
    const int alloc_ret = av_image_alloc(
        src_frame.frame->data, src_frame.frame->linesize,
        image.width, image.height, mapping.encoder_pix_fmt, 1);
    if (alloc_ret < 0) {
        return false;
    }
    // av_image_alloc gives us plane pointers plus one contiguous allocation
    // rooted at the first plane pointer.
    AvOwnedBuffer src_frame_buffer;
    src_frame_buffer.data = src_frame.frame->data[0];

    const std::size_t width_size = static_cast<std::size_t>(image.width);
    const std::size_t height_size = static_cast<std::size_t>(image.height);
    const std::size_t src_row_bytes = width_size * 4u;
    const std::size_t src_total = src_row_bytes * height_size;

    if (mapping.encoder_pix_fmt == AV_PIX_FMT_RGBA) {
        // No conversion needed: copy the caller's buffer straight into the
        // source frame's plane.
        if (image.pixels.size() < src_total) {
            return false;
        }
        std::memcpy(
            src_frame.frame->data[0], image.pixels.data(), src_total);
    } else {
        sws.ctx = sws_getContext(
            image.width, image.height, AV_PIX_FMT_RGBA,
            image.width, image.height, mapping.encoder_pix_fmt,
            SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!sws.ctx) {
            return false;
        }
        const std::uint8_t* src_slices[4] = {
            image.pixels.data(), nullptr, nullptr, nullptr};
        int src_strides[4] = {
            static_cast<int>(src_row_bytes), 0, 0, 0};
        const int scale_h = sws_scale(
            sws.ctx,
            src_slices,
            src_strides,
            0,
            image.height,
            src_frame.frame->data,
            src_frame.frame->linesize);
        if (scale_h != image.height) {
            return false;
        }
    }

    FfmpegPacket pkt(av_packet_alloc());
    if (!pkt.packet) {
        return false;
    }

    int send_ret = avcodec_send_frame(enc.ctx, src_frame.frame);
    if (send_ret < 0) {
        return false;
    }

    bool got_any = false;
    while (true) {
        const int recv_ret = avcodec_receive_packet(enc.ctx, pkt.packet);
        if (recv_ret == AVERROR(EAGAIN) || recv_ret == AVERROR_EOF) {
            break;
        }
        if (recv_ret < 0) {
            return false;
        }
        if (!append_packet_data(out_bytes, pkt.packet)) {
            av_packet_unref(pkt.packet);
            return false;
        }
        av_packet_unref(pkt.packet);
        got_any = true;
    }
    if (!got_any) {
        return false;
    }

    // Drain the encoder. Image encoders typically don't buffer, but feeding
    // a NULL frame is the documented way to flush.
    send_ret = avcodec_send_frame(enc.ctx, nullptr);
    if (send_ret < 0 && send_ret != AVERROR_EOF) {
        return false;
    }
    while (true) {
        const int recv_ret = avcodec_receive_packet(enc.ctx, pkt.packet);
        if (recv_ret == AVERROR(EAGAIN) || recv_ret == AVERROR_EOF) {
            break;
        }
        if (recv_ret < 0) {
            return false;
        }
        if (!append_packet_data(out_bytes, pkt.packet)) {
            av_packet_unref(pkt.packet);
            return false;
        }
        av_packet_unref(pkt.packet);
    }
    return true;
}

} // namespace

// --- public read API --------------------------------------------------------

bool read_image_rgba8(const char* path, ImageRgba8* out_image) {
    if (!path || !*path || !out_image) {
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(path) - invalid arguments");
        return false;
    }
    init_ffmpeg_once();
    *out_image = ImageRgba8{};
    FfmpegFormatContext fmt;
    const int open_ret = avformat_open_input(&fmt.ctx, path, nullptr, nullptr);
    if (open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(path) - open failed path=%s error=%s",
            path,
            ffmpeg_error_string(open_ret).c_str());
        return false;
    }
    DecodedImage decoded;
    if (!decode_first_frame_to_rgba8(fmt, &decoded)) {
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(path) - decode failed path=%s", path);
        return false;
    }
    *out_image = std::move(decoded.image);
    ENGINE_LOG(
        "MediaDecoder::read_image_rgba8(path) - decoded path=%s size=%dx%d bytes=%zu",
        path,
        out_image->width,
        out_image->height,
        out_image->pixels.size());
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
    init_ffmpeg_once();
    *out_image = ImageRgba8{};

    MemoryInput input{bytes, size, 0u};

    // ffmpeg's avio_alloc_context buffer must be at least 1 byte; the docs
    // warn about reads past the end otherwise. 4 KiB is the common minimum.
    constexpr int kBufferSize = 4096;
    std::uint8_t* io_buffer = static_cast<std::uint8_t*>(av_malloc(kBufferSize));
    if (!io_buffer) {
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(memory) - avio buffer allocation failed size=%zu", size);
        return false;
    }
    FfmpegCustomIO custom_io;
    custom_io.ctx = avio_alloc_context(
        io_buffer, kBufferSize, 0, &input, &memory_read_packet, nullptr,
        &memory_seek);
    if (!custom_io.ctx) {
        // custom_io.ctx is null; the destructor will be a no-op. Free the
        // orphan buffer directly since avio_alloc_context did not take
        // ownership.
        av_free(io_buffer);
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(memory) - avio context allocation failed size=%zu", size);
        return false;
    }

    FfmpegFormatContext fmt;
    fmt.ctx = avformat_alloc_context();
    if (!fmt.ctx) {
        // FfmpegFormatContext destructor is a no-op; FfmpegCustomIO
        // destructor still owns the avio + buffer.
        ENGINE_LOG_ERROR("MediaDecoder::read_image_rgba8(memory) - format context allocation failed size=%zu", size);
        return false;
    }
    fmt.ctx->pb = custom_io.ctx;
    // avformat_open_input sets AVFMT_FLAG_CUSTOM_IO when pb is set; we set
    // it explicitly so cleanup code does not depend on that side effect.
    fmt.ctx->flags |= AVFMT_FLAG_CUSTOM_IO;

    const char* probe_name =
        (source_name_hint && *source_name_hint) ? source_name_hint : "<memory>";
    const int open_ret = avformat_open_input(
        &fmt.ctx,
        probe_name,
        nullptr,
        nullptr);
    if (open_ret < 0) {
        // avformat_open_input sets *ps to NULL on failure and frees the
        // format context, but does NOT free the user-supplied avio
        // because AVFMT_FLAG_CUSTOM_IO is set. FfmpegCustomIO destructor
        // still owns the avio + buffer.
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(memory) - open failed source=%s size=%zu error=%s",
            probe_name,
            size,
            ffmpeg_error_string(open_ret).c_str());
        return false;
    }
    // On success, avformat_close_input (called by ~FfmpegFormatContext)
    // frees the format context but NOT the avio buffer because
    // AVFMT_FLAG_CUSTOM_IO is set. FfmpegCustomIO destructor still owns
    // the avio + buffer.
    DecodedImage decoded;
    if (!decode_first_frame_to_rgba8(fmt, &decoded)) {
        ENGINE_LOG_ERROR(
            "MediaDecoder::read_image_rgba8(memory) - decode failed source=%s size=%zu",
            probe_name,
            size);
        return false;
    }
    *out_image = std::move(decoded.image);
    ENGINE_LOG(
        "MediaDecoder::read_image_rgba8(memory) - decoded source=%s size=%zu image=%dx%d bytes=%zu",
        probe_name,
        size,
        out_image->width,
        out_image->height,
        out_image->pixels.size());
    return true;
}

// --- public write API -------------------------------------------------------

bool write_image_rgba8(
    std::vector<std::uint8_t>* out_bytes,
    const ImageRgba8& image,
    const char* format_hint) {
    if (!out_bytes || !image_layout_is_valid(image)) {
        return false;
    }
    const FormatMapping* mapping = find_format_mapping(format_hint);
    if (!mapping) {
        return false;
    }
    init_ffmpeg_once();
    return encode_single_frame(image, *mapping, out_bytes);
}

bool write_image_rgba8(
    const char* path,
    const ImageRgba8& image,
    const char* format_hint) {
    if (!path || !*path) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!write_image_rgba8(&bytes, image, format_hint)) {
        return false;
    }
    FILE* fp = std::fopen(path, "wb");
    if (!fp) {
        return false;
    }
    const bool ok =
        std::fwrite(bytes.data(), 1u, bytes.size(), fp) == bytes.size();
    std::fclose(fp);
    return ok;
}

} // namespace AnimationAPP
