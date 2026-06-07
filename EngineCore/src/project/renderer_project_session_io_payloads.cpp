#include "project/renderer_project_session.h"

#include "io/project/project_runtime_payload_io.h"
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
        if (!changed_composition_ids.empty()) {
            renderer.requestCompositionRender();
        }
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
        renderer.requestCompositionRender();
        m_hasActiveProject = true;
        return true;
    }

} // namespace AnimationAPP
