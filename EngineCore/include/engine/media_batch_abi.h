#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "project/renderer_project_session.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

// Media batch ABI helpers.
//
// The C ABI exposes ImportedMediaSummary as a flat struct with const char*
// pointers for strings. The engine internally uses
// std::vector<ImportedMediaSource> whose strings are std::string. These
// helpers bridge the two representations across the C ABI boundary.
//
// The bridge is intended to be short-lived. Once media import flows move to
// binary engineCommand payloads, the heap-allocated C ABI batches are
// removed and these helpers go away.
char* duplicate_cstring(const std::string& value);

bool copy_imported_media_sources(
    const std::vector<ImportedMediaSource>& sources,
    EngineImportedMediaBatch* out_batch);
void release_imported_media_batch(EngineImportedMediaBatch* batch);

bool copy_missing_media_layers(
    const std::vector<MissingMediaLayerSummary>& layers,
    EngineMissingMediaBatch* out_batch);
void release_missing_media_batch(EngineMissingMediaBatch* batch);

} // namespace AnimationAPP
