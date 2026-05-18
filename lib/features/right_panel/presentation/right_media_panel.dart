import 'dart:async';

import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class RightMediaPanel extends ConsumerWidget {
  const RightMediaPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final snapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    return ColoredBox(
      color: colors.panel,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Container(
            height: AppDims.editorTabBarHeight,
            alignment: Alignment.centerLeft,
            padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadLg),
            decoration: BoxDecoration(
              color: colors.tracksHeader,
              border: Border(bottom: BorderSide(color: colors.border)),
            ),
            child: Text('Media', style: context.tabLabelTextStyle),
          ),
          Expanded(
            child: snapshot == null
                ? Center(child: const Text('No project media').small.muted)
                : _CompositionList(snapshot: snapshot),
          ),
        ],
      ),
    );
  }
}

class _CompositionList extends StatelessWidget {
  const _CompositionList({required this.snapshot});

  final EngineProjectSnapshot snapshot;

  @override
  Widget build(BuildContext context) {
    return ListView.builder(
      padding: const EdgeInsets.symmetric(vertical: AppDims.gapMd),
      itemCount: snapshot.compositions.length,
      itemBuilder: (context, index) {
        final composition = snapshot.compositions[index];
        return _CompositionRow(
          key: ValueKey('media-composition-${composition.id}'),
          composition: composition,
          isDefault: composition.id == snapshot.defaultCompositionId,
          isActive: composition.id == snapshot.activeCompositionId,
        );
      },
    );
  }
}

class _CompositionRow extends ConsumerStatefulWidget {
  const _CompositionRow({
    super.key,
    required this.composition,
    required this.isDefault,
    required this.isActive,
  });

  final EngineCompositionSnapshot composition;
  final bool isDefault;
  final bool isActive;

  @override
  ConsumerState<_CompositionRow> createState() => _CompositionRowState();
}

class _CompositionRowState extends ConsumerState<_CompositionRow> {
  bool _hovered = false;
  bool _editingName = false;
  bool _committingName = false;
  late final TextEditingController _nameController;
  late final FocusNode _nameFocusNode;

  @override
  void initState() {
    super.initState();
    _nameController = TextEditingController(text: widget.composition.name);
    _nameFocusNode = FocusNode(
      debugLabel: 'media-composition-name-${widget.composition.id}',
    );
  }

