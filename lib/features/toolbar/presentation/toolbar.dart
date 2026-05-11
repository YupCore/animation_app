import 'dart:async';

import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/presentation/color_picker_panel.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/presentation/editor_color_adapter.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar_sections.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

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
  ColorSlot _pickerSlot = ColorSlot.primary;
  ValueNotifier<ColorDerivative>? _pickerValueNotifier;

  @override
  void dispose() {
    _pickerValueNotifier?.dispose();
    super.dispose();
  }

  void _onToolSelected(ToolId tool) {
    ref.read(toolbarControllerProvider.notifier).selectTool(tool);
  }

  void _openColorPicker(BuildContext context, ColorSlot slot) {
    final toolbarState = ref.read(toolbarControllerProvider);
    final controller = ref.read(toolbarControllerProvider.notifier);

    // If a popover is already open, just switch its slot/value.
    if (_pickerCompleter != null && !_pickerCompleter!.isCompleted) {
      _pickerSlot = slot;
      controller.setActiveSlot(slot);
      _pickerOverlayKey.currentState?.anchorContext = context;
      _pickerValueNotifier?.value = (slot == ColorSlot.primary
              ? toolbarState.primary
              : toolbarState.secondary)
          .toColorDerivative();
      return;
    }

    _pickerSlot = slot;
    controller.setActiveSlot(slot);

    _pickerValueNotifier?.dispose();
    _pickerValueNotifier = ValueNotifier(
      (slot == ColorSlot.primary ? toolbarState.primary : toolbarState.secondary)
          .toColorDerivative(),
    );

    _pickerCompleter = showPopover(
      context: context,
      alignment: Alignment.topLeft,
      anchorAlignment: Alignment.topRight,
      key: _pickerOverlayKey,
      widthConstraint: PopoverConstraint.intrinsic,
      heightConstraint: PopoverConstraint.flexible,
      modal: false,
      regionGroupId: _colorPickerRegionGroup,
      builder: (context) => ColorPickerPanel(
        value: (slot == ColorSlot.primary
                ? toolbarState.primary
                : toolbarState.secondary)
            .toColorDerivative(),
        externalValue: _pickerValueNotifier,
        onChanged: (color) {
          _commitColorChange(_pickerSlot, color);
        },
      ),
    );

    // Clean up when the popover closes.
    _pickerCompleter!.animationFuture.then((_) {
      _pickerCompleter = null;
      _pickerValueNotifier?.dispose();
      _pickerValueNotifier = null;
    });
  }

  void _commitColorChange(ColorSlot slot, ColorDerivative color) {
    unawaited(
      ref
          .read(editorColorCoordinatorProvider)
          .commitToolbarSlotColor(slot, color.toEditorColor(), commit: true),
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
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    final primary = ref.watch(
      toolbarControllerProvider.select((state) => state.primary),
    );
    final secondary = ref.watch(
      toolbarControllerProvider.select((state) => state.secondary),
    );
    final lastUsed = ref.watch(
      toolbarControllerProvider.select((state) => state.lastUsed),
    );
    final primaryDerivative = primary.toColorDerivative();
    final secondaryDerivative = secondary.toColorDerivative();
    final lastUsedDerivatives = [
      for (final color in lastUsed) color.toColorDerivative(),
    ];

    return Container(
      width: widget.width,
      color: colors.panel,
      child: RepaintBoundary(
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
              ToolbarToolGrid(
                selectedTool: selectedTool,
                onToolSelected: _onToolSelected,
              ),
              const SizedBox(height: AppDims.sectionGap),
              const SectionLabel('COLORS'),
              const SizedBox(height: AppDims.sectionGap),
              TapRegion(
                groupId: _colorPickerRegionGroup,
                child: ToolbarColorSection(
                  primary: primaryDerivative,
                  secondary: secondaryDerivative,
                  onPrimaryTap: (ctx) =>
                      _openColorPicker(ctx, ColorSlot.primary),
                  onSecondaryTap: (ctx) =>
                      _openColorPicker(ctx, ColorSlot.secondary),
                  onSwap: () => ref
                      .read(toolbarControllerProvider.notifier)
                      .swapPrimarySecondary(),
                ),
              ),
              const SizedBox(height: AppDims.sectionGap),
              const SectionLabel('Last Used'),
              const SizedBox(height: AppDims.sectionGap),
              ToolbarLastUsedGrid(
                colors: colors,
                lastUsed: lastUsedDerivatives,
                onTapColor: _applyHistoryColor,
              ),
            ],
          ),
        ),
      ),
    );
  }
}
