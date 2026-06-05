import 'package:animation_app/features/export/application/composition_export_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class CompositionExportWindowHost extends ConsumerWidget {
  const CompositionExportWindowHost({super.key});

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final window = ref.watch(
      compositionExportControllerProvider.select(
        (state) => (
          open: state.open,
          compositionId: state.compositionId,
          requestId: state.requestId,
        ),
      ),
    );
    if (!window.open) {
      return const widgets.SizedBox.shrink();
    }
    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey(
          'composition-export-window-${window.requestId}',
        ),
        title: 'Export Composition',
        titleIcon: Builder(
          builder: (context) => m.Icon(
            m.Icons.ios_share_rounded,
            size: 16,
            color: ColorScheme.of(context).mutedForeground,
          ),
        ),
        preferredSize: const widgets.Size(440, 0),
        minSize: const widgets.Size(360, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey(
          'composition-export-window-surface',
        ),
        titleBarKey: const widgets.ValueKey(
          'composition-export-window-titlebar',
        ),
        onClose: () {
          ref
              .read(compositionExportControllerProvider.notifier)
              .closeExportWindow();
        },
        child: _CompositionExportBody(compositionId: window.compositionId),
      ),
    );
  }
}

class _CompositionExportBody extends ConsumerWidget {
  const _CompositionExportBody({required this.compositionId});

  final int compositionId;

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final composition = _lookupComposition(ref, compositionId);
    final hasComposition = composition != null;
    final fpsText = hasComposition && composition.fpsDenominator > 0
        ? (composition.fpsNumerator / composition.fpsDenominator)
              .toStringAsFixed(3)
              .replaceAll(RegExp(r'0+$'), '')
              .replaceAll(RegExp(r'\.$'), '')
        : '?';
    return widgets.Padding(
      key: const widgets.ValueKey('composition-export-body'),
      padding: const widgets.EdgeInsets.all(AppDims.panelPadLg),
      child: widgets.Column(
        mainAxisSize: widgets.MainAxisSize.min,
        crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
        children: [
          if (!hasComposition)
            widgets.Text(
              'Composition $compositionId is not available in the current project.',
              style: widgets.TextStyle(
                color: colors.destructive,
                fontSize: 12,
              ),
            )
          else ...[
            widgets.Text(
              composition.name,
              style: widgets.TextStyle(
                color: colors.foreground,
                fontSize: 13,
                fontWeight: widgets.FontWeight.w600,
              ),
            ),
            const widgets.SizedBox(height: 4),
            widgets.Text(
              '${composition.width}×${composition.height} • $fpsText fps • ${composition.durationFrames}f',
              style: widgets.TextStyle(
                color: colors.mutedForeground,
                fontSize: 11,
              ),
            ),
            const widgets.SizedBox(height: 14),
            widgets.Container(
              padding: const widgets.EdgeInsets.all(10),
              decoration: widgets.BoxDecoration(
                color: colors.editorControlSurface,
                border: widgets.Border.all(
                  color: colors.editorControlBorder,
                ),
                borderRadius: widgets.BorderRadius.circular(
                  AppDims.radiusSm,
                ),
              ),
              child: widgets.Text(
                'Export options arrive in the next phase. This window is now bound to the selected composition.',
                style: widgets.TextStyle(
                  color: colors.mutedForeground,
                  fontSize: 11,
                ),
              ),
            ),
          ],
        ],
      ),
    );
  }

  EngineCompositionSnapshot? _lookupComposition(WidgetRef ref, int id) {
    final snapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    if (snapshot == null) {
      return null;
    }
    for (final entry in snapshot.compositions) {
      if (entry.id == id) {
        return entry;
      }
    }
    return null;
  }
}
