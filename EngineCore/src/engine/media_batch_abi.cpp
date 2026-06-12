#include "engine/media_batch_abi.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace AnimationAPP {
namespace {

void free_imported_media_summary_contents(EngineImportedMediaSummary* summary)
{
    if (!summary) {
        return;
    }
    delete[] const_cast<char*>(summary->primary_uri);
    delete[] const_cast<char*>(summary->display_name);
    delete[] const_cast<char*>(summary->sequence_pattern);
    if (summary->sequence_entries) {
        for (std::uint32_t index = 0u; index < summary->sequence_entry_count; ++index) {
            delete[] const_cast<char*>(summary->sequence_entries[index]);
        }
        delete[] const_cast<const char**>(summary->sequence_entries);
    }
    *summary = engine_imported_media_summary_defaults_v1();
}

bool copy_imported_media_summary(
    const ImportedMediaSource& source,
    EngineImportedMediaSummary* out_summary)
{
    if (!out_summary) {
        return false;
    }

    EngineImportedMediaSummary summary =
        engine_imported_media_summary_defaults_v1();
    const MediaLayerContent& content = source.content;
    summary.source_type = static_cast<std::uint32_t>(content.source_type);
    summary.timing_mode = static_cast<std::uint32_t>(content.timing_mode);
    summary.alpha_mode = static_cast<std::uint32_t>(content.alpha_mode);
    summary.stream_index = content.stream_index;
    summary.width = content.width;
    summary.height = content.height;
    summary.source_fps_numerator = content.source_fps_num;
    summary.source_fps_denominator = content.source_fps_den;
    summary.interpret_fps_numerator = content.interpret_fps_num;
    summary.interpret_fps_denominator = content.interpret_fps_den;
    summary.duration_frames = content.duration_frames;
    summary.default_layer_duration_frames = source.default_layer_duration_frames;
    summary.source_id = source.source_id;
    summary.has_video = source.has_video ? 1u : 0u;
    summary.has_audio = source.has_audio ? 1u : 0u;
    summary.can_create_media_layer = source.can_create_media_layer ? 1u : 0u;
    summary.can_create_audio_layer = source.can_create_audio_layer ? 1u : 0u;
    summary.audio_stream_index = source.audio_stream_index;
    summary.audio_sample_rate = source.audio_sample_rate;
    summary.audio_channel_count = source.audio_channel_count;
    summary.sequence_entry_count =
        static_cast<std::uint32_t>(content.sequence_entries.size());
    summary.source_in_frame = content.source_in_frame;
    summary.source_out_frame_exclusive = content.source_out_frame_exclusive;
    summary.source_in_seconds = content.source_in_seconds;
    summary.source_out_seconds = content.source_out_seconds;
    summary.audio_duration_seconds = source.audio_duration_seconds;
    summary.playback_rate = content.playback_rate;
    summary.source_revision = content.source_revision;
    summary.primary_uri = duplicate_cstring(content.primary_uri);
    summary.display_name = duplicate_cstring(source.display_name);
    summary.sequence_pattern = duplicate_cstring(content.sequence_pattern);
    if (!summary.primary_uri || !summary.display_name || !summary.sequence_pattern) {
        free_imported_media_summary_contents(&summary);
        return false;
    }
    if (!content.sequence_entries.empty()) {
        const char** entries =
            new (std::nothrow) const char*[content.sequence_entries.size()];
        if (!entries) {
            free_imported_media_summary_contents(&summary);
            return false;
        }
        std::fill(
            entries,
            entries + content.sequence_entries.size(),
            nullptr);
        summary.sequence_entries = entries;
        for (std::size_t index = 0u; index < content.sequence_entries.size(); ++index) {
            entries[index] = duplicate_cstring(content.sequence_entries[index]);
            if (!entries[index]) {
                free_imported_media_summary_contents(&summary);
                return false;
            }
        }
    }
    *out_summary = summary;
    return true;
}

void free_missing_media_summary_contents(EngineMissingMediaSummary* summary)
{
    if (!summary) {
        return;
    }
    delete[] const_cast<char*>(summary->layer_name);
    delete[] const_cast<char*>(summary->source_uri);
    *summary = engine_missing_media_summary_defaults_v1();
}

bool copy_missing_media_summary(
    const MissingMediaLayerSummary& source,
    EngineMissingMediaSummary* out_summary)
{
    if (!out_summary) {
        return false;
    }
    EngineMissingMediaSummary summary =
        engine_missing_media_summary_defaults_v1();
    summary.composition_id = source.composition_id;
    summary.layer_id = source.layer_id;
    summary.layer_name = duplicate_cstring(source.layer_name);
    summary.source_uri = duplicate_cstring(source.source_uri);
    if (!summary.layer_name || !summary.source_uri) {
        free_missing_media_summary_contents(&summary);
        return false;
    }
    *out_summary = summary;
    return true;
}

} // namespace

