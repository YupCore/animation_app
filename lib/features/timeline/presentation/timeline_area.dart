import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TimelineArea extends StatelessWidget {
  const TimelineArea({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return _TimelineAreaCompositionDropTarget(
      child: Container(
        color: colors.timeline,
        child: Stack(
          children: [
            // Playhead stripe
            Positioned(
              left: 0,
              top: 0,
              bottom: 0,
              width: 9,
              child: ColoredBox(color: colors.timelineStripe),
            ),
            // Work area bar
            Positioned(
              left: 9,
              top: 31,
              right: 50,
              height: AppDims.timelineTrackRowHeight,
              child: ColoredBox(color: colors.workArea),
            ),
            // Work area start handle
            Positioned(
              left: 0,
              top: 31,
              width: 9,
              height: AppDims.timelineTrackRowHeight,
              child: Container(
                decoration: BoxDecoration(
                  color: colors.accentBlue,
                  borderRadius: const BorderRadius.all(Radius.circular(2)),
                ),
              ),
            ),
            // Work area end handle — positioned dynamically in real impl
            Positioned(
              right: 50,
              top: 31,
              width: 9,
              height: AppDims.timelineTrackRowHeight,
              child: Container(
                decoration: BoxDecoration(
                  color: colors.accentBlue,
                  borderRadius: const BorderRadius.all(Radius.circular(2)),
                ),
              ),
            ),
            const Positioned(
              left: 9,
              top: 50,
              right: 0,
              child: _TimelineLayerBars(),
            ),
            // Vertical scrollbar
            Positioned(
              right: 4,
              top: 3,
              bottom: 3,
              width: 16,
              child: _TimelineScrollbar(colors: colors),
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineAreaCompositionDropTarget extends ConsumerStatefulWidget {
  const _TimelineAreaCompositionDropTarget({required this.child});

  final Widget child;

  @override
  ConsumerState<_TimelineAreaCompositionDropTarget> createState() =>
      _TimelineAreaCompositionDropTargetState();
}

class _TimelineAreaCompositionDropTargetState
    extends ConsumerState<_TimelineAreaCompositionDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<EngineCompositionSnapshot>(
      onWillAcceptWithDetails: (details) {
        final canDrop = ref
            .read(timelinePanelControllerProvider.notifier)
            .canCreateCompositionLayerFromMedia(details.data.id);
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .createCompositionLayerFromMedia(details.data.id),
        );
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

class _TimelineLayerBars extends ConsumerWidget {
  const _TimelineLayerBars();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final layerCount = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers.length),
    );
    if (layerCount == 0) {
      return const SizedBox.shrink();
    }
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        for (var index = 0; index < layerCount; index += 1) ...[
          SizedBox(
            height: AppDims.timelineTrackRowHeight,
            child: ColoredBox(color: colors.timelineClip),
          ),
          if (index != layerCount - 1) const SizedBox(height: 4),
        ],
      ],
    );
  }
}

class _TimelineScrollbar extends StatelessWidget {
  final ColorScheme colors;

  const _TimelineScrollbar({required this.colors});

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(
        color: colors.scrollbarBg,
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: colors.border),
      ),
      child: Align(
        alignment: Alignment.topCenter,
        child: FractionallySizedBox(
          heightFactor: 0.12,
          widthFactor: 0.75,
          child: Container(
            decoration: BoxDecoration(
              color: colors.scrollbarThumb,
              borderRadius: BorderRadius.circular(20),
              boxShadow: [
                BoxShadow(
                  color: colors.scrollbarShadow,
                  blurRadius: 3,
                  offset: Offset(0, 6),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
