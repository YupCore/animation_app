#include "project/renderer_project_session.h"

#include "io/project/raster_payload_runtime_bridge.h"
#include "common/undo_transport.h"
#include "common/log.h"
#include "rendering/renderer.h"

#include <chrono>
#include <unordered_set>
#include <utility>

namespace AnimationAPP
{
    namespace {

    constexpr std::uint32_t kUndoEntryTokenMagic = 0x4f444e55u; // UNDO
    constexpr std::uint32_t kUndoEntryTokenVersion = 1u;
    struct UndoSnapshotCaptureMetrics {
        std::uint64_t descriptor_count = 0u;
        std::uint64_t exported_payload_count = 0u;
        std::uint64_t exported_bytes = 0u;
        std::uint64_t elapsed_us = 0u;
    };

    void log_undo_capture_metrics(
        const char* label,
        const UndoSnapshotCaptureMetrics& metrics) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        ENGINE_LOG_BRIDGE(
            "undo_capture label=%s descriptors=%llu exported_payloads=%llu exported_bytes=%llu elapsed_ms=%.3f",
            label ? label : "unknown",
            static_cast<unsigned long long>(metrics.descriptor_count),
            static_cast<unsigned long long>(metrics.exported_payload_count),
            static_cast<unsigned long long>(metrics.exported_bytes),
            static_cast<double>(metrics.elapsed_us) / 1000.0);
    }

