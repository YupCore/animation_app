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

bool evaluate_animated_audio_toggle(
    const AnimationChannel& channel,
    FrameTime frame,
    bool fallback_value)
{
    return evaluate_animated_audio_property(
               channel,
               frame,
               fallback_value ? 1.0f : 0.0f) >= 0.5f;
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
    std::vector<FrameTime> frame_times(frame_count);
    std::vector<bool> any_solo_by_frame(frame_count, false);
    for (std::uint32_t frame_index = 0u; frame_index < frame_count; ++frame_index) {
        const std::int64_t timeline_sample_index =
            timeline_start_sample + static_cast<std::int64_t>(frame_index);
        const FrameTime timeline_frame = timeline_sample_to_frame_time(
            layers.empty() ? AudioLayerMixItem{} : layers.front(),
            timeline_sample_index);
        frame_times[frame_index] = timeline_frame;
        for (const AudioLayerMixItem& layer : layers) {
            if (timeline_sample_index < layer.timeline_start_sample ||
                timeline_sample_index >= layer.timeline_end_sample) {
                continue;
            }
            if (evaluate_animated_audio_toggle(
                    layer.solo_channel,
                    timeline_frame,
                    layer.solo)) {
                any_solo_by_frame[frame_index] = true;
                break;
            }
        }
    }

    for (const AudioLayerMixItem& layer : layers) {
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
            const std::uint32_t output_frame_index =
                first_output_frame + frame_index;
            const std::int64_t timeline_sample_index =
                overlap_start + static_cast<std::int64_t>(frame_index);
            const std::int64_t source_sample_index =
                source_start_sample + static_cast<std::int64_t>(frame_index);
            const FrameTime timeline_frame = frame_times[output_frame_index];
            const bool muted = evaluate_animated_audio_toggle(
                layer.muted_channel,
                timeline_frame,
                layer.muted);
            const bool solo = evaluate_animated_audio_toggle(
                layer.solo_channel,
                timeline_frame,
                layer.solo);
            if (muted || (any_solo_by_frame[output_frame_index] && !solo)) {
                continue;
            }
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
                static_cast<std::size_t>(output_frame_index) * 2u;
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
