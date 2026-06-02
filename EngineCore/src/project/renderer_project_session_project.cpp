#include "project/renderer_project_session.h"

#include "rendering/renderer.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace AnimationAPP
{

    void RendererProjectSession::SessionRestorePoint::restore(
        RendererProjectSession& session,
        Renderer& renderer) &&
    {
        session.m_projectDocument = std::move(document);
        session.m_rasterLayerRuntimes = std::move(runtimes);
        renderer.m_brushInput.editSession() = std::move(edit_session);
        if (content_dirty) {
            renderer.m_contentDirty = true;
        } else {
            renderer.m_contentDirty = false;
        }
    }

    bool RendererProjectSession::rebuildRuntimeViewForDocument(
        Renderer& renderer,
        RasterLayerRuntimeTable* transfer_source)
    {
        RasterLayerRuntimeTable rebuilt_runtimes;
        if (!rebuilt_runtimes.rebuild(m_projectDocument)) {
            return false;
        }
        if (transfer_source) {
            rebuilt_runtimes.transferMatchingRuntimesFrom(*transfer_source);
        }
        m_rasterLayerRuntimes = std::move(rebuilt_runtimes);

        Composition* active_composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!active_composition || active_composition->active_layer_id == 0u) {
            return true;
        }
        return renderer.ensureActivePaintLayerRuntimeForEdit();
    }

    bool RendererProjectSession::finalizeCommittedBrushStroke(
        Renderer& renderer,
        PaintLayerRuntime& active_runtime)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }
        Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
        if (!layer) {
            return false;
        }

        DrawingId committed_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                m_projectDocument,
                &committed_drawing_id)) {
            return false;
        }

        if (!active_runtime.usesBoundedWorkspace()) {
            if (RasterLayerRuntimeState* active_state =
                    m_rasterLayerRuntimes.activeState(m_projectDocument)) {
                if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                    return false;
                }
            }
        }

        std::vector<PaintStrokeTileChange>& stroke_changes =
            active_runtime.committedStrokeTileChanges();
        if (!captureCommittedBrushStrokeUndo(
                renderer,
                m_projectDocument.active_composition_id,
                composition->active_layer_id,
                committed_drawing_id,
                stroke_changes)) {
            return false;
        }
        active_runtime.clearCommittedStrokeTileChanges();

        markLayerPixelsChanged(*composition, *layer);
        renderer.m_frameCacheInvalidator.invalidateLayerAndParents(composition->id, layer->id);
        renderer.requestFrame();
        return true;
    }

    void RendererProjectSession::markLayerPixelsChanged(
        Composition& composition,
        Layer& layer)
    {
        ++layer.render_revision;
        ++layer.content_revision;
        ++composition.render_revision;
    }

    void RendererProjectSession::markTimelineStructureChanged(
        Composition& composition)
    {
        ++composition.render_revision;
        ++composition.structure_revision;
    }

    bool RendererProjectSession::createProject(Renderer& renderer, const CompositionCreateParams& settings)
    {
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        ProjectDocument document = make_project_document(settings);
        if (document.compositions.empty()) {
            return false;
        }

        Composition& composition = document.compositions[0];
        composition.onion_skin.enabled = false;
        for (Layer& layer : composition.layers) {
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
                continue;
            }
            if (raster->width == 0u || raster->height == 0u) {
                return false;
            }
        }

        RasterLayerRuntimeTable runtimes;
        if (!runtimes.rebuild(document)) {
            return false;
        }
        if (composition.active_layer_id != 0u &&
            !runtimes.ensureActive(document, &m_brushToolState)) {
            return false;
        }

        m_projectDocument = std::move(document);
        m_rasterLayerRuntimes = std::move(runtimes);
        clearBrushStrokeHistory();
        clearNativeUndoStore();
        renderer.resetEditPreviewState();
        renderer.requestFrame();
        m_hasActiveProject = true;
        renderer.m_frameCache.invalidateAll();
        return true;
    }







    bool RendererProjectSession::updateCompositionSettings(Renderer& renderer, 
        std::uint32_t composition_id,
        const CompositionCreateParams& settings)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        const bool size_changed =
            composition->width != settings.width ||
            composition->height != settings.height;
        const bool duration_changed =
            composition->duration_frames != settings.duration_frames;
        const bool background_changed =
            composition->bg_rgba != settings.bg_rgba;
        const bool fps_changed =
            composition->fps_num != settings.fps_num ||
            composition->fps_den != settings.fps_den;
        if (!size_changed &&
            !duration_changed &&
            !background_changed &&
            !fps_changed) {
            return true;
        }
        if (size_changed &&
            std::any_of(
                composition->layers.begin(),
                composition->layers.end(),
                [](const Layer& layer) { return raster_content(layer) != nullptr; })) {
            return false;
        }

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };

        composition->width = settings.width;
        composition->height = settings.height;
        composition->fps_num = settings.fps_num;
        composition->fps_den = settings.fps_den;
        composition->duration_frames = settings.duration_frames;
        composition->bg_rgba = settings.bg_rgba;
        if (composition->active_frame.to_frame_units() < 0 ||
            composition->active_frame.to_frame_units() >=
                static_cast<std::int64_t>(settings.duration_frames) *
                    static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
            composition->active_frame =
                FrameTime{static_cast<std::int64_t>(settings.duration_frames - 1u)};
        }

        const std::int64_t end_frame =
            static_cast<std::int64_t>(settings.duration_frames);
        for (Layer& layer : composition->layers) {
            if (duration_changed) {
                if (layer.frame_range.start_frame >= end_frame) {
                    layer.frame_range.start_frame = end_frame - 1;
                }
                if (layer.frame_range.end_frame_exclusive > end_frame ||
                    layer.frame_range.end_frame_exclusive <=
                        layer.frame_range.start_frame) {
                    layer.frame_range.end_frame_exclusive = end_frame;
                }
            }
            if (duration_changed || background_changed || fps_changed) {
                ++layer.render_revision;
            }
            if (duration_changed || size_changed) {
                ++layer.transform_revision;
            }
        }

        if (duration_changed) {
            for (Layer& layer : composition->layers) {
                RasterLayer* canonical = raster_content(layer);
                if (!canonical) {
                    continue;
                }
                std::size_t write_index = 0u;
                for (std::size_t read_index = 0u;
                     read_index < canonical->exposures.size();
                     ++read_index) {
                    ExposureSpan exposure = canonical->exposures[read_index];
                    if (exposure.start >= 0 && exposure.start < end_frame) {
                        const FrameIndex clamped_end =
                            std::min<FrameIndex>(
                                exposure.start + exposure.length,
                                end_frame);
                        exposure.length = clamped_end - exposure.start;
                        if (exposure.length > 0) {
                            canonical->exposures[write_index++] = exposure;
                        }
                    }
                }
                canonical->exposures.resize(write_index);
            }
        }

        if (size_changed || duration_changed || fps_changed) {
            markTimelineStructureChanged(*composition);
        } else if (background_changed) {
            ++composition->render_revision;
        }

        if (duration_changed &&
            std::any_of(
                composition->layers.begin(),
                composition->layers.end(),
                [](const Layer& layer) { return raster_content(layer) != nullptr; })) {
            if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }

            composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (!composition) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
            for (const Layer& layer : composition->layers) {
                const RasterLayer* canonical = raster_content(layer);
                if (!canonical) {
                    continue;
                }
                for (const ExposureSpan& exposure :
                     canonical->exposures) {
                    if (exposure.drawing_id == kInvalidDrawingId) {
                        continue;
                    }
                    const RasterLayerRuntimeKey exposure_key{
                        composition->id,
                        layer.id,
                        exposure.drawing_id,
                    };
                    if (!m_rasterLayerRuntimes.ensureDrawingRuntime(
                            exposure_key,
                            canonical->width,
                            canonical->height,
                            &m_brushToolState)) {
                        std::move(restore_point).restore(*this, renderer);
                        return false;
                    }
                }
            }

            if (m_projectDocument.active_composition_id == composition_id &&
                composition->active_layer_id != 0u &&
                !renderer.ensureActivePaintLayerRuntime()) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
        } else {
            m_rasterLayerRuntimes = std::move(restore_point.runtimes);
        }

        renderer.resetEditPreviewState();
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::createComposition(Renderer& renderer, 
        const CompositionCreateParams& params,
        std::uint32_t* out_composition_id)
    {
        if (!m_hasActiveProject || !out_composition_id) {
            return false;
        }
        Composition* composition = AnimationAPP::create_composition(
            m_projectDocument,
            params);
        if (!composition) {
            return false;
        }
        *out_composition_id = composition->id;
        renderer.m_frameCache.invalidateAll();
        return true;
    }

    bool RendererProjectSession::setDefaultComposition(Renderer& renderer, std::uint32_t composition_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (m_projectDocument.default_composition_id == composition_id) {
            return true;
        }
        if (!AnimationAPP::set_default_composition(
                m_projectDocument,
                composition_id)) {
            return false;
        }
        renderer.requestFrame();
        renderer.m_frameCache.invalidateAll();
        return true;
    }

    bool RendererProjectSession::renameComposition(
        std::uint32_t composition_id,
        const std::string& name)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::rename_composition(
            m_projectDocument,
            composition_id,
            name);
    }

    bool RendererProjectSession::deleteComposition(Renderer& renderer, std::uint32_t composition_id)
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

        if (!AnimationAPP::delete_composition(m_projectDocument, composition_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        renderer.resetEditPreviewState();
        renderer.m_frameCache.invalidateAll();
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::createRasterLayer(Renderer& renderer, 
        std::uint32_t composition_id,
        ExposureCreationMode creation_mode,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };
        Layer* layer = AnimationAPP::create_raster_layer(
            m_projectDocument,
            composition_id,
            creation_mode,
            label_slot);
        if (!layer) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition || !raster_content(*layer)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        *out_layer_id = layer->id;
        renderer.m_frameCache.invalidateComposition(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::createCompositionLayer(Renderer& renderer, 
        std::uint32_t parent_composition_id,
        std::uint32_t source_composition_id,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        Layer* layer = AnimationAPP::create_composition_layer(
            m_projectDocument,
            parent_composition_id,
            source_composition_id,
            label_slot);
        if (!layer) {
            return false;
        }
        *out_layer_id = layer->id;
        renderer.m_frameCache.invalidateComposition(parent_composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::precomposeLayers(Renderer& renderer, 
        std::uint32_t parent_composition_id,
        const std::uint32_t* layer_ids,
        std::size_t layer_count,
        const std::string& name,
        std::uint32_t label_slot,
        std::uint32_t* out_composition_id,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_composition_id || !out_layer_id) {
            return false;
        }
        *out_composition_id = 0u;
        *out_layer_id = 0u;

        SessionRestorePoint restore_point{
            m_projectDocument,
            std::move(m_rasterLayerRuntimes),
            std::move(renderer.m_brushInput.editSession()),
            renderer.m_contentDirty,
        };

        PrecomposeLayersResult precompose_result;
        if (!AnimationAPP::precompose_layers(
                m_projectDocument,
                parent_composition_id,
                layer_ids,
                layer_count,
                name,
                &precompose_result,
                label_slot)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        for (const RasterRuntimeRemap& remap :
             precompose_result.raster_runtime_remaps) {
            if (!m_rasterLayerRuntimes.transferRuntimeFrom(
                    restore_point.runtimes,
                    RasterLayerRuntimeKey{
                        remap.old_composition_id,
                        remap.old_layer_id,
                        remap.old_drawing_id,
                    },
                    RasterLayerRuntimeKey{
                        remap.new_composition_id,
                        remap.new_layer_id,
                        remap.new_drawing_id,
                    })) {
                std::move(restore_point).restore(*this, renderer);
                return false;
            }
        }

        renderer.resetEditPreviewState();
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(parent_composition_id);
        renderer.m_frameCache.invalidateComposition(precompose_result.composition_id);
        renderer.requestFrame();

        *out_composition_id = precompose_result.composition_id;
        *out_layer_id = precompose_result.layer_id;
        return true;
    }

    bool RendererProjectSession::setActiveComposition(Renderer& renderer, std::uint32_t composition_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        Layer* active_layer = nullptr;
        if (composition->active_layer_id != 0u) {
            Layer* remembered_layer =
                find_layer_by_id(*composition, composition->active_layer_id);
            if (remembered_layer && remembered_layer->kind == LayerKind::Raster) {
                active_layer = remembered_layer;
            }
        }
        if (!active_layer) {
            for (Layer& layer : composition->layers) {
                if (layer.kind == LayerKind::Raster) {
                    active_layer = &layer;
                    break;
                }
            }
        }
        const std::uint32_t previous_composition_id =
            m_projectDocument.active_composition_id;
        m_projectDocument.active_composition_id = composition_id;
        const std::uint32_t previous_layer_id = composition->active_layer_id;
        composition->active_layer_id = active_layer ? active_layer->id : 0u;
        if (active_layer &&
            active_layer->visible &&
            !active_layer->locked &&
            !renderer.ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        renderer.resetEditPreviewState();
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setActiveLayer(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        Layer* layer = (composition && layer_id != 0u)
            ? find_layer_by_id(*composition, layer_id)
            : nullptr;
        if (!m_hasActiveProject || !composition) {
            return false;
        }
        if (layer_id != 0u && !layer) {
            return false;
        }

        const std::uint32_t previous_composition_id =
            m_projectDocument.active_composition_id;
        const std::uint32_t previous_layer_id = composition->active_layer_id;
        m_projectDocument.active_composition_id = composition_id;
        composition->active_layer_id = layer_id;

        if (layer &&
            raster_content(*layer) &&
            layer->visible &&
            !layer->locked &&
            !renderer.ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        renderer.resetEditPreviewState();
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::renameLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const std::string& name)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::rename_layer(
            m_projectDocument,
            composition_id,
            layer_id,
            name);
    }

    bool RendererProjectSession::setLayerLabelSlot(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t label_slot)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::set_layer_label_slot(
            m_projectDocument,
            composition_id,
            layer_id,
            label_slot);
    }

    bool RendererProjectSession::setLayerVisible(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        bool visible)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_visible(
                m_projectDocument,
                composition_id,
                layer_id,
                visible)) {
            return false;
        }
        if (!visible &&
            m_projectDocument.active_composition_id == composition_id) {
            Composition* composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (composition && composition->active_layer_id == layer_id) {
                renderer.resetEditPreviewState();
            }
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setLayerFrameRange(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameRange frame_range)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_frame_range(
                m_projectDocument,
                composition_id,
                layer_id,
                frame_range)) {
            return false;
        }
        if (m_projectDocument.active_composition_id == composition_id) {
            Composition* composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (composition && composition->active_layer_id == layer_id) {
                renderer.resetEditPreviewState();
            }
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setLayerProperties(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const LayerTransform& transform,
        float opacity)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_properties(
                m_projectDocument,
                composition_id,
                layer_id,
                transform,
                opacity)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::togglePropertyAnimation(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::toggle_layer_property_animation(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setPropertyKeyframe(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index,
        FrameTime frame,
        float value)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_property_keyframe(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index,
                frame,
                value)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::deletePropertyKeyframes(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index,
        const FrameTime* frames,
        std::size_t frame_count)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::delete_layer_property_keyframes(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index,
                frames,
                frame_count)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::movePropertyKeyframes(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index,
        const FrameTime* frames,
        std::size_t frame_count,
        FrameTime frame_delta)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::move_layer_property_keyframes(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index,
                frames,
                frame_count,
                frame_delta)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setPropertyKeyframeInterpolation(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index,
        const FrameTime* frames,
        std::size_t frame_count,
        AnimationInterpolationMode interpolation)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_property_keyframe_interpolation(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index,
                frames,
                frame_count,
                interpolation)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::setPropertyKeyframeTangents(
        Renderer& renderer,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        PropertyDomain domain,
        std::uint32_t slot_index,
        std::uint32_t component_index,
        const FrameTime* frames,
        std::size_t frame_count,
        AnimationTangentMode in_tangent_mode,
        AnimationTangentMode out_tangent_mode,
        float in_tangent_slope,
        float out_tangent_slope)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_property_keyframe_tangents(
                m_projectDocument,
                composition_id,
                layer_id,
                domain,
                slot_index,
                component_index,
                frames,
                frame_count,
                in_tangent_mode,
                out_tangent_mode,
                in_tangent_slope,
                out_tangent_slope)) {
            return false;
        }
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

    bool RendererProjectSession::deleteLayer(Renderer& renderer, 
        std::uint32_t composition_id,
        std::uint32_t layer_id)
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

        if (!AnimationAPP::delete_layer(
                m_projectDocument,
                composition_id,
                layer_id)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        if (!rebuildRuntimeViewForDocument(renderer, &restore_point.runtimes)) {
            std::move(restore_point).restore(*this, renderer);
            return false;
        }

        renderer.resetEditPreviewState();
        renderer.m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
        renderer.requestFrame();
        return true;
    }

} // namespace AnimationAPP
