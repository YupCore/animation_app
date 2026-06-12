#include "audio/audio_preview_player.h"

#include "audio/audio_source_cache.h"
#include "common/log.h"

#include "miniaudio.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace AnimationAPP {
namespace {

std::int64_t seconds_to_sample_cursor(double timeline_seconds)
{
    if (!std::isfinite(timeline_seconds) || timeline_seconds <= 0.0) {
        return 0;
    }
    return static_cast<std::int64_t>(
        timeline_seconds * static_cast<double>(kAudioPreviewSampleRate));
}

double sample_cursor_to_seconds(std::int64_t timeline_sample)
{
    if (timeline_sample <= 0) {
        return 0.0;
    }
    return static_cast<double>(timeline_sample) /
        static_cast<double>(kAudioPreviewSampleRate);
}

} // namespace

struct AudioPreviewPlayer::Impl {
    ma_device device{};
    std::atomic<bool> initialized{false};
    std::atomic<AudioPlaybackState> state{AudioPlaybackState::Stopped};
    std::atomic<std::int64_t> timeline_sample_cursor{0};
    std::atomic<std::uint64_t> underrun_count{0u};
    std::shared_ptr<const std::vector<AudioLayerMixItem>> mix_items =
        std::make_shared<const std::vector<AudioLayerMixItem>>();
    AudioSourceCache source_cache;
    mutable std::mutex lifecycle_mutex;

    static void data_callback(
        ma_device* device,
        void* output,
        const void*,
        ma_uint32 frame_count)
    {
        if (!device || !output || frame_count == 0u) {
            return;
        }
        auto* self = static_cast<Impl*>(device->pUserData);
        if (!self) {
            std::fill_n(
                static_cast<float*>(output),
                static_cast<std::size_t>(frame_count) * kAudioPreviewChannelCount,
                0.0f);
            return;
        }
        self->render_frames(frame_count, static_cast<float*>(output), true);
    }

    void render_frames(
        std::uint32_t frame_count,
        float* output,
        bool advance_time)
    {
        if (!output || frame_count == 0u) {
            return;
        }

        const AudioPlaybackState playback_state =
            state.load(std::memory_order_relaxed);
        if (playback_state != AudioPlaybackState::Playing) {
            std::fill_n(
                output,
                static_cast<std::size_t>(frame_count) * kAudioPreviewChannelCount,
                0.0f);
            return;
        }

        const std::int64_t timeline_start_sample = advance_time
            ? timeline_sample_cursor.fetch_add(
                  static_cast<std::int64_t>(frame_count),
                  std::memory_order_relaxed)
            : timeline_sample_cursor.load(std::memory_order_relaxed);
        const auto published_layers = std::atomic_load_explicit(
            &mix_items,
            std::memory_order_acquire);
        if (!published_layers || published_layers->empty()) {
            std::fill_n(
                output,
                static_cast<std::size_t>(frame_count) * kAudioPreviewChannelCount,
                0.0f);
            return;
        }
        const bool mix_result = mix_timeline_audio(
            source_cache,
            *published_layers,
            timeline_start_sample,
            frame_count,
            output);
        if (!mix_result) {
            underrun_count.fetch_add(1u, std::memory_order_relaxed);
        }
    }

    bool has_audible_mix_items() const
    {
        const auto published_layers = std::atomic_load_explicit(
            &mix_items,
            std::memory_order_acquire);
        if (!published_layers || published_layers->empty()) {
            return false;
        }
        const bool any_solo = std::any_of(
            published_layers->begin(),
            published_layers->end(),
            [](const AudioLayerMixItem& layer) { return layer.solo; });
        return std::any_of(
            published_layers->begin(),
            published_layers->end(),
            [any_solo](const AudioLayerMixItem& layer) {
                if (layer.muted || (any_solo && !layer.solo)) {
                    return false;
                }
                return layer.source_id != 0u &&
                    layer.timeline_end_sample > layer.timeline_start_sample;
            });
    }
};

AudioPreviewPlayer::AudioPreviewPlayer()
    : m_impl(std::make_unique<Impl>())
{
}

AudioPreviewPlayer::~AudioPreviewPlayer()
{
    shutdown();
}

