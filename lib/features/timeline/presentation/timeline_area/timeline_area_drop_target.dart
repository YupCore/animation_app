import 'dart:async';

import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineAreaCompositionDropTarget extends ConsumerStatefulWidget {
  const TimelineAreaCompositionDropTarget({required this.child, super.key});

  final Widget child;

  @override
  ConsumerState<TimelineAreaCompositionDropTarget> createState() =>
      TimelineAreaCompositionDropTargetState();
}

class TimelineAreaCompositionDropTargetState
    extends ConsumerState<TimelineAreaCompositionDropTarget> {
  bool _compositionHovered = false;
  bool _mediaHovered = false;

  bool get _hovered => _compositionHovered || _mediaHovered;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<Object>(
      onWillAcceptWithDetails: (details) {
        final data = details.data;
        if (data is EngineCompositionSnapshot) {
          final canDrop = ref
              .read(timelinePanelControllerProvider.notifier)
              .canCreateCompositionLayerFromMedia(data.id);
          if (canDrop && !_compositionHovered) {
            setState(() => _compositionHovered = true);
          }
          return canDrop;
        }
        if (data is MediaDragPayload) {
          final canDrop = ref
              .read(mediaImportControllerProvider.notifier)
              .canCreateMediaLayerFromImport();
          if (canDrop && !_mediaHovered) {
            setState(() => _mediaHovered = true);
          }
          return canDrop;
        }
        return false;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() {
            _compositionHovered = false;
            _mediaHovered = false;
          });
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() {
            _compositionHovered = false;
            _mediaHovered = false;
          });
        }
        final data = details.data;
        if (data is EngineCompositionSnapshot) {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .createCompositionLayerFromMedia(data.id),
          );
        } else if (data is MediaDragPayload) {
          unawaited(
            ref
                .read(mediaImportControllerProvider.notifier)
                .placeImportedMediaAtActiveFrame(imported: data.imported),
          );
        }
      },
      builder: (context, candidates, rejects) {
        return DecoratedBox(
          decoration: BoxDecoration(
            border: Border.all(
              color: _hovered
                  ? colors.primary.withValues(alpha: 0.78)
                  : const Color(0x00000000),
              width: 2,
            ),
          ),
          child: widget.child,
        );
      },
    );
  }
}
