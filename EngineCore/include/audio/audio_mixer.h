#pragma once

#include "project/layer.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

using AudioSourceId = std::uint64_t;
class AudioSourceCache;

struct AudioStereoFrame {
    float left = 0.0f;
    float right = 0.0f;
};

struct AudioLayerMixItem {
    std::uint32_t layer_id = 0u;
    AudioSourceId source_id = 0u;
    std::uint32_t stream_index = 0u;
    std::uint32_t composition_fps_num = 0u;
    std::uint32_t composition_fps_den = 0u;
    std::int64_t composition_zero_sample = 0;

    std::int64_t timeline_start_sample = 0;
    std::int64_t timeline_end_sample = 0;
    std::int64_t source_start_sample = 0;

    float gain = 1.0f;
    float pan = 0.0f;
    AnimationChannel gain_channel;
    AnimationChannel pan_channel;
    bool muted = false;
    bool solo = false;
    AnimationChannel muted_channel;
    AnimationChannel solo_channel;
};

constexpr std::uint32_t kAudioPreviewSampleRate = 48000u;
constexpr std::uint32_t kAudioPreviewChannelCount = 2u;

bool mix_timeline_audio(
    const AudioSourceCache& source_cache,
    const std::vector<AudioLayerMixItem>& layers,
    std::int64_t timeline_start_sample,
    std::uint32_t frame_count,
    float* out_interleaved_stereo);

} // namespace AnimationAPP
