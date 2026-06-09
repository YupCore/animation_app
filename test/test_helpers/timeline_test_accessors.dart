import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

TimelineSelectionState timelineSelectionState(ProviderContainer container) =>
    container.read(timelineSelectionControllerProvider);

TimelineSelectionController timelineSelectionController(
  ProviderContainer container,
) => container.read(timelineSelectionControllerProvider.notifier);

TimelineGraphState timelineGraphState(ProviderContainer container) =>
    container.read(timelineGraphControllerProvider);
