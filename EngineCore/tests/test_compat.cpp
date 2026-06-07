#include "test_compat.h"

#include "io/media/ffmpeg_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

#include <gtc/packing.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

namespace AnimationAPP {
namespace {

using FfmpegCodecContext = ffmpeg_utils::FfmpegCodecContext;
using FfmpegFrame = ffmpeg_utils::FfmpegFrame;
using FfmpegPacket = ffmpeg_utils::FfmpegPacket;
using FfmpegSwsContext = ffmpeg_utils::FfmpegSwsContext;
using AvOwnedBuffer = ffmpeg_utils::FfmpegAvOwnedBuffer;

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

struct FormatMapping {
    const char* hint;
    AVCodecID codec_id;
    AVPixelFormat encoder_pix_fmt;
};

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
    for (const FormatMapping& mapping : mappings) {
        if (std::strcmp(mapping.hint, hint) == 0) {
            return &mapping;
        }
    }
    return nullptr;
}

bool append_packet_data(
    std::vector<std::uint8_t>* out_bytes,
    const AVPacket* packet) {
    if (!out_bytes || !packet || packet->size < 0) {
        return false;
    }
    const std::size_t current = out_bytes->size();
    const std::size_t add = static_cast<std::size_t>(packet->size);
    if (add > (std::numeric_limits<std::size_t>::max() - current)) {
        return false;
    }
    out_bytes->resize(current + add);
    if (add > 0 && packet->data) {
        std::memcpy(out_bytes->data() + current, packet->data, add);
    }
    return true;
}

bool encode_single_frame(
    const ImageRgba8& image,
    const FormatMapping& mapping,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    out_bytes->clear();

    const AVCodec* encoder = avcodec_find_encoder(mapping.codec_id);
    if (!encoder) {
        return false;
    }
    FfmpegCodecContext context(avcodec_alloc_context3(encoder));
    if (!context.ctx) {
        return false;
    }
    context.ctx->width = image.width;
    context.ctx->height = image.height;
    context.ctx->pix_fmt = mapping.encoder_pix_fmt;
    context.ctx->time_base = AVRational{1, 1};
    context.ctx->framerate = AVRational{1, 1};
    context.ctx->color_range = AVCOL_RANGE_JPEG;
    context.ctx->flags |= AV_CODEC_FLAG_QSCALE;

    if (mapping.codec_id == AV_CODEC_ID_PNG) {
        av_opt_set_int(context.ctx->priv_data, "compression_level", 9, 0);
    } else if (mapping.codec_id == AV_CODEC_ID_MJPEG) {
        av_opt_set_int(context.ctx->priv_data, "quality", 90, 0);
    } else if (mapping.codec_id == AV_CODEC_ID_WEBP) {
        av_opt_set_int(context.ctx->priv_data, "lossless", 1, 0);
    }

    if (avcodec_open2(context.ctx, encoder, nullptr) < 0) {
        return false;
    }

    FfmpegFrame source_frame(av_frame_alloc());
    FfmpegSwsContext sws;
    if (!source_frame.frame) {
        return false;
    }
    source_frame.frame->format = mapping.encoder_pix_fmt;
    source_frame.frame->width = image.width;
    source_frame.frame->height = image.height;
    source_frame.frame->pts = 0;
    const int alloc_result = av_image_alloc(
        source_frame.frame->data,
        source_frame.frame->linesize,
        image.width,
        image.height,
        mapping.encoder_pix_fmt,
        1);
    if (alloc_result < 0) {
        return false;
    }
    AvOwnedBuffer source_frame_buffer;
    source_frame_buffer.data = source_frame.frame->data[0];

    const std::size_t row_bytes = static_cast<std::size_t>(image.width) * 4u;
    const std::size_t total_bytes = row_bytes * static_cast<std::size_t>(image.height);
    if (mapping.encoder_pix_fmt == AV_PIX_FMT_RGBA) {
        if (image.pixels.size() < total_bytes) {
            return false;
        }
        std::memcpy(source_frame.frame->data[0], image.pixels.data(), total_bytes);
    } else {
        sws.ctx = sws_getContext(
            image.width,
            image.height,
            AV_PIX_FMT_RGBA,
            image.width,
            image.height,
            mapping.encoder_pix_fmt,
            SWS_BILINEAR,
            nullptr,
            nullptr,
            nullptr);
        if (!sws.ctx) {
            return false;
        }
        const std::uint8_t* src_slices[4] = {
            image.pixels.data(), nullptr, nullptr, nullptr};
        int src_strides[4] = {static_cast<int>(row_bytes), 0, 0, 0};
        const int scale_height = sws_scale(
            sws.ctx,
            src_slices,
            src_strides,
            0,
            image.height,
            source_frame.frame->data,
            source_frame.frame->linesize);
        if (scale_height != image.height) {
            return false;
        }
    }

    FfmpegPacket packet(av_packet_alloc());
    if (!packet.packet) {
        return false;
    }

    int send_result = avcodec_send_frame(context.ctx, source_frame.frame);
    if (send_result < 0) {
        return false;
    }
    bool got_any = false;
    while (true) {
        const int receive_result = avcodec_receive_packet(context.ctx, packet.packet);
        if (receive_result == AVERROR(EAGAIN) || receive_result == AVERROR_EOF) {
            break;
        }
        if (receive_result < 0) {
            return false;
        }
        if (!append_packet_data(out_bytes, packet.packet)) {
            av_packet_unref(packet.packet);
            return false;
        }
        av_packet_unref(packet.packet);
        got_any = true;
    }
    if (!got_any) {
        return false;
    }

    send_result = avcodec_send_frame(context.ctx, nullptr);
    if (send_result < 0 && send_result != AVERROR_EOF) {
        return false;
    }
    while (true) {
        const int receive_result = avcodec_receive_packet(context.ctx, packet.packet);
        if (receive_result == AVERROR(EAGAIN) || receive_result == AVERROR_EOF) {
            break;
        }
        if (receive_result < 0) {
            return false;
        }
        if (!append_packet_data(out_bytes, packet.packet)) {
            av_packet_unref(packet.packet);
            return false;
        }
        av_packet_unref(packet.packet);
    }
    return true;
}

std::vector<std::uint16_t> srgb_rgba8_to_linear_rgba16_gl_words(
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    if (!pixels || width <= 0 || height <= 0) {
        return {};
    }
    std::vector<std::uint16_t> output(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = pixels_top_to_bottom ? y : height - 1 - y;
        const int dst_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
            const std::size_t dst = static_cast<std::size_t>((dst_y * width + x) * 4);
            const float r =
                color_space::srgb_to_linear_channel(static_cast<float>(pixels[src + 0u]) / 255.0f);
            const float g =
                color_space::srgb_to_linear_channel(static_cast<float>(pixels[src + 1u]) / 255.0f);
            const float b =
                color_space::srgb_to_linear_channel(static_cast<float>(pixels[src + 2u]) / 255.0f);
            const float a = static_cast<float>(pixels[src + 3u]) / 255.0f;
            output[dst + 0u] = glm::packHalf1x16(r);
            output[dst + 1u] = glm::packHalf1x16(g);
            output[dst + 2u] = glm::packHalf1x16(b);
            output[dst + 3u] = glm::packHalf1x16(a);
        }
    }
    return output;
}

