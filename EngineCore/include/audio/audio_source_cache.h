#pragma once

#include "audio/audio_mixer.h"

#include <memory>
#include <vector>

namespace AnimationAPP {

struct ImportedMediaSource;

class AudioSourceCache {
public:
    AudioSourceCache();
    ~AudioSourceCache();

    AudioSourceCache(const AudioSourceCache&) = delete;
    AudioSourceCache& operator=(const AudioSourceCache&) = delete;

    void syncImportedSources(const std::vector<ImportedMediaSource>& sources);
    bool primeForLayers(const std::vector<AudioLayerMixItem>& layers);
    bool readFrame(
        const AudioLayerMixItem& layer,
        std::int64_t source_sample_index,
        AudioStereoFrame* out_frame) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace AnimationAPP
