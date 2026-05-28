#include "project/renderer_project_session.h"

#include "io/png_io.h"
#include "io/project_runtime_payload_io.h"
#include "platform/log.h"
#include "rendering/render_target_utils.h"
#include "rendering/renderer.h"
#include "utils/utilities.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <unordered_set>
#include <utility>

namespace AnimationAPP
{
    namespace {

    constexpr std::uint32_t kNativeUndoTokenMagic = 0x4f444e55u; // UNDO
    constexpr std::uint32_t kNativeUndoTokenVersion = 1u;
    constexpr std::size_t kNativeUndoTokenSize =
        sizeof(std::uint32_t) * 3u + sizeof(std::uint64_t) * 2u;

    struct UndoSnapshotCaptureMetrics {
        std::uint64_t descriptor_count = 0u;
        std::uint64_t exported_payload_count = 0u;
        std::uint64_t exported_bytes = 0u;
        std::uint64_t elapsed_us = 0u;
    };

    bool undo_transport_debug_enabled() {
        static const bool enabled =
            envTruthy(std::getenv("ANIMATIONAPP_UNDO_DEBUG")) ||
            envTruthy(std::getenv("ANIMATIONAPP_INPUT_DEBUG"));
        return enabled;
    }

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

    void log_structural_cel_zero_export(
        const char* label,
        bool success) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        ENGINE_LOG_BRIDGE(
            "structural_cel_command label=%s success=%d exported_payloads=0 exported_bytes=0",
            label ? label : "unknown",
            success ? 1 : 0);
    }

