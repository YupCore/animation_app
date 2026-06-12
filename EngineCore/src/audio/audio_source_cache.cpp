#include "audio/audio_source_cache.h"

#include "assets/asset_resolver.h"
#include "assets/asset_uri.h"
#include "common/log.h"
#include "io/media/ffmpeg_utils.h"
#include "project/project_document.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

namespace AnimationAPP {
namespace {

struct DecodedAudioSource {
    AudioSourceId source_id = 0u;
    std::string primary_uri;
    std::uint32_t stream_index = 0u;
    std::uint64_t source_revision = 0u;
    std::vector<float> interleaved_stereo;
};

struct FormatContextDeleter {
    void operator()(AVFormatContext* context) const
    {
        if (context) {
            avformat_close_input(&context);
        }
    }
};

struct CodecContextDeleter {
    void operator()(AVCodecContext* context) const
    {
        if (context) {
            avcodec_free_context(&context);
        }
    }
};

struct FrameDeleter {
    void operator()(AVFrame* frame) const
    {
        if (frame) {
            av_frame_free(&frame);
        }
    }
};

struct PacketDeleter {
    void operator()(AVPacket* packet) const
    {
        if (packet) {
            av_packet_free(&packet);
        }
    }
};

struct SwrContextDeleter {
    void operator()(SwrContext* context) const
    {
        if (context) {
            swr_free(&context);
        }
    }
};

using FormatContextPtr = std::unique_ptr<AVFormatContext, FormatContextDeleter>;
using CodecContextPtr = std::unique_ptr<AVCodecContext, CodecContextDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using SwrContextPtr = std::unique_ptr<SwrContext, SwrContextDeleter>;

bool resolve_source_path(
    const ImportedMediaSource& source,
    std::string* out_path)
{
    if (!out_path) {
        return false;
    }
    const AssetURI uri = AssetURI::parse(source.content.primary_uri);
    if (!uri.isValid()) {
        return false;
    }
    *out_path = AssetResolver::instance().resolve(uri);
    return !out_path->empty();
}

bool append_resampled_frame(
    SwrContext* swr,
    AVCodecContext* codec_context,
    const AVFrame* frame,
    std::vector<float>* out_interleaved_stereo)
{
    if (!swr || !codec_context || !frame || !out_interleaved_stereo) {
        return false;
    }
    const int dst_capacity = av_rescale_rnd(
        swr_get_delay(swr, codec_context->sample_rate) + frame->nb_samples,
        static_cast<int>(kAudioPreviewSampleRate),
        codec_context->sample_rate,
        AV_ROUND_UP);
    if (dst_capacity <= 0) {
        return false;
    }

    const std::size_t old_size = out_interleaved_stereo->size();
    out_interleaved_stereo->resize(
        old_size +
        static_cast<std::size_t>(dst_capacity) * kAudioPreviewChannelCount);
    float* dest = out_interleaved_stereo->data() + old_size;
    std::uint8_t* dest_planes[1] = {
        reinterpret_cast<std::uint8_t*>(dest),
    };
    const std::uint8_t* const* input_planes =
        const_cast<const std::uint8_t* const*>(frame->extended_data);
    const int converted = swr_convert(
        swr,
        dest_planes,
        dst_capacity,
        input_planes,
        frame->nb_samples);
    if (converted < 0) {
        return false;
    }
    out_interleaved_stereo->resize(
        old_size +
        static_cast<std::size_t>(converted) * kAudioPreviewChannelCount);
    return true;
}

bool decode_audio_source(
    const ImportedMediaSource& source,
    DecodedAudioSource* out_decoded)
{
    if (!out_decoded || !source.can_create_audio_layer || !source.has_audio) {
        return false;
    }
    std::string local_path;
    if (!resolve_source_path(source, &local_path)) {
        ENGINE_LOG_WARN(
            "audio_cache: resolve failed uri=%s",
            source.content.primary_uri.c_str());
        return false;
    }

    ffmpeg_utils::init_once();

    AVFormatContext* raw_format = nullptr;
    const int open_result = avformat_open_input(
        &raw_format,
        local_path.c_str(),
        nullptr,
        nullptr);
    if (open_result < 0 || !raw_format) {
        ENGINE_LOG_WARN(
            "audio_cache: open failed path=%s error=%s",
            local_path.c_str(),
            ffmpeg_utils::error_string(open_result).c_str());
        return false;
    }
    FormatContextPtr format_context(raw_format);
    const int stream_info_result =
        avformat_find_stream_info(format_context.get(), nullptr);
    if (stream_info_result < 0) {
        ENGINE_LOG_WARN(
            "audio_cache: stream info failed path=%s error=%s",
            local_path.c_str(),
            ffmpeg_utils::error_string(stream_info_result).c_str());
        return false;
    }

    const int stream_index = static_cast<int>(source.audio_stream_index);
    if (stream_index < 0 ||
        stream_index >= static_cast<int>(format_context.get()->nb_streams)) {
        ENGINE_LOG_WARN(
            "audio_cache: invalid stream index path=%s stream=%d",
            local_path.c_str(),
            stream_index);
        return false;
    }
    AVStream* stream = format_context.get()->streams[stream_index];
    if (!stream || !stream->codecpar ||
        stream->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) {
        ENGINE_LOG_WARN(
            "audio_cache: stream is not audio path=%s stream=%d",
            local_path.c_str(),
            stream_index);
        return false;
    }

    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        ENGINE_LOG_WARN(
            "audio_cache: decoder missing path=%s codec=%d",
            local_path.c_str(),
            static_cast<int>(stream->codecpar->codec_id));
        return false;
    }