    void log_undo_token_metrics(
        const char* label,
        std::size_t token_bytes,
        const UndoSnapshotCaptureMetrics* before_metrics,
        const UndoSnapshotCaptureMetrics* after_metrics) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        const auto before_exports = before_metrics
            ? static_cast<unsigned long long>(before_metrics->exported_payload_count)
            : 0ull;
        const auto after_exports = after_metrics
            ? static_cast<unsigned long long>(after_metrics->exported_payload_count)
            : 0ull;
        const auto before_bytes = before_metrics
            ? static_cast<unsigned long long>(before_metrics->exported_bytes)
            : 0ull;
        const auto after_bytes = after_metrics
            ? static_cast<unsigned long long>(after_metrics->exported_bytes)
            : 0ull;
        ENGINE_LOG_BRIDGE(
            "undo_token label=%s token_bytes=%llu before_exported_payloads=%llu before_exported_bytes=%llu after_exported_payloads=%llu after_exported_bytes=%llu",
            label ? label : "unknown",
            static_cast<unsigned long long>(token_bytes),
            before_exports,
            before_bytes,
            after_exports,
            after_bytes);
    }

    bool encode_undo_entry_token(
        NativeUndoEntryKind kind,
        std::uint64_t id,
        std::uint64_t generation,
        std::vector<std::uint8_t>* out_payload) {
        return encode_undo_token_with_kind(
            kUndoEntryTokenMagic,
            kUndoEntryTokenVersion,
            static_cast<std::uint32_t>(kind),
            id,
            generation,
            out_payload);
    }

    bool decode_undo_entry_token(
        const std::vector<std::uint8_t>& payload,
        NativeUndoEntryKind* out_kind,
        std::uint64_t* out_id,
        std::uint64_t* out_generation) {
        if (!out_kind || !out_id || !out_generation) {
            return false;
        }
        std::uint32_t raw_kind = 0u;
        if (!decode_undo_token_with_kind(
                payload,
                kUndoEntryTokenMagic,
                kUndoEntryTokenVersion,
                &raw_kind,
                out_id,
                out_generation)) {
            return false;
        }
        switch (static_cast<NativeUndoEntryKind>(raw_kind)) {
            case NativeUndoEntryKind::StructuralTimeline:
                *out_kind = NativeUndoEntryKind::StructuralTimeline;
                return true;
            case NativeUndoEntryKind::PixelRuntime:
                *out_kind = NativeUndoEntryKind::PixelRuntime;
                return true;
            case NativeUndoEntryKind::BrushStroke:
                *out_kind = NativeUndoEntryKind::BrushStroke;
                return true;
            default:
                return false;
        }
    }

    bool collect_added_payload_descriptors(
        const ProjectDocument& before_document,
        const ProjectDocument& after_document,
        std::vector<RasterPayloadDescriptor>* out_descriptors) {
        if (!out_descriptors) {
            return false;
        }
        std::vector<RasterPayloadDescriptor> before_descriptors;
        std::vector<RasterPayloadDescriptor> after_descriptors;
        if (!collect_raster_payload_descriptors(before_document, &before_descriptors) ||
            !collect_raster_payload_descriptors(after_document, &after_descriptors)) {
            return false;
        }
        std::unordered_set<DrawingId> before_ids;
        before_ids.reserve(before_descriptors.size());
        for (const RasterPayloadDescriptor& descriptor : before_descriptors) {
            before_ids.insert(descriptor.drawing_id);
        }
        out_descriptors->clear();
        for (const RasterPayloadDescriptor& descriptor : after_descriptors) {
            if (before_ids.find(descriptor.drawing_id) == before_ids.end()) {
                out_descriptors->push_back(descriptor);
            }
        }
        return true;
    }

    bool capture_runtime_payload_tiles(
        const RasterLayerRuntimeTable& runtimes,
        const std::vector<RasterPayloadDescriptor>& descriptors,
        std::vector<NativeUndoPayloadTiles>* out_payloads,
        UndoSnapshotCaptureMetrics* out_metrics) {
        if (!out_payloads) {
            return false;
        }
        UndoSnapshotCaptureMetrics metrics;
        metrics.descriptor_count = static_cast<std::uint64_t>(descriptors.size());
        out_payloads->clear();
        out_payloads->reserve(descriptors.size());
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                return false;
            }
            const RasterLayerRuntimeState* runtime =
                runtimes.findByDrawingId(descriptor.drawing_id);
            if (!runtime) {
                return false;
            }
            NativeUndoPayloadTiles payload;
            if (!make_raster_payload_manifest(
                    descriptor.drawing_id,
                    descriptor.width,
                    descriptor.height,
                    &payload.manifest) ||
                !export_all_raster_runtime_payload_tiles_rgba8(*runtime, &payload.tiles)) {
                return false;
            }
            metrics.exported_payload_count += 1u;
            for (const RasterPayloadTilePixels& tile : payload.tiles) {
                metrics.exported_bytes +=
                    static_cast<std::uint64_t>(tile.pixels_top_to_bottom.size());
            }
            out_payloads->push_back(std::move(payload));
        }
        if (out_metrics) {
            *out_metrics = metrics;
        }
        return true;
    }


    }  // namespace

    bool RendererProjectSession::captureStructuralTimelineUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        RendererUndoEntry undo_entry;
        undo_entry.id = m_nextUndoEntryId++;
        if (m_nextUndoEntryId == 0u) {
            m_nextUndoEntryId = 1u;
        }
        undo_entry.generation = m_nextUndoEntryGeneration++;
        if (m_nextUndoEntryGeneration == 0u) {
            m_nextUndoEntryGeneration = 1u;
        }
        undo_entry.kind = NativeUndoEntryKind::StructuralTimeline;
        undo_entry.label = debug_label ? debug_label : "";
        undo_entry.document = NativeUndoEntry{
            before_document,
            m_projectDocument,
            {},
            {},
        };
        if (!encode_undo_entry_token(
                undo_entry.kind,
                undo_entry.id,
                undo_entry.generation,
                out_token)) {
            return false;
        }
        m_undoEntries[undo_entry.id] = std::move(undo_entry);
        const UndoSnapshotCaptureMetrics no_export_metrics{};
        log_undo_token_metrics(
            debug_label,
            out_token->size(),
            &no_export_metrics,
            &no_export_metrics);
        return true;
    }
    bool RendererProjectSession::capturePixelRuntimeUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<NativeUndoPayloadTiles> after_payloads,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        RendererUndoEntry undo_entry;
        undo_entry.id = m_nextUndoEntryId++;
        if (m_nextUndoEntryId == 0u) {
            m_nextUndoEntryId = 1u;
        }
        undo_entry.generation = m_nextUndoEntryGeneration++;
        if (m_nextUndoEntryGeneration == 0u) {
            m_nextUndoEntryGeneration = 1u;
        }
        undo_entry.kind = NativeUndoEntryKind::PixelRuntime;
        undo_entry.label = debug_label ? debug_label : "";
        undo_entry.document = NativeUndoEntry{
            before_document,
            m_projectDocument,
            {},
            std::move(after_payloads),
        };
        if (!encode_undo_entry_token(
                undo_entry.kind,
                undo_entry.id,
                undo_entry.generation,
                out_token)) {
            return false;
        }
        UndoSnapshotCaptureMetrics after_metrics;
        after_metrics.descriptor_count =
            static_cast<std::uint64_t>(
                undo_entry.document->after_payloads.size());
        after_metrics.exported_payload_count = after_metrics.descriptor_count;
        for (const NativeUndoPayloadTiles& payload :
             undo_entry.document->after_payloads) {
            for (const RasterPayloadTilePixels& tile : payload.tiles) {
                after_metrics.exported_bytes +=
                    static_cast<std::uint64_t>(tile.pixels_top_to_bottom.size());
            }
        }
        m_undoEntries[undo_entry.id] = std::move(undo_entry);
        const UndoSnapshotCaptureMetrics before_metrics{};
        log_undo_token_metrics(
            debug_label,
            out_token->size(),
            &before_metrics,
            &after_metrics);
        return true;
    }
    bool RendererProjectSession::applyProjectDocumentForUndo(Renderer& renderer, 
        const ProjectDocument& document,
        const std::vector<NativeUndoPayloadTiles>* payloads)
    {
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };
        std::vector<RasterPayloadDescriptor> previous_descriptors;
        if (!collect_raster_payload_descriptors(
                restore_point.document,
                &previous_descriptors)) {
            return false;
        }

        m_projectDocument = document;

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        std::vector<RasterPayloadDescriptor> descriptors;
        if (!collect_raster_payload_descriptors(m_projectDocument, &descriptors)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                continue;
            }
            if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                    descriptor.drawing_id,
                    descriptor.width,
                    descriptor.height)) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
        }
        if (payloads) {
            for (const NativeUndoPayloadTiles& payload : *payloads) {
                if (payload.manifest.drawing_id == kInvalidDrawingId ||
                    payload.manifest.width == 0u ||
                    payload.manifest.height == 0u) {
                    std::move(restore_point).restore(*this, renderer);
                    return false;
                }
                RasterLayerRuntimeState* runtime =
                    m_rasterLayerRuntimes.findByDrawingId(payload.manifest.drawing_id);
                if (!runtime ||
                    !runtime->tiled_runtime) {
                    std::move(restore_point).restore(*this, renderer);
                    return false;
                }
                runtime->tiled_runtime->clear();
                if (
                    !import_raster_runtime_payload_tiles_rgba8(
                        *runtime,
                        payload.manifest,
                        payload.tiles,
                        /*sync_workspace=*/true) ||
                    !this->m_payloadSessionStore.writePayloadTiles(
                        payload.manifest.drawing_id,
                        payload.manifest,
                        payload.tiles)) {
                    std::move(restore_point).restore(*this, renderer);
                    return false;
                }
            }
        }
        std::unordered_set<DrawingId> retained_drawing_ids;
        retained_drawing_ids.reserve(descriptors.size());
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                continue;
            }
            retained_drawing_ids.insert(descriptor.drawing_id);
            if (payloads == nullptr &&
                !this->syncRuntimePayloadToSessionStore(
                    descriptor.drawing_id,
                    descriptor.width,
                    descriptor.height)) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
        }
        for (const RasterPayloadDescriptor& descriptor : previous_descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u ||
                retained_drawing_ids.find(descriptor.drawing_id) !=
                    retained_drawing_ids.end()) {
                continue;
            }
            if (!this->deleteRuntimePayloadFromSessionStore(descriptor.drawing_id)) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
        }
        renderer.resetEditPreviewState();
        renderer.m_frameCache.invalidateAll();
        renderer.requestCompositionRender();
        return true;
    }




















    bool RendererProjectSession::deleteLayerForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!deleteLayer(renderer, composition_id, layer_id)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "delete_layer_for_undo",
                before_document,
                out_snapshot)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::deleteCompositionForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!deleteComposition(renderer, composition_id)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "delete_composition_for_undo",
                before_document,
                out_snapshot)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::applyUndoEntry(Renderer& renderer, 
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_undo_entry_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            return false;
        }
        if (kind == NativeUndoEntryKind::BrushStroke) {
            return restore_before_state
                ? undoBrushStroke(renderer, token_payload)
                : redoBrushStroke(renderer, token_payload);
        }
        const auto entry_it = m_undoEntries.find(id);
        if (entry_it == m_undoEntries.end() ||
            entry_it->second.generation != generation ||
            entry_it->second.kind != kind ||
            !entry_it->second.document) {
            return false;
        }
        const NativeUndoEntry& entry = *entry_it->second.document;
        switch (kind) {
            case NativeUndoEntryKind::StructuralTimeline:
                return applyProjectDocumentForUndo(renderer, 
                    restore_before_state
                        ? entry.before_document
                        : entry.after_document,
                    nullptr);
            case NativeUndoEntryKind::PixelRuntime:
                return applyProjectDocumentForUndo(renderer, 
                    restore_before_state
                        ? entry.before_document
                        : entry.after_document,
                    restore_before_state
                        ? &entry.before_payloads
                        : &entry.after_payloads);
            case NativeUndoEntryKind::BrushStroke:
                return false;
            default:
                return false;
        }
    }
    bool RendererProjectSession::releaseUndoEntry(
        const std::vector<std::uint8_t>& token_payload)
    {
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_undo_entry_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            return false;
        }
        if (kind == NativeUndoEntryKind::BrushStroke) {
            return releaseBrushStrokeUndoSnapshot(token_payload);
        }
        const auto entry_it = m_undoEntries.find(id);
        if (entry_it != m_undoEntries.end() &&
            entry_it->second.generation == generation &&
            entry_it->second.kind == kind) {
            m_undoEntries.erase(entry_it);
        }
        return true;
    }
    bool RendererProjectSession::applyNativeUndoToken(Renderer& renderer, 
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state)
    {
        return applyUndoEntry(renderer, token_payload, restore_before_state);
    }
    bool RendererProjectSession::releaseNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload)
    {
        return releaseUndoEntry(token_payload);
    }
    bool RendererProjectSession::captureStructuralUndoToken(
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        return captureStructuralTimelineUndoToken(
            "capture_structural_undo_token",
            m_projectDocument,
            out_token);
    }



    bool RendererProjectSession::createBlankFrameForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        if (!m_hasActiveProject || !out_snapshot_pair) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!createBlankFrame(renderer, composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "create_blank_frame_for_undo",
                before_document,
                out_snapshot_pair)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::insertHoldFrameForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!insertHoldFrame(renderer, composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "insert_hold_frame_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::clearExposureForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!clearExposure(renderer, composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "clear_exposure_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::setRasterExposureFrameRangeForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!setRasterExposureFrameRange(renderer, 
                composition_id,
                layer_id,
                original_start,
                frame_range)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "set_raster_exposure_frame_range_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }
    bool RendererProjectSession::batchEditRasterExposuresForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!batchEditRasterExposures(renderer, 
                composition_id,
                operation,
                spans,
                span_count)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "batch_edit_raster_exposures_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }

    bool RendererProjectSession::duplicateDrawingForUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        if (!m_hasActiveProject || !out_snapshot_pair) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!duplicateDrawing(renderer, composition_id, layer_id, frame)) {
            return false;
        }
        std::vector<RasterPayloadDescriptor> added_descriptors;
        if (!collect_added_payload_descriptors(
                before_document,
                m_projectDocument,
                &added_descriptors)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        UndoSnapshotCaptureMetrics after_capture_metrics;
        const auto capture_started_at = std::chrono::steady_clock::now();
        std::vector<NativeUndoPayloadTiles> after_payloads;
        if (!capture_runtime_payload_tiles(
                m_rasterLayerRuntimes,
                added_descriptors,
                &after_payloads,
                &after_capture_metrics)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        after_capture_metrics.elapsed_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - capture_started_at)
                .count());
        log_undo_capture_metrics(
            "duplicate_drawing_for_undo.after",
            after_capture_metrics);
        if (!capturePixelRuntimeUndoToken(
                "duplicate_drawing_for_undo",
                before_document,
                std::move(after_payloads),
                out_snapshot_pair)) {
            (void)applyProjectDocumentForUndo(renderer, before_document);
            return false;
        }
        return true;
    }















} // namespace AnimationAPP