    void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    void write_u64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    bool read_u32(
        const std::vector<std::uint8_t>& bytes,
        std::size_t offset,
        std::uint32_t* out_value) {
        if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
            return false;
        }
        std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
        return true;
    }

    bool read_u64(
        const std::vector<std::uint8_t>& bytes,
        std::size_t offset,
        std::uint64_t* out_value) {
        if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
            return false;
        }
        std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
        return true;
    }





    bool encode_native_undo_token(
        NativeUndoEntryKind kind,
        std::uint64_t id,
        std::uint64_t generation,
        std::vector<std::uint8_t>* out_payload) {
        if (!out_payload || id == 0u || generation == 0u) {
            return false;
        }
        out_payload->assign(kNativeUndoTokenSize, 0u);
        write_u32(*out_payload, 0u, kNativeUndoTokenMagic);
        write_u32(*out_payload, 4u, kNativeUndoTokenVersion);
        write_u32(*out_payload, 8u, static_cast<std::uint32_t>(kind));
        write_u64(*out_payload, 12u, id);
        write_u64(*out_payload, 20u, generation);
        return true;
    }

    bool decode_native_undo_token(
        const std::vector<std::uint8_t>& payload,
        NativeUndoEntryKind* out_kind,
        std::uint64_t* out_id,
        std::uint64_t* out_generation) {
        if (!out_kind || !out_id || !out_generation ||
            payload.size() != kNativeUndoTokenSize) {
            return false;
        }
        std::uint32_t magic = 0u;
        std::uint32_t version = 0u;
        std::uint32_t raw_kind = 0u;
        if (!read_u32(payload, 0u, &magic) ||
            !read_u32(payload, 4u, &version) ||
            !read_u32(payload, 8u, &raw_kind) ||
            !read_u64(payload, 12u, out_id) ||
            !read_u64(payload, 20u, out_generation)) {
            return false;
        }
        if (magic != kNativeUndoTokenMagic ||
            version != kNativeUndoTokenVersion ||
            *out_id == 0u ||
            *out_generation == 0u) {
            return false;
        }
        switch (static_cast<NativeUndoEntryKind>(raw_kind)) {
            case NativeUndoEntryKind::StructuralTimeline:
                *out_kind = NativeUndoEntryKind::StructuralTimeline;
                return true;
            case NativeUndoEntryKind::PixelRuntime:
                *out_kind = NativeUndoEntryKind::PixelRuntime;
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

    bool capture_runtime_payload_pixels(
        const RasterLayerRuntimeTable& runtimes,
        const std::vector<RasterPayloadDescriptor>& descriptors,
        std::vector<NativeUndoPayloadPixels>* out_payloads,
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
            NativeUndoPayloadPixels payload;
            payload.descriptor = descriptor;
            if (!export_raster_runtime_srgb_rgba8(*runtime, &payload.pixels)) {
                return false;
            }
            metrics.exported_payload_count += 1u;
            metrics.exported_bytes +=
                static_cast<std::uint64_t>(payload.pixels.size());
            out_payloads->push_back(std::move(payload));
        }
        if (out_metrics) {
            *out_metrics = metrics;
        }
        return true;
    }







    }  // namespace


    void RendererProjectSession::clearNativeUndoStore()
    {
        m_nativeUndoEntries.clear();
    }
    bool RendererProjectSession::captureStructuralTimelineUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        NativeUndoEntry entry;
        const std::uint64_t entry_id = m_nextNativeUndoEntryId++;
        if (m_nextNativeUndoEntryId == 0u) {
            m_nextNativeUndoEntryId = 1u;
        }
        entry.generation = m_nextNativeUndoEntryGeneration++;
        if (m_nextNativeUndoEntryGeneration == 0u) {
            m_nextNativeUndoEntryGeneration = 1u;
        }
        entry.kind = NativeUndoEntryKind::StructuralTimeline;
        entry.before_document = before_document;
        entry.after_document = m_projectDocument;
        if (!encode_native_undo_token(
                entry.kind,
                entry_id,
                entry.generation,
                out_token)) {
            return false;
        }
        m_nativeUndoEntries[entry_id] = std::move(entry);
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
        std::vector<NativeUndoPayloadPixels> after_payloads,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        NativeUndoEntry entry;
        const std::uint64_t entry_id = m_nextNativeUndoEntryId++;
        if (m_nextNativeUndoEntryId == 0u) {
            m_nextNativeUndoEntryId = 1u;
        }
        entry.generation = m_nextNativeUndoEntryGeneration++;
        if (m_nextNativeUndoEntryGeneration == 0u) {
            m_nextNativeUndoEntryGeneration = 1u;
        }
        entry.kind = NativeUndoEntryKind::PixelRuntime;
        entry.before_document = before_document;
        entry.after_document = m_projectDocument;
        entry.after_payloads = std::move(after_payloads);
        if (!encode_native_undo_token(
                entry.kind,
                entry_id,
                entry.generation,
                out_token)) {
            return false;
        }
        UndoSnapshotCaptureMetrics after_metrics;
        after_metrics.descriptor_count =
            static_cast<std::uint64_t>(entry.after_payloads.size());
        after_metrics.exported_payload_count = after_metrics.descriptor_count;
        for (const NativeUndoPayloadPixels& payload : entry.after_payloads) {
            after_metrics.exported_bytes +=
                static_cast<std::uint64_t>(payload.pixels.size());
        }
        m_nativeUndoEntries[entry_id] = std::move(entry);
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
        const std::vector<NativeUndoPayloadPixels>* payloads)
    {
        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(renderer.m_brushInput.editSession());
        const bool previous_content_dirty = renderer.m_contentDirty;

        m_projectDocument = document;

        RasterLayerRuntimeTable restored_runtimes;
        if (!restored_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            renderer.m_brushInput.editSession() = std::move(previous_edit_session);
            renderer.m_contentDirty = previous_content_dirty;
            return false;
        }
        restored_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        std::vector<RasterPayloadDescriptor> descriptors;
        if (!collect_raster_payload_descriptors(m_projectDocument, &descriptors)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            renderer.m_brushInput.editSession() = std::move(previous_edit_session);
            renderer.m_contentDirty = previous_content_dirty;
            return false;
        }
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                continue;
            }
            if (!restored_runtimes.ensurePayloadRuntime(
                    descriptor.drawing_id,
                    descriptor.width,
                    descriptor.height)) {
                m_projectDocument = std::move(previous_document);
                m_rasterLayerRuntimes = std::move(previous_runtimes);
                renderer.m_brushInput.editSession() = std::move(previous_edit_session);
                renderer.m_contentDirty = previous_content_dirty;
                return false;
            }
        }
        if (payloads) {
            for (const NativeUndoPayloadPixels& payload : *payloads) {
                if (payload.descriptor.drawing_id == kInvalidDrawingId ||
                    payload.descriptor.width == 0u ||
                    payload.descriptor.height == 0u ||
                    payload.pixels.empty()) {
                    m_projectDocument = std::move(previous_document);
                    m_rasterLayerRuntimes = std::move(previous_runtimes);
                    renderer.m_brushInput.editSession() = std::move(previous_edit_session);
                    renderer.m_contentDirty = previous_content_dirty;
                    return false;
                }
                RasterLayerRuntimeState* runtime =
                    restored_runtimes.findByDrawingId(payload.descriptor.drawing_id);
                if (!runtime ||
                    !import_raster_runtime_srgb_rgba8(
                        *runtime,
                        payload.pixels.data(),
                        static_cast<int>(payload.descriptor.width),
                        static_cast<int>(payload.descriptor.height),
                        true)) {
                    m_projectDocument = std::move(previous_document);
                    m_rasterLayerRuntimes = std::move(previous_runtimes);
                    renderer.m_brushInput.editSession() = std::move(previous_edit_session);
                    renderer.m_contentDirty = previous_content_dirty;
                    return false;
                }
            }
        }
        m_rasterLayerRuntimes = std::move(restored_runtimes);
        renderer.resetEditPreviewState();
        renderer.m_frameCache.invalidateAll();
        renderer.requestFrame();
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
    bool RendererProjectSession::restoreUndoSnapshot(Renderer& renderer, 
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        return applyNativeUndoToken(renderer, snapshot_payload, true);
    }
    bool RendererProjectSession::restoreUndoSnapshotPairBefore(Renderer& renderer, 
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return applyNativeUndoToken(renderer, snapshot_pair_payload, true);
    }
    bool RendererProjectSession::restoreUndoSnapshotPairAfter(Renderer& renderer, 
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return applyNativeUndoToken(renderer, snapshot_pair_payload, false);
    }





    bool RendererProjectSession::applyNativeUndoToken(Renderer& renderer, 
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_native_undo_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            return false;
        }
        const auto entry_it = m_nativeUndoEntries.find(id);
        if (entry_it == m_nativeUndoEntries.end() ||
            entry_it->second.generation != generation ||
            entry_it->second.kind != kind) {
            return false;
        }
        switch (kind) {
            case NativeUndoEntryKind::StructuralTimeline:
                return applyProjectDocumentForUndo(renderer, 
                    restore_before_state
                        ? entry_it->second.before_document
                        : entry_it->second.after_document,
                    nullptr);
            case NativeUndoEntryKind::PixelRuntime:
                return applyProjectDocumentForUndo(renderer, 
                    restore_before_state
                        ? entry_it->second.before_document
                        : entry_it->second.after_document,
                    restore_before_state
                        ? &entry_it->second.before_payloads
                        : &entry_it->second.after_payloads);
            default:
                return false;
        }
    }
    bool RendererProjectSession::releaseNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload)
    {
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_native_undo_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            // Not a native undo token in the current format.
            return true;
        }
        const auto entry_it = m_nativeUndoEntries.find(id);
        if (entry_it != m_nativeUndoEntries.end() &&
            entry_it->second.generation == generation &&
            entry_it->second.kind == kind) {
            m_nativeUndoEntries.erase(entry_it);
        }
        return true;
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
        std::vector<NativeUndoPayloadPixels> after_payloads;
        if (!capture_runtime_payload_pixels(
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
