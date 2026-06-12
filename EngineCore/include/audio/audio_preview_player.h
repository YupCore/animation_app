#pragma once

#include "audio/audio_mixer.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace AnimationAPP {

struct ImportedMediaSource;

enum class AudioPlaybackState : std::uint8_t {
    Stopped = 0u,
    Playing = 1u,
    Paused = 2u,
};

struct AudioPlaybackStatus {
    bool device_ready = false;
    AudioPlaybackState state = AudioPlaybackState::Stopped;
    std::int64_t timeline_sample_cursor = 0;
    double timeline_seconds = 0.0;
    std::uint64_t underrun_count = 0u;
};

class AudioPreviewPlayer {
public:
    AudioPreviewPlayer();
    ~AudioPreviewPlayer();

    AudioPreviewPlayer(const AudioPreviewPlayer&) = delete;
    AudioPreviewPlayer& operator=(const AudioPreviewPlayer&) = delete;

    bool initialize();
    void shutdown();

    void syncImportedSources(const std::vector<ImportedMediaSource>& sources);
    void publishMixItems(std::vector<AudioLayerMixItem> layers);

    void playFrom(double timeline_seconds);
    void pause();
    void stop();
    void seek(double timeline_seconds);

    bool hasAudibleMixItems() const;
    AudioPlaybackStatus queryStatus() const;

#ifdef ANIMATIONAPP_AUDIO_TESTING
    void renderFramesForTest(std::uint32_t frame_count, float* out_interleaved_stereo);
#endif

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace AnimationAPP
