import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/audio_layer_editor.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

class AudioLayerPropertiesPanel extends ConsumerWidget {
  const AudioLayerPropertiesPanel({super.key, required this.layer});

  final EngineLayerSnapshot layer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final timelineState = ref.watch(timelinePanelControllerProvider);
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final projectSnapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    final groups =
        timelineState.animatedPropertyGroupsByLayerId[layer.id] ?? const [];
    final sampled = timelineSampleAudioLayerProperties(
      layer: layer,
      groups: groups,
      frameIndex: timelineState.activeFrame,
    );
    final propertyStates = {
      for (final property in AudioLayerEditorPropertyId.values)
        property: _audioPropertyState(
          groups: groups,
          selectionState: selectionState,
          layerId: layer.id,
          propertyId: _timelineAudioPropertyId(property),
          activeFrame: timelineState.activeFrame,
        ),
    };
    EngineImportedMediaSource? source;
    if (projectSnapshot != null) {
      for (final imported in projectSnapshot.importedMedia) {
        if (imported.sourceId == layer.audioSourceId) {
          source = imported;
          break;
        }
      }
    }
    final readOnly = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, layer),
      ),
    );

    return ColoredBox(
      color: colors.panel,
      child: SingleChildScrollView(
        key: const Key('audio-layer-properties-scroll'),
        padding: const EdgeInsets.all(AppDims.gapXl),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            _AudioLayerSummaryCard(layer: layer, source: source),
            const SizedBox(height: AppDims.gapLg),
            AudioLayerEditor(
              value: _audioEditorValueFromTimeline(sampled),
              readOnly: readOnly,
              showReset: true,
              propertyStates: propertyStates,
              onCommit: (value) {
                return ref
                    .read(timelinePanelControllerProvider.notifier)
                    .setAudioLayerProperties(
                      layer,
                      properties: _timelineAudioPropertiesFromEditor(value),
                    );
              },
              onResetValue: (_) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setAudioLayerProperties(
                        layer,
                        properties: _timelineAudioPropertiesFromEditor(
                          AudioLayerEditorValue.defaults,
                        ),
                      ),
                );
              },
              onSelectProperty: (property) => ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .selectProperty(
                    layerId: layer.id,
                    propertyId: _timelineAudioPropertyId(property),
                  ),
              onTogglePropertyAnimation: (property) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .toggleAnimatedPropertyForLayer(
                        layer: layer,
                        propertyId: _timelineAudioPropertyId(property),
                      ),
                );
              },
              onTogglePropertyKeyframe: (property) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .togglePropertyKeyAtCurrentFrame(
                        layer: layer,
                        propertyId: _timelineAudioPropertyId(property),
                      ),
                );
              },
              onPreviousPropertyKeyframe: (property) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: _timelineAudioPropertyId(property),
                        direction: -1,
                      ),
                );
              },
              onNextPropertyKeyframe: (property) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: _timelineAudioPropertyId(property),
                        direction: 1,
                      ),
                );
              },
            ),
          ],
        ),
      ),
    );
  }
}

TimelineAnimatedPropertyId _timelineAudioPropertyId(
  AudioLayerEditorPropertyId property,
) {
  return TimelineAnimatedPropertyId.fromAudio(
    slotIndex: switch (property) {
      AudioLayerEditorPropertyId.gain => 0,
      AudioLayerEditorPropertyId.pan => 1,
      AudioLayerEditorPropertyId.muted => 2,
      AudioLayerEditorPropertyId.solo => 3,
    },
  );
}

AudioLayerEditorValue _audioEditorValueFromTimeline(
  TimelineAudioLayerProperties properties,
) {
  return AudioLayerEditorValue(
    gain: properties.gain,
    pan: properties.pan,
    muted: properties.muted,
    solo: properties.solo,
  );
}

TimelineAudioLayerProperties _timelineAudioPropertiesFromEditor(
  AudioLayerEditorValue value,
) {
  return TimelineAudioLayerProperties(
    gain: value.gain,
    pan: value.pan,
    muted: value.muted,
    solo: value.solo,
  );
}

LayerTransformEditorPropertyState _audioPropertyState({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineSelectionState selectionState,
  required int layerId,
  required TimelineAnimatedPropertyId propertyId,
  required int activeFrame,
}) {
  final selected =
      selectionState.primaryProperty?.layerId == layerId &&
          selectionState.primaryProperty?.propertyId == propertyId ||
      selectionState.selectedProperties.contains(
        TimelineAnimatedPropertySelection(
          layerId: layerId,
          propertyId: propertyId,
        ),
      );
  return layerTransformEditorPropertyStateFromTimeline(
    groups: groups,
    propertyId: propertyId,
    activeFrame: activeFrame,
    selected: selected,
  );
}

class _AudioLayerSummaryCard extends StatelessWidget {
  const _AudioLayerSummaryCard({required this.layer, required this.source});

  final EngineLayerSnapshot layer;
  final EngineImportedMediaSource? source;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final sourceLabel = source?.displayName ?? layer.name;
    final durationText = source == null
        ? null
        : '${source!.audioSampleRate} Hz • ${source!.audioChannelCount} ch';
    return Container(
      key: const Key('audio-layer-summary-card'),
      padding: const EdgeInsets.all(AppDims.panelPadMd),
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text('Audio Layer').small.foreground,
          const SizedBox(height: AppDims.gapSm),
          Text(sourceLabel).small.singleLine.ellipsis.foreground,
          if (durationText != null) ...[
            const SizedBox(height: 2),
            Text(durationText).xSmall.muted.singleLine.ellipsis,
          ],
          const SizedBox(height: AppDims.gapMd),
          Text(
            'Start ${layer.audioSourceStartSample} • Length ${layer.audioSourceLengthSamples == 0 ? 'Source' : layer.audioSourceLengthSamples}',
          ).xSmall.muted,
        ],
      ),
    );
  }
}
