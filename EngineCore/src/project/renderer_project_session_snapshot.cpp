#include "project/renderer_project_session.h"
#include "assets/asset_resolver.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace AnimationAPP
{

    namespace
    {
        void fill_media_resolution_flags(
            const MediaLayerContent& content,
            std::uint32_t* out_resolved,
            std::uint32_t* out_missing)
        {
            if (out_resolved) {
                *out_resolved = 0u;
            }
            if (out_missing) {
                *out_missing = 0u;
            }

            if (content.primary_uri.empty()) {
                if (out_missing) {
                    *out_missing = 1u;
                }
                return;
            }

            const AssetURI uri = AssetURI::parse(content.primary_uri);
            if (!uri.isValid()) {
                if (out_missing) {
                    *out_missing = 1u;
                }
                return;
            }

            AssetResolver& resolver = AssetResolver::instance();
            if (uri.isLocal()) {
                const AssetFileRevision revision = resolver.sourceFileRevision(uri);
                if (revision.valid) {
                    if (out_resolved) {
                        *out_resolved = 1u;
                    }
                } else if (out_missing) {
                    *out_missing = 1u;
                }
                return;
            }

            if (!resolver.resolve(uri).empty() && out_resolved) {
                *out_resolved = 1u;
            }
        }

        bool media_content_is_missing(const MediaLayerContent& content)
        {
            std::uint32_t resolved = 0u;
            std::uint32_t missing = 0u;
            fill_media_resolution_flags(content, &resolved, &missing);
            return missing != 0u && resolved == 0u;
        }

        const ImportedMediaSource* find_imported_source(
            const ProjectDocument& document,
            std::uint64_t source_id)
        {
            for (const ImportedMediaSource& source : document.imported_media) {
                if (source.source_id == source_id) {
                    return &source;
                }
            }
            return nullptr;
        }

        std::uint32_t audio_layer_duration_frames(
            const ProjectDocument& document,
            const Composition& composition,
            const AudioLayerContent& content)
        {
            const ImportedMediaSource* source =
                find_imported_source(document, content.imported_source_id);
            if (!source || source->audio_sample_rate == 0u) {
                return 0u;
            }

            double duration_seconds = source->audio_duration_seconds;
            if (content.source_length_samples > 0) {
                duration_seconds =
                    static_cast<double>(content.source_length_samples) /
                    static_cast<double>(source->audio_sample_rate);
            }
            const double fps = composition_fps(composition);
            const double frames = duration_seconds * fps;
            if (!std::isfinite(frames) || frames <= 0.0) {
                return source->default_layer_duration_frames;
            }
            return (std::max)(
                1u,
                static_cast<std::uint32_t>(std::ceil(frames)));
        }

        std::uint32_t media_layer_duration_frames(
            const Composition& composition,
            const MediaLayerContent& content)
        {
            if (content.source_type == MediaSourceType::StaticImage) {
                return (std::max)(1u, composition.duration_frames);
            }

            const double playback_rate = content.playback_rate > 0.0f
                                             ? static_cast<double>(
                                                   content.playback_rate)
                                             : 1.0;
            const double comp_fps = composition_fps(composition);
            const std::uint32_t source_frames = static_cast<std::uint32_t>(
                content.source_out_frame_exclusive > content.source_in_frame
                    ? content.source_out_frame_exclusive -
                          content.source_in_frame
                    : 0u);
            double layer_frames = static_cast<double>(source_frames);

            switch (content.timing_mode) {
            case MediaTimingMode::PreserveSourceTiming: {
                if (comp_fps > 0.0 &&
                    content.source_out_seconds >
                        content.source_in_seconds) {
                    layer_frames =
                        ((content.source_out_seconds -
                          content.source_in_seconds) /
                         playback_rate) *
                        comp_fps;
                }
                break;
            }
            case MediaTimingMode::InterpretAsFps: {
                if (comp_fps > 0.0 && content.interpret_fps_num > 0u &&
                    content.interpret_fps_den > 0u) {
                    const double interpret_fps =
                        static_cast<double>(content.interpret_fps_num) /
                        static_cast<double>(content.interpret_fps_den);
                    if (interpret_fps > 0.0) {
                        layer_frames =
                            (static_cast<double>(source_frames) /
                             playback_rate) *
                            (comp_fps / interpret_fps);
                    }
                }
                break;
            }
            case MediaTimingMode::UseCompositionFps:
            case MediaTimingMode::StretchToLayerRange:
            default:
                layer_frames =
                    static_cast<double>(source_frames) / playback_rate;
                break;
            }

            if (!std::isfinite(layer_frames) || layer_frames <= 0.0) {
                return 1u;
            }
            return (std::max)(
                1u,
                static_cast<std::uint32_t>(std::ceil(layer_frames)));
        }

    } // namespace

    bool RendererProjectSession::getProjectSnapshot(
        EngineProjectSnapshot* out_snapshot,
        EngineCompositionSummary* out_compositions,
        std::uint32_t composition_capacity) const
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        if (!out_compositions && composition_capacity != 0u) {
            return false;
        }
        if (out_compositions &&
            composition_capacity < m_projectDocument.compositions.size()) {
            return false;
        }

        EngineProjectSnapshot snapshot =
            engine_project_snapshot_defaults_v1();
        snapshot.default_composition_id =
            m_projectDocument.default_composition_id;
        snapshot.active_composition_id =
            m_projectDocument.active_composition_id;
        snapshot.composition_count =
            static_cast<std::uint32_t>(m_projectDocument.compositions.size());
        *out_snapshot = snapshot;

        if (!out_compositions) {
            return true;
        }

        for (std::size_t index = 0u;
             index < m_projectDocument.compositions.size();
             ++index) {
            const Composition& composition =
                m_projectDocument.compositions[index];
            EngineCompositionSummary summary =
                engine_composition_summary_defaults_v1();
            summary.composition_id = composition.id;
            summary.width = composition.width;
            summary.height = composition.height;
            summary.fps_numerator = composition.fps_num;
            summary.fps_denominator = composition.fps_den;
            summary.duration_frames = composition.duration_frames;
            summary.background_rgba[0] = composition.bg_rgba[0];
            summary.background_rgba[1] = composition.bg_rgba[1];
            summary.background_rgba[2] = composition.bg_rgba[2];
            summary.background_rgba[3] = composition.bg_rgba[3];
            const std::size_t copy_size = std::min(
                composition.name.size(),
                static_cast<std::size_t>(
                    ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY - 1u));
            if (copy_size > 0u) {
                std::memcpy(summary.name, composition.name.data(), copy_size);
            }
            summary.name[copy_size] = '\0';
            out_compositions[index] = summary;
        }
        return true;
    }

    bool RendererProjectSession::getCompositionLayers(
        std::uint32_t composition_id,
        EngineCompositionLayerList* out_list,
        EngineLayerSummary* out_layers,
        std::uint32_t layer_capacity) const
    {
        if (!m_hasActiveProject || !out_list) {
            return false;
        }
        if (!out_layers && layer_capacity != 0u) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        if (out_layers && layer_capacity < composition->layers.size()) {
            return false;
        }

        EngineCompositionLayerList list =
            engine_composition_layer_list_defaults_v1();
        list.composition_id = composition->id;
        list.layer_count =
            static_cast<std::uint32_t>(composition->layers.size());
        list.active_layer_id = composition->active_layer_id;
        *out_list = list;

        if (!out_layers) {
            return true;
        }

        // Pre-scan the composition for mask-source targets so the per-
        // layer summary can report is_mask_source / mask_target_layer_id
        // in a single pass. A source layer can still belong to at most
        // one target stack, but it may appear in any ordered slot.
        for (std::size_t index = 0u; index < composition->layers.size(); ++index) {
            const Layer& layer = composition->layers[index];
            const EvaluatedLayerProperties evaluated =
                evaluate_layer_properties(layer, composition->active_frame);
            // MASK SYSTEM SEAM — snapshot read-path owner.
            // Phase 3 populates `mask_count` / `is_mask_source` / `mask_target_layer_id`
            // on `EngineLayerSummary` here. Phase 8 lifts to ordered slots. No
            // widget-to-channel calls; UI reads from this snapshot only.
            EngineLayerSummary summary = engine_layer_summary_defaults_v1();
            summary.composition_id = composition->id;
            summary.layer_id = layer.id;
            summary.order = static_cast<std::uint32_t>(index);
            summary.kind = static_cast<std::uint32_t>(layer.kind);
            summary.visible = layer.visible ? 1u : 0u;
            summary.audio_enabled = layer.audio_enabled ? 1u : 0u;
            summary.fx_count =
                static_cast<std::uint32_t>(layer.effect_stack.effects.size());
            summary.blend_mode = static_cast<std::uint32_t>(layer.blend_mode);
            if (const CompositionLayerContent* content =
                    composition_content(layer)) {
                summary.source_composition_id = content->source_composition_id;
            } else if (const MediaLayerContent* content = media_content(layer)) {
                summary.media_source_type =
                    static_cast<std::uint32_t>(content->source_type);
                summary.media_width = content->width;
                summary.media_height = content->height;
                summary.media_duration_frames =
                    media_layer_duration_frames(*composition, *content);
                summary.media_fps_numerator = content->source_fps_num;
                summary.media_fps_denominator = content->source_fps_den;
                fill_media_resolution_flags(
                    *content,
                    &summary.media_resolved,
                    &summary.media_missing);
            } else if (const AudioLayerContent* content =
                           audio_content(layer)) {
                summary.media_duration_frames = audio_layer_duration_frames(
                    m_projectDocument,
                    *composition,
                    *content);
            } else if (is_solid_layer(layer)) {
                summary.has_solid_color = 1u;
                summary.solid_rgba[0] = layer.solid_rgba[0];
                summary.solid_rgba[1] = layer.solid_rgba[1];
                summary.solid_rgba[2] = layer.solid_rgba[2];
                summary.solid_rgba[3] = layer.solid_rgba[3];
            }
            summary.start_frame = layer.frame_range.start_frame;
            summary.end_frame_exclusive =
                layer.frame_range.end_frame_exclusive;
            summary.position_x = evaluated.transform.position[0];
            summary.position_y = evaluated.transform.position[1];
            summary.scale_x = evaluated.transform.scale[0];
            summary.scale_y = evaluated.transform.scale[1];
            constexpr float kRadiansToDegrees = 57.29577951308232f;
            summary.rotation_degrees =
                evaluated.transform.rotation_radians * kRadiansToDegrees;
            summary.anchor_x = evaluated.transform.anchor[0];
            summary.anchor_y = evaluated.transform.anchor[1];
            summary.opacity = evaluated.opacity;
            // Phase 3: surface mask ownership on every layer summary so
            // Flutter can render target/source state from a single
            // snapshot read. Detailed ordered-slot fields live in the
            // dedicated getLayerMaskSlots query.
            summary.mask_count =
                static_cast<std::uint32_t>(layer.masks.size());
            summary.is_mask_source = 0u;
            summary.mask_target_layer_id = 0u;
            for (const Layer& other : composition->layers) {
                for (const LayerMaskSlot& other_slot : other.masks) {
                    if (other_slot.source_layer_id == layer.id) {
                        summary.is_mask_source = 1u;
                        summary.mask_target_layer_id = other.id;
                        break;
                    }
                }
                if (summary.is_mask_source != 0u) {
                    break;
                }
            }
            const std::size_t copy_size = std::min(
                layer.name.size(),
                static_cast<std::size_t>(
                    ENGINE_LAYER_SUMMARY_NAME_CAPACITY - 1u));
            if (copy_size > 0u) {
                std::memcpy(summary.name, layer.name.data(), copy_size);
            }
            summary.name[copy_size] = '\0';
            summary.label_slot = layer.label_slot;
            out_layers[index] = summary;
        }
        return true;
    }

    bool RendererProjectSession::getLayerMaskSlots(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        EngineLayerMaskList* out_list,
        EngineLayerMaskSlotSummary* out_slots,
        std::uint32_t slot_capacity) const
    {
        if (!m_hasActiveProject || !out_list) {
            return false;
        }
        if (out_list->struct_size < sizeof(EngineLayerMaskList)) {
            return false;
        }
        if (out_list->version != ENGINE_LAYER_MASK_LIST_VERSION_1) {
            return false;
        }
        if (!out_slots && slot_capacity != 0u) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        const Layer* target = find_layer_by_id(*composition, layer_id);
        if (!target) {
            return false;
        }
        const std::vector<LayerMaskSlot> slots =
            evaluate_layer_mask_slots(*target, composition->active_frame);
        *out_list = engine_layer_mask_list_defaults_v1();
        out_list->composition_id = composition_id;
        out_list->target_layer_id = layer_id;
        out_list->slot_count = static_cast<std::uint32_t>(slots.size());
        if (!out_slots) {
            return true;
        }
        if (slot_capacity < slots.size()) {
            return false;
        }
        for (std::size_t index = 0u; index < slots.size(); ++index) {
            const LayerMaskSlot& slot = slots[index];
            EngineLayerMaskSlotSummary summary =
                engine_layer_mask_slot_defaults_v1();
            summary.composition_id = composition_id;
            summary.target_layer_id = layer_id;
            summary.order = static_cast<std::uint32_t>(index);
            summary.source_layer_id = slot.source_layer_id;
            summary.enabled = slot.enabled ? 1u : 0u;
            summary.inverted = slot.inverted ? 1u : 0u;
            summary.slot_id = slot.slot_id;
            summary.opacity = slot.opacity;
            summary.feather_radius = slot.feather_radius;
            summary.mode = static_cast<std::uint32_t>(slot.mode);
            out_slots[index] = summary;
        }
        return true;
    }

    bool RendererProjectSession::getCompositionTimeline(
        std::uint32_t composition_id,
        EngineCompositionTimeline* out_timeline,
        EngineRasterLayerTimeline* out_layers,
        std::uint32_t layer_capacity,
        EngineExposureSpanSummary* out_exposures,
        std::uint32_t exposure_capacity,
        EngineAnimatedPropertyGroup* out_property_groups,
        std::uint32_t property_group_capacity,
        EngineAnimatedPropertyChannel* out_property_channels,
        std::uint32_t property_channel_capacity,
        EngineAnimationKeyframeSummary* out_keyframes,
        std::uint32_t keyframe_capacity) const
    {
        if (!m_hasActiveProject || !out_timeline) {
            return false;
        }
        if (!out_layers && layer_capacity != 0u) {
            return false;
        }
        if (!out_exposures && exposure_capacity != 0u) {
            return false;
        }
        if (!out_property_groups && property_group_capacity != 0u) {
            return false;
        }
        if (!out_property_channels && property_channel_capacity != 0u) {
            return false;
        }
        if (!out_keyframes && keyframe_capacity != 0u) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        struct AnimatedChannelRef {
            const Layer* layer = nullptr;
            const AnimationChannel* channel = nullptr;
        };
        struct AnimatedGroupRef {
            const Layer* layer = nullptr;
            PropertyDomain domain = PropertyDomain::LayerTransform;
            std::uint32_t slot_index = 0u;
            std::uint64_t effect_instance_id = 0u;
            std::string effect_parameter_id;
            std::vector<AnimatedChannelRef> channels;
        };

        std::uint32_t raster_layer_count = 0u;
        std::uint32_t exposure_count = 0u;
        std::uint32_t property_group_count = 0u;
        std::uint32_t property_channel_count = 0u;
        std::uint32_t keyframe_count = 0u;
        std::vector<AnimatedGroupRef> animated_groups;
        for (const Layer& layer : composition->layers) {
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
            } else {
                ++raster_layer_count;
                exposure_count += static_cast<std::uint32_t>(
                    raster->exposures.size());
            }
            for (const AnimationChannel& channel : layer.animation.channels) {
                if (channel.keyframes.empty() ||
                    !is_supported_layer_animation_property_address(
                        channel.domain,
                        channel.slot_index,
                        channel.component_index)) {
                    continue;
                }
                AnimatedGroupRef* matching_group = nullptr;
                for (AnimatedGroupRef& group : animated_groups) {
                    if (group.layer == &layer &&
                        group.domain == channel.domain &&
                        ((channel.domain == PropertyDomain::LayerEffect &&
                          group.effect_instance_id == channel.effect_instance_id &&
                          group.effect_parameter_id == channel.parameter_id) ||
                         (channel.domain != PropertyDomain::LayerEffect &&
                          group.slot_index == channel.slot_index))) {
                        matching_group = &group;
                        break;
                    }
                }
                if (!matching_group) {
                    animated_groups.push_back(
                        AnimatedGroupRef{
                            &layer,
                            channel.domain,
                            channel.slot_index,
                            channel.effect_instance_id,
                            channel.parameter_id,
                            {}});
                    matching_group = &animated_groups.back();
                    ++property_group_count;
                }
                matching_group->channels.push_back(AnimatedChannelRef{&layer, &channel});
                ++property_channel_count;
                keyframe_count += static_cast<std::uint32_t>(channel.keyframes.size());
            }
        }

        EngineCompositionTimeline timeline =
            engine_composition_timeline_defaults_v1();
        timeline.composition_id = composition->id;
        timeline.active_layer_id = composition->active_layer_id;
        timeline.active_frame = composition->active_frame.frame_index;
        timeline.duration_frames = composition->duration_frames;
        timeline.fps_numerator = composition->fps_num;
        timeline.fps_denominator = composition->fps_den;
        timeline.raster_layer_count = raster_layer_count;
        timeline.exposure_count = exposure_count;
        timeline.animated_property_group_count = property_group_count;
        timeline.animated_property_channel_count = property_channel_count;
        timeline.keyframe_count = keyframe_count;
        timeline.onion_enabled = composition->onion_skin.enabled ? 1u : 0u;
        timeline.onion_previous_count = composition->onion_skin.previous_count;
        timeline.onion_next_count = composition->onion_skin.next_count;
        timeline.onion_sampling =
            static_cast<std::uint32_t>(composition->onion_skin.sampling);
        timeline.onion_color_mode =
            static_cast<std::uint32_t>(composition->onion_skin.color_mode);
        timeline.onion_opacity_levels_enabled =
            composition->onion_skin.opacity_levels_enabled ? 1u : 0u;
        timeline.onion_opacity_start =
            composition->onion_skin.opacity_start;
        timeline.onion_opacity_step = composition->onion_skin.opacity_step;
        for (std::size_t index = 0u; index < 4u; ++index) {
            timeline.onion_previous_tint_rgba[index] =
                composition->onion_skin.previous_tint_rgba[index];
            timeline.onion_next_tint_rgba[index] =
                composition->onion_skin.next_tint_rgba[index];
        }
        *out_timeline = timeline;

        if (out_layers && layer_capacity < raster_layer_count) {
            return false;
        }
        if (out_exposures && exposure_capacity < exposure_count) {
            return false;
        }
        if (out_property_groups && property_group_capacity < property_group_count) {
            return false;
        }
        if (out_property_channels &&
            property_channel_capacity < property_channel_count) {
            return false;
        }
        if (out_keyframes && keyframe_capacity < keyframe_count) {
            return false;
        }
        if (!out_layers &&
            !out_exposures &&
            !out_property_groups &&
            !out_property_channels &&
            !out_keyframes) {
            return true;
        }

        std::uint32_t raster_index = 0u;
        std::uint32_t exposure_index = 0u;
        for (const Layer& layer : composition->layers) {
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
                continue;
            }

            if (out_layers) {
                EngineRasterLayerTimeline layer_timeline =
                    engine_raster_layer_timeline_defaults_v1();
                layer_timeline.composition_id = composition->id;
                layer_timeline.layer_id = layer.id;
                layer_timeline.creation_mode =
                    static_cast<std::uint32_t>(raster->creation_mode);
                layer_timeline.fixed_exposure_length =
                    raster->fixed_exposure_length;
                layer_timeline.pre_behavior =
                    static_cast<std::uint32_t>(raster->pre_behavior);
                layer_timeline.post_behavior =
                    static_cast<std::uint32_t>(raster->post_behavior);
                layer_timeline.exposure_start_index = exposure_index;
                layer_timeline.exposure_count =
                    static_cast<std::uint32_t>(raster->exposures.size());
                out_layers[raster_index] = layer_timeline;
            }

            if (out_exposures) {
                for (const ExposureSpan& exposure : raster->exposures) {
                    EngineExposureSpanSummary summary =
                        engine_exposure_span_summary_defaults_v1();
                    summary.composition_id = composition->id;
                    summary.layer_id = layer.id;
                    summary.start = exposure.start;
                    summary.length = exposure.length;
                    summary.drawing_id = exposure.drawing_id;
                    summary.is_blank =
                        exposure.drawing_id == kInvalidDrawingId ? 1u : 0u;
                    out_exposures[exposure_index] = summary;
                    ++exposure_index;
                }
            } else {
                exposure_index += static_cast<std::uint32_t>(
                    raster->exposures.size());
            }
            ++raster_index;
        }

        std::uint32_t property_group_index = 0u;
        std::uint32_t property_channel_index = 0u;
        std::uint32_t keyframe_index = 0u;
        std::map<std::uint64_t, std::vector<std::string>> effect_parameter_orders;
        for (const AnimatedGroupRef& group : animated_groups) {
            if (group.domain != PropertyDomain::LayerEffect ||
                group.effect_instance_id == 0u ||
                group.effect_parameter_id.empty()) {
                continue;
            }
            auto& parameters = effect_parameter_orders[group.effect_instance_id];
            if (std::find(parameters.begin(), parameters.end(),
                          group.effect_parameter_id) == parameters.end()) {
                parameters.push_back(group.effect_parameter_id);
            }
        }
        for (auto& entry : effect_parameter_orders) {
            std::sort(entry.second.begin(), entry.second.end());
        }
        for (const AnimatedGroupRef& group : animated_groups) {
            std::uint32_t resolved_slot_index = group.slot_index;
            if (group.domain == PropertyDomain::LayerEffect) {
                const auto order_it =
                    effect_parameter_orders.find(group.effect_instance_id);
                if (order_it != effect_parameter_orders.end()) {
                    const auto parameter_it = std::find(
                        order_it->second.begin(),
                        order_it->second.end(),
                        group.effect_parameter_id);
                    if (parameter_it != order_it->second.end()) {
                        resolved_slot_index = static_cast<std::uint32_t>(
                            std::distance(order_it->second.begin(), parameter_it));
                    }
                }
            }
            if (out_property_groups) {
                EngineAnimatedPropertyGroup summary =
                    engine_animated_property_group_defaults_v1();
                summary.composition_id = composition->id;
                summary.layer_id = group.layer->id;
                summary.domain = static_cast<std::uint32_t>(group.domain);
                summary.slot_index = resolved_slot_index;
                summary.channel_start_index = property_channel_index;
                summary.channel_count =
                    static_cast<std::uint32_t>(group.channels.size());
                summary.reserved0 = group.effect_instance_id;
                out_property_groups[property_group_index] = summary;
            }
            ++property_group_index;

            for (const AnimatedChannelRef& channel_ref : group.channels) {
                const AnimationChannel& channel = *channel_ref.channel;
                if (out_property_channels) {
                    EngineAnimatedPropertyChannel summary =
                        engine_animated_property_channel_defaults_v1();
                    summary.composition_id = composition->id;
                    summary.layer_id = channel_ref.layer->id;
                    summary.domain = static_cast<std::uint32_t>(channel.domain);
                    summary.slot_index = resolved_slot_index;
                    summary.component_index = channel.component_index;
                    summary.keyframe_start_index = keyframe_index;
                    summary.keyframe_count =
                        static_cast<std::uint32_t>(channel.keyframes.size());
                    summary.reserved0 = group.domain == PropertyDomain::LayerEffect
                        ? static_cast<std::uint32_t>(group.effect_instance_id & 0xffffffffu)
                        : 0u;
                    out_property_channels[property_channel_index] = summary;
                }
                ++property_channel_index;

                for (const AnimationKeyframe& keyframe : channel.keyframes) {
                    if (out_keyframes) {
                        EngineAnimationKeyframeSummary summary =
                            engine_animation_keyframe_summary_defaults_v1();
                        summary.composition_id = composition->id;
                        summary.layer_id = channel_ref.layer->id;
                        summary.domain = static_cast<std::uint32_t>(channel.domain);
                        summary.slot_index = resolved_slot_index;
                        summary.component_index = channel.component_index;
                        summary.frame_index = keyframe.frame.frame_index;
                        summary.subframe = keyframe.frame.subframe;
                        summary.reserved0 = 0u;
                        summary.value = keyframe.value;
                        summary.interpolation =
                            static_cast<std::uint32_t>(keyframe.interpolation);
                        summary.in_tangent_mode =
                            static_cast<std::uint32_t>(keyframe.in_tangent_mode);
                        summary.out_tangent_mode =
                            static_cast<std::uint32_t>(keyframe.out_tangent_mode);
                        summary.in_tangent_slope = keyframe.in_tangent_slope;
                        summary.out_tangent_slope = keyframe.out_tangent_slope;
                        summary.in_tangent_frame_delta =
                            keyframe.in_tangent_frame_delta;
                        summary.out_tangent_frame_delta =
                            keyframe.out_tangent_frame_delta;
                        out_keyframes[keyframe_index] = summary;
                    }
                    ++keyframe_index;
                }
            }
        }
        return true;
    }

    bool RendererProjectSession::getImportedMediaSources(
        std::vector<ImportedMediaSource>* out_sources) const
    {
        if (!m_hasActiveProject || !out_sources) {
            return false;
        }
        *out_sources = m_projectDocument.imported_media;
        return true;
    }

    bool RendererProjectSession::getMissingMediaLayers(
        std::vector<MissingMediaLayerSummary>* out_layers) const
    {
        if (!m_hasActiveProject || !out_layers) {
            return false;
        }
        out_layers->clear();
        for (const Composition& composition : m_projectDocument.compositions) {
            for (const Layer& layer : composition.layers) {
                const MediaLayerContent* content = media_content(layer);
                if (!content || !media_content_is_missing(*content)) {
                    continue;
                }
                out_layers->push_back(MissingMediaLayerSummary{
                    composition.id,
                    layer.id,
                    layer.name,
                    content->primary_uri,
                });
            }
        }
        return true;
    }

} // namespace AnimationAPP
