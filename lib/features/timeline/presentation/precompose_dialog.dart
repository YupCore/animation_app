import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TimelinePrecomposeDialogHost extends ConsumerWidget {
  const TimelinePrecomposeDialogHost({super.key});

  @override
  Widget build(widgets.BuildContext context, WidgetRef ref) {
    final dialogState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          open: state.precomposeDialogOpen,
          requestId: state.precomposeDialogRequestId,
        ),
      ),
    );
    if (!dialogState.open) {
      return const widgets.SizedBox.shrink();
    }

    final snapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey(
          'timeline-precompose-window-${dialogState.requestId}',
        ),
        title: 'Pre-compose',
        preferredSize: const widgets.Size(440, 0),
        minSize: const widgets.Size(360, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey('timeline-precompose-surface'),
        titleBarKey: const widgets.ValueKey('timeline-precompose-titlebar'),
        onClose: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .closePrecomposeDialog();
        },
        child: _TimelinePrecomposeDialog(
          initialName: _suggestPrecomposeName(snapshot),
        ),
      ),
    );
  }
}

class _TimelinePrecomposeDialog extends ConsumerStatefulWidget {
  const _TimelinePrecomposeDialog({required this.initialName});

  final String initialName;

  @override
  ConsumerState<_TimelinePrecomposeDialog> createState() =>
      _TimelinePrecomposeDialogState();
}