bool AudioPreviewPlayer::initialize()
{
    std::lock_guard<std::mutex> lock(m_impl->lifecycle_mutex);
    if (m_impl->initialized.load(std::memory_order_acquire)) {
        return true;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = kAudioPreviewChannelCount;
    config.sampleRate = kAudioPreviewSampleRate;
    config.dataCallback = &Impl::data_callback;
    config.pUserData = m_impl.get();

    const ma_result init_result = ma_device_init(nullptr, &config, &m_impl->device);
    if (init_result != MA_SUCCESS) {
        ENGINE_LOG_ERROR(
            "audio_preview: ma_device_init failed result=%d",
            static_cast<int>(init_result));
        return false;
    }

    const ma_result start_result = ma_device_start(&m_impl->device);
    if (start_result != MA_SUCCESS) {
        ENGINE_LOG_ERROR(
            "audio_preview: ma_device_start failed result=%d",
            static_cast<int>(start_result));
        ma_device_uninit(&m_impl->device);
        return false;
    }

    m_impl->state.store(AudioPlaybackState::Stopped, std::memory_order_relaxed);
    m_impl->timeline_sample_cursor.store(0, std::memory_order_relaxed);
    m_impl->underrun_count.store(0u, std::memory_order_relaxed);
    m_impl->initialized.store(true, std::memory_order_release);
    return true;
}

void AudioPreviewPlayer::shutdown()
{
    std::lock_guard<std::mutex> lock(m_impl->lifecycle_mutex);
    if (!m_impl->initialized.exchange(false, std::memory_order_acq_rel)) {
        return;
    }

    m_impl->state.store(AudioPlaybackState::Stopped, std::memory_order_relaxed);
    m_impl->timeline_sample_cursor.store(0, std::memory_order_relaxed);
    ma_device_uninit(&m_impl->device);
}

void AudioPreviewPlayer::publishMixItems(std::vector<AudioLayerMixItem> layers)
{
    m_impl->source_cache.primeForLayers(layers);
    auto published_layers =
        std::make_shared<const std::vector<AudioLayerMixItem>>(std::move(layers));
    std::atomic_store_explicit(
        &m_impl->mix_items,
        std::move(published_layers),
        std::memory_order_release);
}

void AudioPreviewPlayer::syncImportedSources(
    const std::vector<ImportedMediaSource>& sources)
{
    m_impl->source_cache.syncImportedSources(sources);
}

void AudioPreviewPlayer::playFrom(double timeline_seconds)
{
    seek(timeline_seconds);
    m_impl->state.store(AudioPlaybackState::Playing, std::memory_order_relaxed);
}

void AudioPreviewPlayer::pause()
{
    m_impl->state.store(AudioPlaybackState::Paused, std::memory_order_relaxed);
}

void AudioPreviewPlayer::stop()
{
    m_impl->timeline_sample_cursor.store(0, std::memory_order_relaxed);
    m_impl->state.store(AudioPlaybackState::Stopped, std::memory_order_relaxed);
}

void AudioPreviewPlayer::seek(double timeline_seconds)
{
    m_impl->timeline_sample_cursor.store(
        seconds_to_sample_cursor(timeline_seconds),
        std::memory_order_relaxed);
}

bool AudioPreviewPlayer::hasAudibleMixItems() const
{
    return m_impl->has_audible_mix_items();
}

AudioPlaybackStatus AudioPreviewPlayer::queryStatus() const
{
    AudioPlaybackStatus status;
    status.device_ready = m_impl->initialized.load(std::memory_order_acquire);
    status.state = m_impl->state.load(std::memory_order_relaxed);
    status.timeline_sample_cursor =
        m_impl->timeline_sample_cursor.load(std::memory_order_relaxed);
    status.timeline_seconds =
        sample_cursor_to_seconds(status.timeline_sample_cursor);
    status.underrun_count = m_impl->underrun_count.load(std::memory_order_relaxed);
    return status;
}

#ifdef ANIMATIONAPP_AUDIO_TESTING
void AudioPreviewPlayer::renderFramesForTest(
    std::uint32_t frame_count,
    float* out_interleaved_stereo)
{
    m_impl->render_frames(frame_count, out_interleaved_stereo, true);
}
#endif

} // namespace AnimationAPP