bool linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
    const std::vector<std::uint16_t>& pixels,
    int width,
    int height,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels || width <= 0 || height <= 0 ||
        pixels.size() !=
            static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height) * 4u) {
        return false;
    }
    out_pixels->assign(pixels.size(), 0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
            const std::size_t dst = static_cast<std::size_t>((y * width + x) * 4);
            (*out_pixels)[dst + 0u] =
                linear_float_to_srgb_byte_for_test(glm::unpackHalf1x16(pixels[src + 0u]));
            (*out_pixels)[dst + 1u] =
                linear_float_to_srgb_byte_for_test(glm::unpackHalf1x16(pixels[src + 1u]));
            (*out_pixels)[dst + 2u] =
                linear_float_to_srgb_byte_for_test(glm::unpackHalf1x16(pixels[src + 2u]));
            (*out_pixels)[dst + 3u] =
                unorm8_from_float_for_test(glm::unpackHalf1x16(pixels[src + 3u]));
        }
    }
    return true;
}

} // namespace

float srgb_byte_to_linear_float_for_test(std::uint8_t value) {
    return color_space::srgb_to_linear_channel(static_cast<float>(value) / 255.0f);
}

std::uint8_t unorm8_from_float_for_test(float value) {
    return static_cast<std::uint8_t>(
        std::clamp(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f), 0l, 255l));
}

std::uint8_t linear_float_to_srgb_byte_for_test(float value) {
    return unorm8_from_float_for_test(color_space::linear_to_srgb_channel(value));
}

bool write_image_rgba8_for_test(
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
    ffmpeg_utils::init_once();
    return encode_single_frame(image, *mapping, out_bytes);
}

bool write_image_rgba8_for_test(
    const char* path,
    const ImageRgba8& image,
    const char* format_hint) {
    if (!path || !*path) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!write_image_rgba8_for_test(&bytes, image, format_hint)) {
        return false;
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        return false;
    }
    stream.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    stream.close();
    return stream.good();
}

bool image_rgba8_to_linear_rgba16_for_test(
    const ImageRgba8& image,
    LinearRgba16Image* out_image,
    bool pixels_top_to_bottom) {
    if (!out_image || !image_layout_is_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    out_image->pixels = srgb_rgba8_to_linear_rgba16_gl_words(
        image.pixels.data(),
        image.width,
        image.height,
        pixels_top_to_bottom);
    return linear_rgba16_image_layout_valid(*out_image);
}

bool linear_rgba16_to_image_rgba8_for_test(
    const LinearRgba16Image& image,
    ImageRgba8* out_image) {
    if (!out_image || !linear_rgba16_image_layout_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    return linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
        image.pixels,
        image.width,
        image.height,
        &out_image->pixels);
}

} // namespace AnimationAPP