class _TimelinePrecomposeDialogState
    extends ConsumerState<_TimelinePrecomposeDialog> {
  late final widgets.TextEditingController _nameController;
  bool _openComposition = false;
  bool _busy = false;
  String? _errorMessage;

  @override
  void initState() {
    super.initState();
    _nameController = widgets.TextEditingController(text: widget.initialName);
  }

  @override
  void dispose() {
    _nameController.dispose();
    super.dispose();
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final controllerState = ref.watch(timelinePanelControllerProvider);
    final selectedCount = controllerState.selectedLayerIds.length;
    final errorMessage = _errorMessage ?? controllerState.errorMessage;

    return widgets.Column(
      key: const widgets.ValueKey('timeline-precompose-dialog'),
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.Padding(
          padding: const widgets.EdgeInsets.fromLTRB(16, 14, 16, 12),
          child: widgets.Column(
            crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
            spacing: 12,
            children: [
              _PrecomposeFieldRow(
                label: 'New composition name:',
                child: widgets.SizedBox(
                  height: 28,
                  child: TextField(
                    key: const widgets.ValueKey('precompose-name-field'),
                    controller: _nameController,
                    filled: true,
                    border: widgets.Border.all(
                      color: colors.editorControlBorder,
                    ),
                    borderRadius: widgets.BorderRadius.circular(
                      AppDims.radiusSm,
                    ),
                    padding: const widgets.EdgeInsets.symmetric(
                      horizontal: 8,
                      vertical: 5,
                    ),
                    style: widgets.TextStyle(
                      color: colors.foreground,
                      fontSize: 12,
                    ),
                    onChanged: (_) {
                      if (_errorMessage != null) {
                        setState(() => _errorMessage = null);
                      }
                    },
                  ),
                ),
              ),
              _PrecomposeCheckboxRow(
                key: const widgets.ValueKey('precompose-open-row'),
                checked: _openComposition,
                label: 'Open new composition',
                description:
                    'Leave this off to keep working in the current timeline.',
                onChanged: _busy
                    ? null
                    : (value) => setState(() => _openComposition = value),
              ),
              widgets.Text(
                selectedCount == 1
                    ? '1 selected layer will move into the new composition.'
                    : '$selectedCount selected layers will move into the new composition.',
                style: widgets.TextStyle(
                  color: colors.mutedForeground.withValues(alpha: 0.76),
                  fontSize: 11,
                ),
              ),
            ],
          ),
        ),
        if (errorMessage != null)
          widgets.Padding(
            padding: const widgets.EdgeInsets.fromLTRB(16, 0, 16, 12),
            child: widgets.DecoratedBox(
              decoration: widgets.BoxDecoration(
                color: colors.destructive.withValues(alpha: 0.12),
                border: widgets.Border.all(
                  color: colors.destructive.withValues(alpha: 0.42),
                ),
                borderRadius: widgets.BorderRadius.circular(AppDims.radius),
              ),
              child: widgets.Padding(
                padding: const widgets.EdgeInsets.all(AppDims.gapMd),
                child: widgets.Text(
                  errorMessage,
                  style: widgets.TextStyle(color: colors.destructive),
                ).small(),
              ),
            ),
          ),
        widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            border: widgets.Border(
              top: widgets.BorderSide(color: colors.border),
            ),
          ),
          child: widgets.Padding(
            padding: const widgets.EdgeInsets.fromLTRB(16, 12, 16, 12),
            child: widgets.Row(
              spacing: 8,
              children: [
                Button.primary(
                  key: const widgets.ValueKey('precompose-submit'),
                  enabled: !_busy && selectedCount >= 2,
                  onPressed: _submit,
                  child: const widgets.Text('OK').xSmall,
                ),
                Button.outline(
                  key: const widgets.ValueKey('precompose-cancel'),
                  enabled: !_busy,
                  onPressed: () {
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .closePrecomposeDialog();
                  },
                  child: const widgets.Text('Cancel').xSmall,
                ),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Future<void> _submit() async {
    if (_busy) {
      return;
    }
    final name = _nameController.text.trim();
    if (name.isEmpty) {
      setState(() => _errorMessage = 'Enter a precomposition name.');
      return;
    }

    setState(() {
      _busy = true;
      _errorMessage = null;
    });
    final ok = await ref
        .read(timelinePanelControllerProvider.notifier)
        .precomposeSelectedLayers(
          name: name,
          openComposition: _openComposition,
        );
    if (!mounted) {
      return;
    }
    if (!ok) {
      setState(() => _busy = false);
    }
  }
}

class _PrecomposeFieldRow extends widgets.StatelessWidget {
  const _PrecomposeFieldRow({required this.label, required this.child});

  final String label;
  final widgets.Widget child;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return widgets.Row(
      crossAxisAlignment: widgets.CrossAxisAlignment.center,
      children: [
        widgets.SizedBox(
          width: 130,
          child: widgets.Text(
            label,
            style: widgets.TextStyle(
              color: ColorScheme.of(context).mutedForeground,
              fontSize: 12,
            ),
          ),
        ),
        widgets.Expanded(child: child),
      ],
    );
  }
}

class _PrecomposeCheckboxRow extends widgets.StatelessWidget {
  const _PrecomposeCheckboxRow({
    required this.checked,
    required this.label,
    required this.description,
    required this.onChanged,
    super.key,
  });

  final bool checked;
  final String label;
  final String description;
  final widgets.ValueChanged<bool>? onChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = onChanged != null;
    return widgets.GestureDetector(
      behavior: widgets.HitTestBehavior.opaque,
      onTap: enabled ? () => onChanged!(!checked) : null,
      child: widgets.Row(
        crossAxisAlignment: widgets.CrossAxisAlignment.start,
        children: [
          widgets.Container(
            width: 13,
            height: 13,
            margin: const widgets.EdgeInsets.only(top: 2),
            decoration: widgets.BoxDecoration(
              color: checked
                  ? colors.primary.withValues(alpha: enabled ? 0.86 : 0.36)
                  : colors.editorControlSurface,
              border: widgets.Border.all(
                color: checked ? colors.primary : colors.editorControlBorder,
              ),
              borderRadius: widgets.BorderRadius.circular(2),
            ),
            child: checked
                ? widgets.Center(
                    child: widgets.Container(
                      width: 5,
                      height: 5,
                      color: colors.primaryForeground,
                    ),
                  )
                : null,
          ),
          const widgets.SizedBox(width: 8),
          widgets.Expanded(
            child: widgets.Column(
              crossAxisAlignment: widgets.CrossAxisAlignment.start,
              children: [
                widgets.Text(
                  label,
                  style: widgets.TextStyle(
                    color: enabled
                        ? colors.foreground
                        : colors.mutedForeground.withValues(alpha: 0.62),
                    fontSize: 12,
                  ),
                ),
                widgets.Text(
                  description,
                  style: widgets.TextStyle(
                    color: colors.mutedForeground.withValues(alpha: 0.62),
                    fontSize: 11,
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

String _suggestPrecomposeName(EngineProjectSnapshot? snapshot) {
  final existingNames = {
    for (final composition in snapshot?.compositions ?? const [])
      composition.name.trim(),
  };
  var index = 1;
  while (existingNames.contains('Pre-comp $index')) {
    index += 1;
  }
  return 'Pre-comp $index';
}
