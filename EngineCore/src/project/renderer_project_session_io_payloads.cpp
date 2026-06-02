#include "project/renderer_project_session.h"

#include "io/media_decoder.h"
#include "io/project_runtime_payload_io.h"
#include "rendering/render_target_utils.h"
#include "rendering/renderer.h"

#include <utility>

namespace AnimationAPP
{

    bool RendererProjectSession::getRasterPayloadLibrary(
        std::vector<RasterPayloadDescriptor>* out_payloads) const
    {
        if (!m_hasActiveProject || !out_payloads) {
            return false;
        }
        return collect_raster_payload_descriptors(m_projectDocument, out_payloads);
    }

    bool RendererProjectSession::deleteRasterPayloadReferences(Renderer& renderer, DrawingId drawing_id)
    {
        if (!m_hasActiveProject || drawing_id == kInvalidDrawingId) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };
        std::vector<std::uint32_t> changed_composition_ids;
        if (!AnimationAPP::delete_raster_payload_references(
                m_projectDocument,
                drawing_id,
                &changed_composition_ids)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        for (const std::uint32_t composition_id : changed_composition_ids) {
            renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        }
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::deleteUnusedRasterPayloads(Renderer& renderer)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };
        std::vector<DrawingId> deleted_payloads;
        if (!AnimationAPP::delete_unused_raster_payloads(
                m_projectDocument,
                &deleted_payloads)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        if (deleted_payloads.empty()) {
            std::move(restore_point).restore(*this, renderer);
            return true;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::saveProjectToFile(const std::string& path)
    {
        return save_project_runtime_payloads(
            m_projectDocument,
            m_rasterLayerRuntimes,
            path);
    }

    bool RendererProjectSession::loadProjectFromFile(Renderer& renderer, const std::string& path)
    {
        ProjectDocument loaded_document;
        std::vector<LoadedPaintPayload> loaded_payloads;
        if (!load_project_runtime_payloads(
                path,
                &loaded_document,
                &loaded_payloads)) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };

        m_projectDocument = std::move(loaded_document);
        if (!find_default_composition(m_projectDocument) ||
            !find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }
        m_rasterLayerRuntimes.clear();
        renderer.resetEditPreviewState();
        renderer.m_contentDirty = true;

        if (!import_project_runtime_payloads(
                m_projectDocument,
                m_rasterLayerRuntimes,
                loaded_payloads) ||
            !renderer.ensureActivePaintLayerRuntime()) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        clearBrushStrokeHistory();
        clearNativeUndoStore();
        renderer.m_frameCache.invalidateAll();
        renderer.requestFrame();
        m_hasActiveProject = true;
        return true;
    }

    bool RendererProjectSession::importImageToActiveRasterLayer(Renderer& renderer, 
        const char* path,
        bool fit_to_layer_bounds)
    {
        if (!import_png_to_active_paint_payload(
                m_projectDocument,
                m_rasterLayerRuntimes,
                path,
                fit_to_layer_bounds)) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        Layer* layer = composition
            ? find_layer_by_id(*composition, composition->active_layer_id)
            : nullptr;
        if (!composition || !layer) {
            return false;
        }
        markLayerPixelsChanged(*composition, *layer);
        renderer.m_frameCacheInvalidator.invalidateLayerAndParents(composition->id, layer->id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::saveActiveRasterLayerToFile(const std::string& path)
    {
        if (!m_rasterLayerRuntimes.ensureActive(m_projectDocument, &m_brushToolState)) {
            return false;
        }
        RasterLayerRuntimeState* active_state =
            m_rasterLayerRuntimes.activeState(m_projectDocument);
        if (!active_state || active_state->width == 0u || active_state->height == 0u) {
            return false;
        }
        ImageRgba8 image;
        image.width = static_cast<int>(active_state->width);
        image.height = static_cast<int>(active_state->height);
        if (!export_raster_runtime_srgb_rgba8(*active_state, &image.pixels)) {
            return false;
        }
        return write_image_rgba8(path.c_str(), image);
    }

    bool RendererProjectSession::loadActiveRasterLayerFromFile(Renderer& renderer, const std::string& path)
    {
        if (!m_rasterLayerRuntimes.ensureActive(m_projectDocument, &m_brushToolState)) {
            return false;
        }
        RasterLayerRuntimeState* active_state =
            m_rasterLayerRuntimes.activeState(m_projectDocument);
        if (!active_state || active_state->width == 0u || active_state->height == 0u) {
            return false;
        }
        ImageRgba8 image;
        if (!read_image_rgba8(path.c_str(), &image) ||
            image.width != static_cast<int>(active_state->width) ||
            image.height != static_cast<int>(active_state->height)) {
            return false;
        }
        if (!import_raster_runtime_srgb_rgba8(
                *active_state,
                image.pixels.data(),
                image.width,
                image.height,
                true)) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        Layer* layer = composition
            ? find_layer_by_id(*composition, composition->active_layer_id)
            : nullptr;
        if (!composition || !layer) {
            return false;
        }
        markLayerPixelsChanged(*composition, *layer);
        renderer.m_frameCacheInvalidator.invalidateLayerAndParents(composition->id, layer->id);
        renderer.requestFrame();
        return true;
    }

} // namespace AnimationAPP