  @override
  void didUpdateWidget(covariant _CompositionRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_editingName &&
        oldWidget.composition.name != widget.composition.name) {
      _nameController.text = widget.composition.name;
    }
  }

  @override
  void dispose() {
    _nameController.dispose();
    _nameFocusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final row = MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: GestureDetector(
        key: ValueKey('media-composition-row-${widget.composition.id}'),
        behavior: HitTestBehavior.opaque,
        onDoubleTap: () {
          unawaited(
            ref
                .read(mediaPanelControllerProvider)
                .openComposition(widget.composition.id),
          );
        },
        child: _buildRow(context),
      ),
    );

    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) {
            unawaited(
              ref
                  .read(mediaPanelControllerProvider)
                  .openComposition(widget.composition.id),
            );
          },
          child: const Text('Open'),
        ),
        MenuButton(
          onPressed: (context) => _startInlineRename(),
          child: const Text('Rename'),
        ),
        MenuButton(
          onPressed: (context) {
            unawaited(
              ref.read(mediaPanelControllerProvider).createComposition(),
            );
          },
          child: const Text('New Composition'),
        ),
        MenuButton(
          enabled: !widget.isDefault,
          onPressed: !widget.isDefault
              ? (context) {
                  unawaited(
                    ref
                        .read(mediaPanelControllerProvider)
                        .setDefaultComposition(widget.composition.id),
                  );
                }
              : null,
          child: const Text('Set As Root'),
        ),
      ],
      child: row,
    );
  }

  Widget _buildRow(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = widget.isActive
        ? Color.lerp(colors.panel, colors.primary, 0.22)!
        : _hovered
        ? Color.lerp(colors.panel, colors.foreground, 0.06)!
        : colors.panel;
    return Container(
      height: 58,
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPadLg,
        vertical: AppDims.gapMd,
      ),
      decoration: BoxDecoration(
        color: background,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Row(
        children: [
          Container(
            width: 42,
            height: 32,
            alignment: Alignment.center,
            decoration: BoxDecoration(
              color: colors.card,
              border: Border.all(color: colors.border),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Text(
              '${widget.composition.width}\n${widget.composition.height}',
              textAlign: TextAlign.center,
              overflow: TextOverflow.clip,
            ).xSmall.muted,
          ),
          const SizedBox(width: AppDims.gapLg),
          Expanded(
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                _editingName
                    ? _CompositionRenameField(
                        compositionId: widget.composition.id,
                        controller: _nameController,
                        focusNode: _nameFocusNode,
                        onCancel: _cancelInlineRename,
                        onCommit: _commitInlineRename,
                      )
                    : Text(
                        widget.composition.name,
                        overflow: TextOverflow.ellipsis,
                      ).small.singleLine.ellipsis.foreground,
                const SizedBox(height: 2),
                Text(
                  '${widget.composition.width}x${widget.composition.height}  '
                  '${_formatDuration(widget.composition)}  '
                  '${_formatFps(widget.composition)}',
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.muted,
              ],
            ),
          ),
          if (widget.isDefault) ...[
            const SizedBox(width: AppDims.gapMd),
            Container(
              key: ValueKey('media-composition-root-${widget.composition.id}'),
              padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 2),
              decoration: BoxDecoration(
                color: colors.primary.withValues(alpha: 0.18),
                border: Border.all(
                  color: colors.primary.withValues(alpha: 0.45),
                ),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              child: const Text('ROOT').xSmall.foreground,
            ),
          ],
        ],
      ),
    );
  }

  void _startInlineRename() {
    if (!_editingName) {
      setState(() => _editingName = true);
    }
    _nameController.value = TextEditingValue(
      text: widget.composition.name,
      selection: TextSelection(
        baseOffset: 0,
        extentOffset: widget.composition.name.length,
      ),
    );
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) {
        _nameFocusNode.requestFocus();
      }
    });
  }

  Future<void> _commitInlineRename() async {
    if (!_editingName || _committingName) {
      return;
    }
    _committingName = true;
    final trimmed = _nameController.text.trim();
    final oldName = widget.composition.name;
    if (trimmed.isNotEmpty && trimmed != oldName) {
      await ref
          .read(mediaPanelControllerProvider)
          .renameComposition(
            compositionId: widget.composition.id,
            name: trimmed,
          );
    } else {
      _nameController.text = oldName;
    }
    if (mounted) {
      setState(() => _editingName = false);
    }
    _committingName = false;
  }

  void _cancelInlineRename() {
    if (!_editingName) {
      return;
    }
    _nameController.text = widget.composition.name;
    _nameFocusNode.unfocus();
    setState(() => _editingName = false);
  }
}

class _CompositionRenameField extends StatelessWidget {
  const _CompositionRenameField({
    required this.compositionId,
    required this.controller,
    required this.focusNode,
    required this.onCancel,
    required this.onCommit,
  });

  final int compositionId;
  final TextEditingController controller;
  final FocusNode focusNode;
  final VoidCallback onCancel;
  final Future<void> Function() onCommit;

  @override
  Widget build(BuildContext context) {
    return Focus(
      focusNode: focusNode,
      onFocusChange: (focused) {
        if (!focused) {
          unawaited(onCommit());
        }
      },
      onKeyEvent: (_, event) {
        if (event is KeyDownEvent &&
            event.logicalKey == LogicalKeyboardKey.escape) {
          onCancel();
          return KeyEventResult.handled;
        }
        return KeyEventResult.ignored;
      },
      child: SizedBox(
        key: ValueKey('media-composition-name-input-$compositionId'),
        height: 24,
        child: TextField(
          controller: controller,
          onSubmitted: (_) => unawaited(onCommit()),
        ),
      ),
    );
  }
}

String _formatDuration(EngineCompositionSnapshot composition) {
  final fps = composition.fpsDenominator == 0
      ? 0.0
      : composition.fpsNumerator / composition.fpsDenominator;
  if (fps <= 0) {
    return '${composition.durationFrames}f';
  }
  final seconds = composition.durationFrames / fps;
  if (seconds >= 60) {
    final minutes = seconds ~/ 60;
    final remaining = (seconds - minutes * 60).round().toString().padLeft(
      2,
      '0',
    );
    return '${minutes}m ${remaining}s';
  }
  return '${seconds.toStringAsFixed(seconds >= 10 ? 0 : 1)}s';
}

String _formatFps(EngineCompositionSnapshot composition) {
  if (composition.fpsDenominator == 0) {
    return '0 fps';
  }
  final fps = composition.fpsNumerator / composition.fpsDenominator;
  if (fps == fps.roundToDouble()) {
    return '${fps.round()} fps';
  }
  return '${fps.toStringAsFixed(2)} fps';
}
