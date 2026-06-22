#include "project/renderer_project_session.h"

#include "common/log.h"
#include "common/undo_transport.h"
#include "rendering/renderer.h"

#include <chrono>
#include <utility>

namespace AnimationAPP {
namespace {

constexpr std::uint32_t kUndoEntryTokenMagic = 0x4f444e55u; // UNDO
constexpr std::uint32_t kUndoEntryTokenVersion = 1u;
constexpr std::uint64_t kBrushUndoEntryNamespaceBit = 1ull << 63;

std::uint64_t brush_undo_entry_id(std::uint64_t sequence_id) {
  return kBrushUndoEntryNamespaceBit | sequence_id;
}

bool encode_brush_stroke_undo_token(std::uint64_t id,
                                    std::uint64_t generation,
                                    std::vector<std::uint8_t> *out_payload) {
  return encode_undo_token_with_kind(
      kUndoEntryTokenMagic, kUndoEntryTokenVersion,
      static_cast<std::uint32_t>(NativeUndoEntryKind::BrushStroke), id,
      generation, out_payload);
}

bool decode_brush_stroke_undo_token(
    const std::vector<std::uint8_t> &payload, std::uint64_t *out_id,
    std::uint64_t *out_generation) {
  std::uint32_t raw_kind = 0u;
  if (!decode_undo_token_with_kind(payload, kUndoEntryTokenMagic,
                                   kUndoEntryTokenVersion, &raw_kind, out_id,
                                   out_generation)) {
    return false;
  }
  return static_cast<NativeUndoEntryKind>(raw_kind) ==
         NativeUndoEntryKind::BrushStroke;
}

bool raster_layer_contains_drawing(const RasterLayer &raster,
                                   DrawingId drawing_id) {
  if (drawing_id == kInvalidDrawingId) {
    return false;
  }
  for (const ExposureSpan &exposure : raster.exposures) {
    if (exposure.drawing_id == drawing_id) {
      return true;
    }
  }
  return false;
}

bool validate_brush_stroke_target(ProjectDocument &document,
                                  const BrushStrokeHistoryEntry &entry,
                                  Composition **out_composition,
                                  Layer **out_layer) {
  if (!out_composition || !out_layer) {
    return false;
  }
  *out_composition = nullptr;
  *out_layer = nullptr;
  Composition *composition =
      find_composition_by_id(document, entry.composition_id);
  Layer *layer = composition ? find_layer_by_id(*composition, entry.layer_id)
                             : nullptr;
  const RasterLayer *raster =
      composition ? find_raster_layer_by_layer_id(*composition, entry.layer_id)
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

bool apply_brush_stroke_history_entry(RasterLayerRuntimeState &state,
                                      const BrushStrokeHistoryEntry &entry,
                                      bool restore_after) {
  if (!state.tiled_runtime) {
    return false;
  }
  for (const PaintStrokeTileChange &tile : entry.tiles) {
    const bool present = restore_after ? tile.after_present : tile.before_present;
    const Framebuffer *source =
        restore_after ? (tile.after_present ? &tile.after_framebuffer : nullptr)
                      : (tile.before_present ? &tile.before_framebuffer
                                             : nullptr);
    if (present && (!source || !source->isValid())) {
      return false;
    }
    if (!state.tiled_runtime->restoreTileFromFramebuffer(tile.coord, source)) {
      return false;
    }
  }
  return sync_paint_workspace_from_tiled_runtime(state);
}

std::vector<RasterTileCoord> brush_history_tile_coords(
    const BrushStrokeHistoryEntry &entry) {
  std::vector<RasterTileCoord> coords;
  coords.reserve(entry.tiles.size());
  for (const PaintStrokeTileChange &tile : entry.tiles) {
    coords.push_back(tile.coord);
  }
  return coords;
}

void clear_pending_brush_consumes(
    std::unordered_map<std::uint64_t, RendererUndoEntry> &entries) {
  for (auto &[_, entry] : entries) {
    if (entry.kind == NativeUndoEntryKind::BrushStroke) {
      entry.pending_consume = false;
    }
  }
}

RendererUndoEntry *latest_pending_brush_entry(
    std::unordered_map<std::uint64_t, RendererUndoEntry> &entries) {
  RendererUndoEntry *latest = nullptr;
  for (auto &[_, entry] : entries) {
    if (entry.kind != NativeUndoEntryKind::BrushStroke ||
        !entry.pending_consume) {
      continue;
    }
    if (!latest || entry.generation > latest->generation) {
      latest = &entry;
    }
  }
  return latest;
}

} // namespace

void RendererProjectSession::clearUndoStore() {
  for (auto &[_, entry] : m_undoEntries) {
    if (entry.kind == NativeUndoEntryKind::BrushStroke && entry.stroke) {
      RasterLayerRuntimeState *state =
          m_rasterLayerRuntimes.findByDrawingId(entry.stroke->drawing_id);
      if (state && state->paint_workspace) {
        state->paint_workspace->returnStrokeTileFbos(entry.stroke->tiles);
      }
    }
  }
  m_undoEntries.clear();
}

void RendererProjectSession::evictOldestBrushUndoEntry() {
  // Cap brush-stroke undo history so the per-stroke BrushStrokeUndoTile
  // FBO snapshots do not accumulate forever when the host never calls
  // releaseBrushStrokeUndoSnapshot. The pending entry (the one just
  // captured) is always preserved so consume/undo/redo of the current
  // stroke continues to work; only already-consumed, older entries are
  // eligible for eviction. Eviction returns the FBO snapshots to the
  // per-runtime pool via PaintLayerRuntime::returnStrokeTileFbos.
  constexpr std::size_t kMaxBrushUndoEntries = 64u;
  if (m_undoEntries.size() <= kMaxBrushUndoEntries) {
    return;
  }
  auto oldest_it = m_undoEntries.end();
  for (auto it = m_undoEntries.begin(); it != m_undoEntries.end(); ++it) {
    if (it->second.kind != NativeUndoEntryKind::BrushStroke) {
      continue;
    }
    if (it->second.pending_consume) {
      continue;
    }
    if (oldest_it == m_undoEntries.end() ||
        it->second.generation < oldest_it->second.generation) {
      oldest_it = it;
    }
  }
  if (oldest_it == m_undoEntries.end()) {
    return;
  }
  if (oldest_it->second.stroke) {
    RasterLayerRuntimeState *state =
        m_rasterLayerRuntimes.findByDrawingId(oldest_it->second.stroke->drawing_id);
    if (state && state->paint_workspace) {
      state->paint_workspace->returnStrokeTileFbos(oldest_it->second.stroke->tiles);
    }
  }
  m_undoEntries.erase(oldest_it);
}

bool RendererProjectSession::consumeBrushStrokeUndoSnapshot(
    std::vector<std::uint8_t> *out_snapshot) {
  if (!out_snapshot) {
    return false;
  }
  out_snapshot->clear();
  RendererUndoEntry *entry = latest_pending_brush_entry(m_undoEntries);
  if (!entry) {
    return true;
  }
  if (!encode_brush_stroke_undo_token(entry->id, entry->generation,
                                      out_snapshot)) {
    return false;
  }
  entry->pending_consume = false;
  return true;
}

bool RendererProjectSession::captureCommittedBrushStrokeUndo(
    Renderer &renderer, std::uint32_t composition_id, std::uint32_t layer_id,
    DrawingId drawing_id, std::vector<PaintStrokeTileChange> &changes) {
  (void)renderer;
  if (changes.empty() || drawing_id == kInvalidDrawingId) {
    return true;
  }
  const Composition *composition =
      find_composition_by_id(m_projectDocument, composition_id);
  const RasterLayer *raster =
      composition ? find_raster_layer_by_layer_id(*composition, layer_id)
                  : nullptr;
  if (!composition || !raster) {
    return false;
  }
  const BrushSettings &brush_settings = m_brushToolState.settings();

  BrushStrokeHistoryEntry stroke;
  stroke.id = brush_undo_entry_id(m_nextUndoEntryId++);
  if (m_nextUndoEntryId == 0u ||
      m_nextUndoEntryId >= kBrushUndoEntryNamespaceBit) {
    m_nextUndoEntryId = 1u;
  }
  stroke.generation = m_nextUndoEntryGeneration++;
  if (m_nextUndoEntryGeneration == 0u) {
    m_nextUndoEntryGeneration = 1u;
  }
  stroke.composition_id = composition_id;
  stroke.layer_id = layer_id;
  stroke.drawing_id = drawing_id;
  stroke.layer_width = raster->width;
  stroke.layer_height = raster->height;
  stroke.brush_type = static_cast<std::uint32_t>(brush_settings.type);
  stroke.label = brush_settings.name;

  std::size_t valid_tile_count = 0u;
  for (const PaintStrokeTileChange &change : changes) {
    if (raster_rect_empty(change.bounds)) {
      continue;
    }
    const RasterIntRect expected_bounds =
        raster_tile_bounds(change.coord, static_cast<int>(raster->width),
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
    return true;
  }
  stroke.tiles.reserve(valid_tile_count);
  for (PaintStrokeTileChange &change : changes) {
    if (raster_rect_empty(change.bounds)) {
      continue;
    }
    stroke.tiles.push_back(std::move(change));
  }

  clear_pending_brush_consumes(m_undoEntries);
  RendererUndoEntry undo_entry;
  undo_entry.id = stroke.id;
  undo_entry.generation = stroke.generation;
  undo_entry.kind = NativeUndoEntryKind::BrushStroke;
  undo_entry.label = stroke.label;
  undo_entry.pending_consume = true;
  undo_entry.stroke = std::move(stroke);
  m_undoEntries[undo_entry.id] = std::move(undo_entry);
  const auto t_evict_begin = std::chrono::steady_clock::now();
  evictOldestBrushUndoEntry();
  const auto t_evict_end = std::chrono::steady_clock::now();
  ENGINE_LOG(
      "[brush.t] captureCommittedBrushStrokeUndo step=evict_oldest elapsed_ms=%.3f undo_map_size=%zu",
      std::chrono::duration<double, std::milli>(t_evict_end - t_evict_begin).count(),
      m_undoEntries.size());
  return true;
}

bool RendererProjectSession::undoBrushStroke(
    Renderer &renderer, const std::vector<std::uint8_t> &snapshot_payload) {
  if (!m_hasActiveProject || renderer.m_brushInput.editSession().isDrawing()) {
    return false;
  }
  std::uint64_t id = 0u;
  std::uint64_t generation = 0u;
  if (!decode_brush_stroke_undo_token(snapshot_payload, &id, &generation)) {
    return false;
  }
  auto history_it = m_undoEntries.find(id);
  if (history_it == m_undoEntries.end() ||
      history_it->second.generation != generation ||
      history_it->second.kind != NativeUndoEntryKind::BrushStroke ||
      !history_it->second.stroke ||
      history_it->second.stroke->tiles.empty()) {
    return false;
  }
  BrushStrokeHistoryEntry &entry = *history_it->second.stroke;
  Composition *composition = nullptr;
  Layer *layer = nullptr;
  if (!validate_brush_stroke_target(m_projectDocument, entry, &composition,
                                    &layer)) {
    return false;
  }
  if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
          entry.drawing_id, entry.layer_width, entry.layer_height)) {
    return false;
  }
  RasterLayerRuntimeState *state =
      m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
  if (!state || !apply_brush_stroke_history_entry(*state, entry, false)) {
    return false;
  }
  if (!this->syncRuntimePayloadTilesToSessionStore(
          entry.drawing_id,
          entry.layer_width,
          entry.layer_height,
          brush_history_tile_coords(entry))) {
    return false;
  }
  markLayerPixelsChanged(*composition, *layer);
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::redoBrushStroke(
    Renderer &renderer, const std::vector<std::uint8_t> &snapshot_payload) {
  if (!m_hasActiveProject || renderer.m_brushInput.editSession().isDrawing()) {
    return false;
  }
  std::uint64_t id = 0u;
  std::uint64_t generation = 0u;
  if (!decode_brush_stroke_undo_token(snapshot_payload, &id, &generation)) {
    return false;
  }
  auto history_it = m_undoEntries.find(id);
  if (history_it == m_undoEntries.end() ||
      history_it->second.generation != generation ||
      history_it->second.kind != NativeUndoEntryKind::BrushStroke ||
      !history_it->second.stroke ||
      history_it->second.stroke->tiles.empty()) {
    return false;
  }
  BrushStrokeHistoryEntry &entry = *history_it->second.stroke;
  Composition *composition = nullptr;
  Layer *layer = nullptr;
  if (!validate_brush_stroke_target(m_projectDocument, entry, &composition,
                                    &layer)) {
    return false;
  }
  if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
          entry.drawing_id, entry.layer_width, entry.layer_height)) {
    return false;
  }
  RasterLayerRuntimeState *state =
      m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
  if (!state || !apply_brush_stroke_history_entry(*state, entry, true)) {
    return false;
  }
  if (!this->syncRuntimePayloadTilesToSessionStore(
          entry.drawing_id,
          entry.layer_width,
          entry.layer_height,
          brush_history_tile_coords(entry))) {
    return false;
  }
  markLayerPixelsChanged(*composition, *layer);
  renderer.resetEditPreviewState();
  renderer.requestCompositionRender();
  return true;
}

bool RendererProjectSession::releaseBrushStrokeUndoSnapshot(
    const std::vector<std::uint8_t> &snapshot_payload) {
  std::uint64_t id = 0u;
  std::uint64_t generation = 0u;
  if (!decode_brush_stroke_undo_token(snapshot_payload, &id, &generation)) {
    return false;
  }
  auto history_it = m_undoEntries.find(id);
  if (history_it != m_undoEntries.end() &&
      history_it->second.generation == generation &&
      history_it->second.kind == NativeUndoEntryKind::BrushStroke) {
    if (history_it->second.stroke) {
      RasterLayerRuntimeState *state =
          m_rasterLayerRuntimes.findByDrawingId(history_it->second.stroke->drawing_id);
      if (state && state->paint_workspace) {
        state->paint_workspace->returnStrokeTileFbos(history_it->second.stroke->tiles);
      }
    }
    m_undoEntries.erase(history_it);
  }
  return true;
}

} // namespace AnimationAPP
