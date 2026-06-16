#include "project/renderer_project_session.h"

#include "io/project/project_runtime_payload_io.h"
#include "project/effect_instance_utils.h"
#include "project/effect_package_index.h"
#include "rendering/renderer.h"

#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace AnimationAPP
{

    namespace {

    bool effect_parameter_value_matches_type(
        const EffectParameterValue& value,
        EffectParameterType type)
    {
        switch (type) {
        case EffectParameterType::Float:
        case EffectParameterType::Angle:
            return std::holds_alternative<float>(value);
        case EffectParameterType::Int:
            return std::holds_alternative<std::int32_t>(value);
        case EffectParameterType::Bool:
            return std::holds_alternative<bool>(value);
        case EffectParameterType::Enum:
            return std::holds_alternative<EffectEnumValue>(value);
        case EffectParameterType::Color:
            return std::holds_alternative<glm::vec4>(value);
        case EffectParameterType::Vec2:
            return std::holds_alternative<glm::vec2>(value);
        case EffectParameterType::Percent:
            return std::holds_alternative<EffectPercentValue>(value);
        }
        return false;
    }

    using EffectParameterIndex =
        std::map<std::string_view, const EffectParameter*, std::less<>>;

    EffectParameterIndex build_effect_parameter_index(const EffectPackage& package)
    {
        EffectParameterIndex index;
        for (const EffectParameterGroup& group : package.parameter_groups) {
            for (const EffectParameter& parameter : group.parameters) {
                index.emplace(parameter.id, &parameter);
            }
        }
        return index;
    }

    bool reconcile_effect_instance(
        const EffectPackageIndex& effect_package_index,
        Effect* effect)
    {
        if (effect == nullptr || effect->effect_id.empty()) {
            return false;
        }

        const EffectPackage* package =
            effect_package_index.find_by_id(effect->effect_id);
        if (package == nullptr) {
            const bool changed =
                effect->time_dependent || effect->samples_previous;
            effect->time_dependent = false;
            effect->samples_previous = false;
            return changed;
        }

        const EffectParameterMap saved_parameters = effect->parameters;
        EffectParameterMap merged_parameters =
            make_default_effect_parameter_map(*package);
        const EffectParameterIndex parameter_index =
            build_effect_parameter_index(*package);
        for (const auto& entry : saved_parameters) {
            const auto parameter_it = parameter_index.find(entry.first);
            if (parameter_it == parameter_index.end()) {
                merged_parameters[entry.first] = entry.second;
                continue;
            }
            if (effect_parameter_value_matches_type(
                    entry.second,
                    parameter_it->second->type)) {
                merged_parameters[entry.first] = entry.second;
            }
        }

        bool changed = false;
        if (!effect_parameter_maps_equal(effect->parameters, merged_parameters)) {
            effect->parameters = std::move(merged_parameters);
            changed = true;
        }
        if (effect->version.empty()) {
            effect->version = package->version;
            changed = true;
        }
        if (effect->package_hash != package->last_known_package_hash) {
            effect->package_hash = package->last_known_package_hash;
            changed = true;
        }
        if (effect->time_dependent != package->time_dependent) {
            effect->time_dependent = package->time_dependent;
            changed = true;
        }
        const bool samples_previous = effect_package_uses_previous_frame(*package);
        if (effect->samples_previous != samples_previous) {
            effect->samples_previous = samples_previous;
            changed = true;
        }
        return changed;
    }

    void reconcile_loaded_effect_instances(
        ProjectDocument& document,
        const EffectPackageIndex& effect_package_index)
    {
        for (Composition& composition : document.compositions) {
            for (Layer& layer : composition.layers) {
                bool layer_changed = false;
                for (Effect& effect : layer.effect_stack.effects) {
                    layer_changed |=
                        reconcile_effect_instance(effect_package_index, &effect);
                }
                if (layer_changed) {
                    ++layer.effect_stack.revision;
                    ++layer.render_revision;
                    ++layer.content_revision;
                    ++composition.render_revision;
                }
            }
        }
    }

    } // namespace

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

    bool RendererProjectSession::loadProjectFromFile(
        Renderer& renderer,
        const std::string& path,
        const EffectPackageIndex& effect_package_index)
    {
        ProjectDocument loaded_document;
        std::vector<LoadedPaintPayload> loaded_payloads;
        if (!load_project_runtime_payloads(
                path,
                &loaded_document,
                &loaded_payloads)) {
            return false;
        }
        reconcile_loaded_effect_instances(
            loaded_document,
            effect_package_index);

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
