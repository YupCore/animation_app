import 'dart:async';

import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/presentation/editor_color_adapter.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar_sections.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';

class Toolbar extends ConsumerStatefulWidget {
  const Toolbar({super.key, this.width});

  final double? width;

  @override
  ConsumerState<Toolbar> createState() => _ToolbarState();
}

class _ToolbarState extends ConsumerState<Toolbar> {
  static const String _colorPickerRegionGroup = 'toolbar-color-picker';

  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(debugLabel: 'toolbar-color-picker');

  // Popover reuse: track the open picker so clicking the other swatch
  // just switches slot instead of close-then-reopen.
  OverlayCompleter<void>? _pickerCompleter;

  void _onToolSelected(ToolId tool) {
    unawaited(ref.read(editorToolCoordinatorProvider).selectTool(tool));
  }

  void _openColorPicker(BuildContext context, ColorSlot slot) {
    final controller = ref.read(toolbarControllerProvider.notifier);

    // If a popover is already open, just switch its slot.
    if (_pickerCompleter != null && !_pickerCompleter!.isCompleted) {
      controller.setActiveSlot(slot);
      _pickerOverlayKey.currentState?.anchorContext = context;
      return;
    }

    controller.setActiveSlot(slot);

    _pickerCompleter = showPopover(
      context: context,
      alignment: Alignment.topLeft,
      anchorAlignment: Alignment.topRight,
      key: _pickerOverlayKey,
      widthConstraint: PopoverConstraint.intrinsic,
      heightConstraint: PopoverConstraint.flexible,
      modal: false,
      regionGroupId: _colorPickerRegionGroup,
      builder: (context) => Consumer(
        builder: (context, ref, _) {
          final pickerState = ref.watch(
            toolbarControllerProvider.select(
              (state) => (state.activeSlot, state.primary, state.secondary),
            ),
          );
          final activeSlot = pickerState.$1;
          final value =
              (activeSlot == ColorSlot.primary
                      ? pickerState.$2
                      : pickerState.$3)
                  .toColorDerivative();
          return ColorPickerPanel(
            value: value,
            pickColor: () async {
              final picked = await ref
                  .read(globalColorPickerClientProvider)
                  .pickGlobalColor();
              return picked?.toColorDerivative().toColor();
            },
            onPicked: activeSlot == ColorSlot.primary
                ? null
                : (color) => _commitGlobalPrimaryColor(color),
            onChanging: (_) {},
            onChanged: (color) {
              _commitColorChange(activeSlot, color);
            },
          );
        },
      ),
    );

    // Clean up when the popover closes.
    _pickerCompleter!.animationFuture.then((_) {
      _pickerCompleter = null;
    });
  }

  void _commitColorChange(ColorSlot slot, ColorDerivative color) {
    unawaited(
      ref
          .read(editorColorCoordinatorProvider)
          .commitToolbarSlotColor(slot, color.toEditorColor(), commit: true),
    );
  }

  void _commitGlobalPrimaryColor(ColorDerivative color) {
    unawaited(
      ref
          .read(editorColorCoordinatorProvider)
          .commitGlobalPickedPrimaryColor(color.toEditorColor()),
    );
  }

  void _applyHistoryColor(ColorDerivative color) {
    unawaited(
      ref
          .read(editorColorCoordinatorProvider)
          .commitToolbarActiveSlotColor(color.toEditorColor(), commit: true),
    );
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      width: widget.width,
      color: colors.panel,
      child: SingleChildScrollView(
        padding: const EdgeInsets.fromLTRB(
          AppDims.panelPad,
          AppDims.sectionGap,
          AppDims.panelPad,
          AppDims.panelPad,
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            const SectionLabel('TOOLS'),
            const SizedBox(height: AppDims.sectionGap),
            ToolbarToolGrid(onToolSelected: _onToolSelected),
            const SizedBox(height: AppDims.sectionGap),
            const SectionLabel('COLORS'),
            const SizedBox(height: AppDims.sectionGap),
            TapRegion(
              groupId: _colorPickerRegionGroup,
              child: ToolbarColorSection(
                onPrimaryTap: (ctx) => _openColorPicker(ctx, ColorSlot.primary),
                onSecondaryTap: (ctx) =>
                    _openColorPicker(ctx, ColorSlot.secondary),
                onSwap: () => unawaited(
                  ref
                      .read(editorColorCoordinatorProvider)
                      .swapToolbarPrimarySecondary(),
                ),
              ),
            ),
            const SizedBox(height: AppDims.sectionGap),
            const SectionLabel('Last Used'),
            const SizedBox(height: AppDims.sectionGap),
            ToolbarLastUsedGrid(onTapColor: _applyHistoryColor),
          ],
        ),
      ),
    );
  }
}
