#include "audio/audio_mixer.h"
#include "audio/audio_source_cache.h"

#include <algorithm>

namespace AnimationAPP {

namespace {

FrameTime timeline_sample_to_frame_time(const AudioLayerMixItem& layer, std::int64_t sample)
{
    if (layer.composition_fps_num == 0u || layer.composition_fps_den == 0u) {
        return {};
    }
    const double timeline_seconds =
        static_cast<double>(sample - layer.composition_zero_sample) /
        static_cast<double>(kAudioPreviewSampleRate);
    return FrameTime::from_seconds(
        timeline_seconds,
        layer.composition_fps_num,
        layer.composition_fps_den);
}

float evaluate_animated_audio_property(
    const AnimationChannel& channel,
    FrameTime frame,
    float fallback_value)
{
    if (channel.keyframes.empty()) {
        return fallback_value;
    }
    return evaluate_animation_channel(channel, frame, fallback_value);
}

} // namespace

bool mix_timeline_audio(
    const AudioSourceCache& source_cache,
    const std::vector<AudioLayerMixItem>& layers,
    std::int64_t timeline_start_sample,
    std::uint32_t frame_count,
    float* out_interleaved_stereo)
{
    if (!out_interleaved_stereo || frame_count == 0u) {
        return false;
    }

    std::fill_n(
        out_interleaved_stereo,
        static_cast<std::size_t>(frame_count) * kAudioPreviewChannelCount,
        0.0f);

    const std::int64_t request_end_sample =
        timeline_start_sample + static_cast<std::int64_t>(frame_count);
    const bool any_solo = std::any_of(
        layers.begin(),
        layers.end(),
        [](const AudioLayerMixItem& layer) { return layer.solo; });

    for (const AudioLayerMixItem& layer : layers) {
        if (layer.muted) {
            continue;
        }
        if (any_solo && !layer.solo) {
            continue;
        }
        if (layer.timeline_end_sample <= layer.timeline_start_sample) {
            continue;
        }

        const std::int64_t overlap_start =
            (std::max)(timeline_start_sample, layer.timeline_start_sample);
        const std::int64_t overlap_end =
            (std::min)(request_end_sample, layer.timeline_end_sample);
        if (overlap_end <= overlap_start) {
            continue;
        }

        const std::int64_t timeline_offset =
            overlap_start - layer.timeline_start_sample;
        const std::uint32_t first_output_frame = static_cast<std::uint32_t>(
            overlap_start - timeline_start_sample);
        const std::uint32_t overlap_frame_count = static_cast<std::uint32_t>(
            overlap_end - overlap_start);
        const std::int64_t source_start_sample =
            layer.source_start_sample + timeline_offset;

        for (std::uint32_t frame_index = 0u;
             frame_index < overlap_frame_count;
             ++frame_index) {
            const std::int64_t timeline_sample_index =
                overlap_start + static_cast<std::int64_t>(frame_index);
            const std::int64_t source_sample_index =
                source_start_sample + static_cast<std::int64_t>(frame_index);
            const FrameTime timeline_frame =
                timeline_sample_to_frame_time(layer, timeline_sample_index);
            const float gain = evaluate_animated_audio_property(
                layer.gain_channel,
                timeline_frame,
                layer.gain);
            const float clamped_pan = (std::clamp)(
                evaluate_animated_audio_property(
                    layer.pan_channel,
                    timeline_frame,
                    layer.pan),
                -1.0f,
                1.0f);
            const float left_gain =
                clamped_pan <= 0.0f ? 1.0f : 1.0f - clamped_pan;
            const float right_gain =
                clamped_pan >= 0.0f ? 1.0f : 1.0f + clamped_pan;
            AudioStereoFrame source_frame{};
            const bool has_frame = source_cache.readFrame(
                layer,
                source_sample_index,
                &source_frame);
            if (!has_frame) {
                continue;
            }
            const std::size_t output_index =
                static_cast<std::size_t>(first_output_frame + frame_index) * 2u;
            out_interleaved_stereo[output_index + 0u] +=
                source_frame.left * left_gain * gain;
            out_interleaved_stereo[output_index + 1u] +=
                source_frame.right * right_gain * gain;
        }
    }

    const std::size_t sample_count =
        static_cast<std::size_t>(frame_count) * kAudioPreviewChannelCount;
    for (std::size_t sample_index = 0u; sample_index < sample_count; ++sample_index) {
        out_interleaved_stereo[sample_index] =
            (std::clamp)(out_interleaved_stereo[sample_index], -1.0f, 1.0f);
    }
    return true;
}

} // namespace AnimationAPP