    AVCodecContext* raw_codec = avcodec_alloc_context3(codec);
    if (!raw_codec) {
        return false;
    }
    CodecContextPtr codec_context(raw_codec);
    if (avcodec_parameters_to_context(codec_context.get(), stream->codecpar) < 0) {
        return false;
    }
    if (avcodec_open2(codec_context.get(), codec, nullptr) < 0) {
        return false;
    }

    AVChannelLayout output_layout = AV_CHANNEL_LAYOUT_STEREO;
    SwrContext* raw_swr = nullptr;
    const int swr_result = swr_alloc_set_opts2(
        &raw_swr,
        &output_layout,
        AV_SAMPLE_FMT_FLT,
        static_cast<int>(kAudioPreviewSampleRate),
        &codec_context->ch_layout,
        codec_context->sample_fmt,
        codec_context->sample_rate,
        0,
        nullptr);
    if (swr_result < 0 || !raw_swr) {
        return false;
    }
    SwrContextPtr swr_context(raw_swr);
    if (swr_init(swr_context.get()) < 0) {
        return false;
    }

    FramePtr frame(av_frame_alloc());
    PacketPtr packet(av_packet_alloc());
    if (!frame || !packet) {
        return false;
    }

    std::vector<float> decoded_pcm;
    while (av_read_frame(format_context.get(), packet.get()) >= 0) {
        if (packet->stream_index != stream_index) {
            av_packet_unref(packet.get());
            continue;
        }
        const int send_result = avcodec_send_packet(codec_context.get(), packet.get());
        av_packet_unref(packet.get());
        if (send_result < 0) {
            return false;
        }
        while (true) {
            const int receive_result =
                avcodec_receive_frame(codec_context.get(), frame.get());
            if (receive_result == AVERROR(EAGAIN) ||
                receive_result == AVERROR_EOF) {
                break;
            }
            if (receive_result < 0) {
                return false;
            }
            if (!append_resampled_frame(
                    swr_context.get(),
                    codec_context.get(),
                    frame.get(),
                    &decoded_pcm)) {
                return false;
            }
            av_frame_unref(frame.get());
        }
    }

    if (avcodec_send_packet(codec_context.get(), nullptr) < 0) {
        return false;
    }
    while (true) {
        const int receive_result =
            avcodec_receive_frame(codec_context.get(), frame.get());
        if (receive_result == AVERROR(EAGAIN) ||
            receive_result == AVERROR_EOF) {
            break;
        }
        if (receive_result < 0) {
            return false;
        }
        if (!append_resampled_frame(
                swr_context.get(),
                codec_context.get(),
                frame.get(),
                &decoded_pcm)) {
            return false;
        }
        av_frame_unref(frame.get());
    }

