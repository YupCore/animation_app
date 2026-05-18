import 'dart:async';

import 'package:animation_app/features/timeline/presentation/timeline_area.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Expanded, Positioned, Row, Stack;

class TimelinePanel extends StatelessWidget {
  const TimelinePanel({super.key});

  @override
  Widget build(BuildContext context) {
    return const Stack(
      children: [
        Row(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SizedBox(
              width: AppDims.timelineTrackNamesWidth,
              child: TrackNamesPanel(),
            ),
            Expanded(child: TimelineArea()),
          ],
        ),
        _TimelineRowsBootstrap(),
        _TimelineErrorBanner(),
      ],
    );
  }
}

class _TimelineErrorBanner extends ConsumerWidget {
  const _TimelineErrorBanner();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final errorMessage = ref.watch(
      timelinePanelControllerProvider.select((state) => state.errorMessage),
    );
    if (errorMessage == null) {
      return const SizedBox.shrink();
    }
    final colors = ColorScheme.of(context);
    return Positioned(
      key: const ValueKey('timeline-error-banner'),
      left: AppDims.timelineTrackNamesWidth + AppDims.gapLg,
      right: AppDims.gapLg,
      top: AppDims.gapLg,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: Color.lerp(colors.panel, colors.destructive, 0.28)!,
          border: Border.all(color: colors.destructive.withValues(alpha: 0.7)),
          borderRadius: BorderRadius.circular(AppDims.radius),
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(
            horizontal: AppDims.panelPadLg,
            vertical: AppDims.gapMd,
          ),
          child: Text(
            errorMessage,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
        ),
      ),
    );
  }
}

class _TimelineRowsBootstrap extends ConsumerStatefulWidget {
  const _TimelineRowsBootstrap();

  @override
  ConsumerState<_TimelineRowsBootstrap> createState() =>
      _TimelineRowsBootstrapState();
}

class _TimelineRowsBootstrapState
    extends ConsumerState<_TimelineRowsBootstrap> {
  bool _initialRefreshScheduled = false;

  @override
  Widget build(BuildContext context) {
    ref.listen<int>(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
      (previous, next) {
        if (previous != next) {
          _refreshForActiveComposition();
        }
      },
    );
    ref.listen<bool>(
      engineServiceProvider.select(
        (state) => state.initialized && state.projectReady,
      ),
      (previous, next) {
        if (next) {
          _refreshForActiveComposition();
        } else {
          ref.read(timelinePanelControllerProvider.notifier).clearLayers();
        }
      },
    );

    if (!_initialRefreshScheduled) {
      _initialRefreshScheduled = true;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) {
          return;
        }
        _refreshForActiveComposition();
      });
    }

    return const SizedBox.shrink();
  }

  void _refreshForActiveComposition() {
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers(),
    );
  }
}
