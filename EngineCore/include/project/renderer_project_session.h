#pragma once

#include "project/project_document.h"
#include "rendering/brush_tool_state.h"
#include "rendering/raster_layer_runtime.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace AnimationAPP
{

class Renderer;

struct BrushStrokeHistoryEntry {
    std::uint64_t id = 0u;
    std::uint64_t generation = 0u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t layer_width = 0u;
    std::uint32_t layer_height = 0u;
    std::uint32_t brush_type = 0u;
    std::string label;
    std::vector<PaintStrokeTileChange> tiles;
};

enum class NativeUndoEntryKind : std::uint32_t {
    StructuralTimeline = 1u,
    PixelRuntime = 2u,
};

struct NativeUndoPayloadPixels {
    RasterPayloadDescriptor descriptor;
    std::vector<std::uint8_t> pixels;
};

struct NativeUndoEntry {
    std::uint64_t generation = 0u;
    NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
    ProjectDocument before_document;
    ProjectDocument after_document;
    std::vector<NativeUndoPayloadPixels> before_payloads;
    std::vector<NativeUndoPayloadPixels> after_payloads;
};

class RendererProjectSession {
public:
    RendererProjectSession() = default;
    ~RendererProjectSession();

    RendererProjectSession(const RendererProjectSession&) = delete;
    RendererProjectSession& operator=(const RendererProjectSession&) = delete;

    RendererProjectSession(RendererProjectSession&&) = default;
    RendererProjectSession& operator=(RendererProjectSession&&) = default;

    void shutdown();

    bool hasActiveProject() const { return m_hasActiveProject; }
    ProjectDocument& document() { return m_projectDocument; }
    const ProjectDocument& document() const { return m_projectDocument; }
    RasterLayerRuntimeTable& rasterLayerRuntimes() { return m_rasterLayerRuntimes; }
    const RasterLayerRuntimeTable& rasterLayerRuntimes() const { return m_rasterLayerRuntimes; }
    BrushToolState& brushToolState() { return m_brushToolState; }
    const BrushToolState& brushToolState() const { return m_brushToolState; }

private:
    friend class Renderer;

    RasterLayerRuntimeTable m_rasterLayerRuntimes;
    ProjectDocument m_projectDocument;
    BrushToolState m_brushToolState;
    bool m_hasActiveProject = false;
    std::vector<std::uint8_t> m_pendingBrushStrokeUndoToken;
    std::unordered_map<std::uint64_t, BrushStrokeHistoryEntry> m_brushStrokeHistory;
    std::uint64_t m_nextBrushStrokeHistoryId = 1u;
    std::uint64_t m_nextBrushStrokeHistoryGeneration = 1u;
    std::unordered_map<std::uint64_t, NativeUndoEntry> m_nativeUndoEntries;
    std::uint64_t m_nextNativeUndoEntryId = 1u;
    std::uint64_t m_nextNativeUndoEntryGeneration = 1u;
};

} // namespace AnimationAPP