    out_decoded->source_id = source.source_id;
    out_decoded->primary_uri = source.content.primary_uri;
    out_decoded->stream_index = source.audio_stream_index;
    out_decoded->source_revision = source.content.source_revision;
    out_decoded->interleaved_stereo = std::move(decoded_pcm);
    return !out_decoded->interleaved_stereo.empty();
}

} // namespace

struct AudioSourceCache::Impl {
    mutable std::mutex mutex;
    std::unordered_map<AudioSourceId, ImportedMediaSource> imported_sources;
    std::unordered_map<AudioSourceId, DecodedAudioSource> decoded_sources;
};

AudioSourceCache::AudioSourceCache()
    : m_impl(std::make_unique<Impl>())
{
}

AudioSourceCache::~AudioSourceCache() = default;

void AudioSourceCache::syncImportedSources(
    const std::vector<ImportedMediaSource>& sources)
{
    std::lock_guard<std::mutex> lock(m_impl->mutex);
    m_impl->imported_sources.clear();
    std::unordered_set<AudioSourceId> live_ids;
    for (const ImportedMediaSource& source : sources) {
        if (!source.can_create_audio_layer || source.source_id == 0u) {
            continue;
        }
        live_ids.insert(source.source_id);
        m_impl->imported_sources[source.source_id] = source;
        const auto decoded_it = m_impl->decoded_sources.find(source.source_id);
        if (decoded_it != m_impl->decoded_sources.end() &&
            (decoded_it->second.primary_uri != source.content.primary_uri ||
             decoded_it->second.stream_index != source.audio_stream_index ||
             decoded_it->second.source_revision != source.content.source_revision)) {
            m_impl->decoded_sources.erase(decoded_it);
        }
    }
    for (auto it = m_impl->decoded_sources.begin();
         it != m_impl->decoded_sources.end();) {
        if (live_ids.find(it->first) == live_ids.end()) {
            it = m_impl->decoded_sources.erase(it);
        } else {
            ++it;
        }
    }
}

bool AudioSourceCache::primeForLayers(
    const std::vector<AudioLayerMixItem>& layers)
{
    std::unordered_set<AudioSourceId> pending_ids;
    {
        std::lock_guard<std::mutex> lock(m_impl->mutex);
        for (const AudioLayerMixItem& layer : layers) {
            if (layer.source_id == 0u ||
                m_impl->decoded_sources.find(layer.source_id) !=
                    m_impl->decoded_sources.end()) {
                continue;
            }
            pending_ids.insert(layer.source_id);
        }
    }

    bool all_ready = true;
    for (const AudioSourceId source_id : pending_ids) {
        ImportedMediaSource source;
        {
            std::lock_guard<std::mutex> lock(m_impl->mutex);
            const auto it = m_impl->imported_sources.find(source_id);
            if (it == m_impl->imported_sources.end()) {
                all_ready = false;
                continue;
            }
            source = it->second;
        }

        DecodedAudioSource decoded;
        if (!decode_audio_source(source, &decoded)) {
            all_ready = false;
            continue;
        }

        std::lock_guard<std::mutex> lock(m_impl->mutex);
        m_impl->decoded_sources[source_id] = std::move(decoded);
    }

    return all_ready;
}

bool AudioSourceCache::readFrame(
    const AudioLayerMixItem& layer,
    std::int64_t source_sample_index,
    AudioStereoFrame* out_frame) const
{
    if (!out_frame || source_sample_index < 0) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_impl->mutex);
    const auto it = m_impl->decoded_sources.find(layer.source_id);
    if (it == m_impl->decoded_sources.end()) {
        return false;
    }
    const DecodedAudioSource& decoded = it->second;
    const std::size_t frame_offset =
        static_cast<std::size_t>(source_sample_index) * kAudioPreviewChannelCount;
    if (frame_offset + 1u >= decoded.interleaved_stereo.size()) {
        return false;
    }
    out_frame->left = decoded.interleaved_stereo[frame_offset + 0u];
    out_frame->right = decoded.interleaved_stereo[frame_offset + 1u];
    return true;
}

} // namespace AnimationAPP