char* duplicate_cstring(const std::string& value)
{
    char* copy = new (std::nothrow) char[value.size() + 1u];
    if (!copy) {
        return nullptr;
    }
    std::memcpy(copy, value.c_str(), value.size() + 1u);
    return copy;
}

bool copy_imported_media_sources(
    const std::vector<ImportedMediaSource>& sources,
    EngineImportedMediaBatch* out_batch)
{
    if (!out_batch) {
        return false;
    }
    *out_batch = engine_imported_media_batch_defaults_v1();
    if (sources.empty()) {
        return true;
    }

    EngineImportedMediaSummary* items =
        new (std::nothrow) EngineImportedMediaSummary[sources.size()];
    if (!items) {
        return false;
    }
    for (std::size_t index = 0u; index < sources.size(); ++index) {
        items[index] = engine_imported_media_summary_defaults_v1();
    }
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    batch.items = items;
    batch.item_count = static_cast<std::uint32_t>(sources.size());
    for (std::size_t index = 0u; index < sources.size(); ++index) {
        if (!copy_imported_media_summary(sources[index], &items[index])) {
            release_imported_media_batch(&batch);
            return false;
        }
    }
    *out_batch = batch;
    return true;
}

void release_imported_media_batch(EngineImportedMediaBatch* batch)
{
    if (!batch) {
        return;
    }
    if (batch->items) {
        for (std::uint32_t index = 0u; index < batch->item_count; ++index) {
            free_imported_media_summary_contents(&batch->items[index]);
        }
        delete[] batch->items;
    }
    *batch = engine_imported_media_batch_defaults_v1();
}

bool copy_missing_media_layers(
    const std::vector<MissingMediaLayerSummary>& layers,
    EngineMissingMediaBatch* out_batch)
{
    if (!out_batch) {
        return false;
    }
    *out_batch = engine_missing_media_batch_defaults_v1();
    if (layers.empty()) {
        return true;
    }

    EngineMissingMediaSummary* items =
        new (std::nothrow) EngineMissingMediaSummary[layers.size()];
    if (!items) {
        return false;
    }
    for (std::size_t index = 0u; index < layers.size(); ++index) {
        items[index] = engine_missing_media_summary_defaults_v1();
    }
    EngineMissingMediaBatch batch = engine_missing_media_batch_defaults_v1();
    batch.items = items;
    batch.item_count = static_cast<std::uint32_t>(layers.size());
    for (std::size_t index = 0u; index < layers.size(); ++index) {
        if (!copy_missing_media_summary(layers[index], &items[index])) {
            release_missing_media_batch(&batch);
            return false;
        }
    }
    *out_batch = batch;
    return true;
}

void release_missing_media_batch(EngineMissingMediaBatch* batch)
{
    if (!batch) {
        return;
    }
    if (batch->items) {
        for (std::uint32_t index = 0u; index < batch->item_count; ++index) {
            free_missing_media_summary_contents(&batch->items[index]);
        }
        delete[] batch->items;
    }
    *batch = engine_missing_media_batch_defaults_v1();
}

} // namespace AnimationAPP
