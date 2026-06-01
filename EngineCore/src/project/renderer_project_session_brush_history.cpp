#include "project/renderer_project_session.h"

#include "rendering/render_target_utils.h"
#include "rendering/renderer.h"

#include <cstring>
#include <utility>

namespace AnimationAPP
{

namespace {

constexpr std::uint32_t kBrushStrokeUndoTokenMagic = 0x54534842u; // BSHT
constexpr std::uint32_t kBrushStrokeUndoTokenVersion = 1u;
constexpr std::size_t kBrushStrokeUndoTokenSize =
    sizeof(std::uint32_t) * 2u + sizeof(std::uint64_t) * 2u;

void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

void write_u64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value)
{
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

bool read_u32(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t* out_value)
{
    if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
        return false;
    }
    std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
    return true;
}

bool read_u64(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint64_t* out_value)
{
    if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
        return false;
    }
    std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
    return true;
}

    bool encode_brush_stroke_token(
        std::uint64_t id,
        std::uint64_t generation,
        std::vector<std::uint8_t>* out_payload) {
        if (!out_payload || id == 0u || generation == 0u) {
            return false;
        }
        out_payload->assign(kBrushStrokeUndoTokenSize, 0u);
        write_u32(*out_payload, 0u, kBrushStrokeUndoTokenMagic);
        write_u32(*out_payload, 4u, kBrushStrokeUndoTokenVersion);
        write_u64(*out_payload, 8u, id);
        write_u64(*out_payload, 16u, generation);
        return true;
    }

    bool decode_brush_stroke_token(
        const std::vector<std::uint8_t>& payload,
        std::uint64_t* out_id,
        std::uint64_t* out_generation) {
        if (!out_id || !out_generation || payload.size() != kBrushStrokeUndoTokenSize) {
            return false;
        }
        std::uint32_t magic = 0u;
        std::uint32_t version = 0u;
        if (!read_u32(payload, 0u, &magic) ||
            !read_u32(payload, 4u, &version) ||
            !read_u64(payload, 8u, out_id) ||
            !read_u64(payload, 16u, out_generation)) {
            return false;
        }
        return magic == kBrushStrokeUndoTokenMagic &&
               version == kBrushStrokeUndoTokenVersion &&
               *out_id != 0u &&
               *out_generation != 0u;
    }

    bool raster_layer_contains_drawing(
        const RasterLayer& raster,
        DrawingId drawing_id) {
        if (drawing_id == kInvalidDrawingId) {
            return false;
        }
        for (const ExposureSpan& exposure : raster.exposures) {
            if (exposure.drawing_id == drawing_id) {
                return true;
            }
        }
        return false;
    }

    bool validate_brush_stroke_target(
        ProjectDocument& document,
        const BrushStrokeHistoryEntry& entry,
        Composition** out_composition,
        Layer** out_layer) {
        if (!out_composition || !out_layer) {
            return false;
        }
        *out_composition = nullptr;
        *out_layer = nullptr;
        Composition* composition =
            find_composition_by_id(document, entry.composition_id);
        Layer* layer = composition
            ? find_layer_by_id(*composition, entry.layer_id)
            : nullptr;
        const RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, entry.layer_id)
            : nullptr;
        if (!composition || !layer || !raster ||
            !raster_layer_contains_drawing(*raster, entry.drawing_id) ||
            raster->width != entry.layer_width ||
            raster->height != entry.layer_height) {
            return false;
        }
        *out_composition = composition;
        *out_layer = layer;
        return true;
    }

    bool apply_brush_stroke_history_entry(
        RasterLayerRuntimeState& state,
        const BrushStrokeHistoryEntry& entry,
        bool restore_after) {
        if (!state.tiled_runtime) {
            return false;
        }
        for (const PaintStrokeTileChange& tile : entry.tiles) {
            const bool present = restore_after ? tile.after_present : tile.before_present;
            const Framebuffer* source = restore_after
                ? (tile.after_present ? &tile.after_framebuffer : nullptr)
                : (tile.before_present ? &tile.before_framebuffer : nullptr);
            if (present && (!source || !source->isValid())) {
                return false;
            }
            if (!state.tiled_runtime->restoreTileFromFramebuffer(tile.coord, source)) {
                return false;
            }
        }
        return sync_paint_workspace_from_tiled_runtime(state);
    }

    void release_pending_brush_stroke_entry(
        std::unordered_map<std::uint64_t, BrushStrokeHistoryEntry>& history,
        const std::vector<std::uint8_t>& token)
    {
        if (token.empty()) {
            return;
        }
        std::uint64_t pending_id = 0u;
        std::uint64_t pending_generation = 0u;
        if (!decode_brush_stroke_token(token, &pending_id, &pending_generation)) {
            return;
        }
        auto pending_it = history.find(pending_id);
        if (pending_it != history.end() &&
            pending_it->second.generation == pending_generation) {
            history.erase(pending_it);
        }
    }

} // namespace

    void RendererProjectSession::clearBrushStrokeHistory()
    {
        std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
        m_brushStrokeHistory.clear();
    }

    bool RendererProjectSession::consumeBrushStrokeUndoSnapshot(
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!out_snapshot) {
            return false;
        }
        *out_snapshot = std::move(m_pendingBrushStrokeUndoToken);
        std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
        return true;
    }

    bool RendererProjectSession::captureCommittedBrushStrokeUndo(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::vector<PaintStrokeTileChange>& changes)
    {
        (void)renderer;
        if (changes.empty() || drawing_id == kInvalidDrawingId) {
            release_pending_brush_stroke_entry(
                m_brushStrokeHistory,
                m_pendingBrushStrokeUndoToken);
            std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
            return true;
        }
        const Composition* composition =
            find_composition_by_id(m_projectDocument, composition_id);
        const RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, layer_id)
            : nullptr;
        if (!composition || !raster) {
            return false;
        }
        const BrushSettings& brush_settings = m_brushToolState.settings();

        BrushStrokeHistoryEntry entry;
        entry.id = m_nextBrushStrokeHistoryId++;
        if (m_nextBrushStrokeHistoryId == 0u) {
            m_nextBrushStrokeHistoryId = 1u;
        }
        entry.generation = m_nextBrushStrokeHistoryGeneration++;
        if (m_nextBrushStrokeHistoryGeneration == 0u) {
            m_nextBrushStrokeHistoryGeneration = 1u;
        }
        entry.composition_id = composition_id;
        entry.layer_id = layer_id;
        entry.drawing_id = drawing_id;
        entry.layer_width = raster->width;
        entry.layer_height = raster->height;
        entry.brush_type = static_cast<std::uint32_t>(brush_settings.type);
        entry.label = brush_settings.name;

        std::size_t valid_tile_count = 0u;
        for (const PaintStrokeTileChange& change : changes) {
            if (raster_rect_empty(change.bounds)) {
                continue;
            }
            const RasterIntRect expected_bounds = raster_tile_bounds(
                change.coord,
                static_cast<int>(raster->width),
                static_cast<int>(raster->height));
            if (change.bounds.x != expected_bounds.x ||
                change.bounds.y != expected_bounds.y ||
                change.bounds.width != expected_bounds.width ||
                change.bounds.height != expected_bounds.height) {
                return false;
            }
            if ((change.before_present && !change.before_framebuffer.isValid()) ||
                (change.after_present && !change.after_framebuffer.isValid())) {
                return false;
            }
            ++valid_tile_count;
        }

        if (valid_tile_count == 0u) {
            release_pending_brush_stroke_entry(
                m_brushStrokeHistory,
                m_pendingBrushStrokeUndoToken);
            std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
            return true;
        }
        std::vector<std::uint8_t> token;
        if (!encode_brush_stroke_token(entry.id, entry.generation, &token)) {
            return false;
        }
        entry.tiles.reserve(valid_tile_count);
        for (PaintStrokeTileChange& change : changes) {
            if (raster_rect_empty(change.bounds)) {
                continue;
            }
            entry.tiles.push_back(std::move(change));
        }
        const std::uint64_t entry_id = entry.id;
        release_pending_brush_stroke_entry(
            m_brushStrokeHistory,
            m_pendingBrushStrokeUndoToken);
        m_brushStrokeHistory.emplace(entry_id, std::move(entry));
        m_pendingBrushStrokeUndoToken = std::move(token);
        return true;
    }

    bool RendererProjectSession::undoBrushStroke(Renderer& renderer, const std::vector<std::uint8_t>& snapshot_payload)
    {
        if (!m_hasActiveProject || renderer.m_brushInput.editSession().isDrawing()) {
            return false;
        }
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it == m_brushStrokeHistory.end() ||
            history_it->second.generation != generation ||
            history_it->second.tiles.empty()) {
            return false;
        }
        BrushStrokeHistoryEntry& entry = history_it->second;
        Composition* composition = nullptr;
        Layer* layer = nullptr;
        if (!validate_brush_stroke_target(
                m_projectDocument,
                entry,
                &composition,
                &layer)) {
            return false;
        }
        if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                entry.drawing_id,
                entry.layer_width,
                entry.layer_height)) {
            return false;
        }
        RasterLayerRuntimeState* state =
            m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
        if (!state || !apply_brush_stroke_history_entry(*state, entry, false)) {
            return false;
        }
        markLayerPixelsChanged(*composition, *layer);
        renderer.resetEditPreviewState();
        renderer.invalidateLayerAndParents(entry.composition_id, entry.layer_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::redoBrushStroke(Renderer& renderer, const std::vector<std::uint8_t>& snapshot_payload)
    {
        if (!m_hasActiveProject || renderer.m_brushInput.editSession().isDrawing()) {
            return false;
        }
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it == m_brushStrokeHistory.end() ||
            history_it->second.generation != generation ||
            history_it->second.tiles.empty()) {
            return false;
        }
        BrushStrokeHistoryEntry& entry = history_it->second;
        Composition* composition = nullptr;
        Layer* layer = nullptr;
        if (!validate_brush_stroke_target(
                m_projectDocument,
                entry,
                &composition,
                &layer)) {
            return false;
        }
        if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                entry.drawing_id,
                entry.layer_width,
                entry.layer_height)) {
            return false;
        }
        RasterLayerRuntimeState* state =
            m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
        if (!state || !apply_brush_stroke_history_entry(*state, entry, true)) {
            return false;
        }
        markLayerPixelsChanged(*composition, *layer);
        renderer.resetEditPreviewState();
        renderer.invalidateLayerAndParents(entry.composition_id, entry.layer_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::releaseBrushStrokeUndoSnapshot(
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it != m_brushStrokeHistory.end() &&
            history_it->second.generation == generation) {
            m_brushStrokeHistory.erase(history_it);
        }
        return true;
    }

} // namespace AnimationAPP
