import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/presentation/color_picker_panel.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class Toolbar extends ConsumerStatefulWidget {
  const Toolbar({
    super.key,
    this.onToolChanged,
    this.onColorsChanged,
    this.width,
  });

  final ValueChanged<ToolId>? onToolChanged;
  final ValueChanged<ToolbarColorSnapshot>? onColorsChanged;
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
      _pickerValueNotifier?.value = slot == ColorSlot.primary
          ? toolbarState.primary
          : toolbarState.secondary;
      return;
    }

    _pickerSlot = slot;
    controller.setActiveSlot(slot);

    _pickerValueNotifier?.dispose();
    _pickerValueNotifier = ValueNotifier(
      slot == ColorSlot.primary ? toolbarState.primary : toolbarState.secondary,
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
        value: slot == ColorSlot.primary
            ? toolbarState.primary
            : toolbarState.secondary,
        externalValue: _pickerValueNotifier,
        onChanging: (color) {
          controller.setSlotColor(_pickerSlot, color, commit: false);
        },
        onChanged: (color) {
          controller.setSlotColor(_pickerSlot, color, commit: true);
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

  void _applyHistoryColor(ColorDerivative color) {
    ref
        .read(toolbarControllerProvider.notifier)
        .applyToActiveSlot(color, commit: true);
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) => widget.onToolChanged?.call(next),
    );
    ref.listen(
      toolbarControllerProvider.select((state) => state.colorSnapshot),
      (previous, next) => widget.onColorsChanged?.call(next),
    );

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
            _buildToolGrid(selectedTool),
            const SizedBox(height: AppDims.sectionGap),
            const SectionLabel('COLORS'),
            const SizedBox(height: AppDims.sectionGap),
            TapRegion(
              groupId: _colorPickerRegionGroup,
              child: Consumer(
                builder: (context, ref, _) {
                  final primary = ref.watch(
                    toolbarControllerProvider.select((state) => state.primary),
                  );
                  final secondary = ref.watch(
                    toolbarControllerProvider.select(
                      (state) => state.secondary,
                    ),
                  );
                  return _buildColorSwatch(
                    colors,
                    primary: primary,
                    secondary: secondary,
                  );
                },
              ),
            ),
            const SizedBox(height: AppDims.sectionGap),
            const SectionLabel('Last Used'),
            const SizedBox(height: AppDims.sectionGap),
            Consumer(
              builder: (context, ref, _) {
                final lastUsed = ref.watch(
                  toolbarControllerProvider.select((state) => state.lastUsed),
                );
                return _buildLastUsedGrid(colors, lastUsed);
              },
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildToolGrid(ToolId selectedTool) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: toolbarTools.map((tool) {
        return AppIconButton(
          tool.asset,
          tooltip: tool.tooltip,
          size: AppDims.toolSize,
          selected: selectedTool == tool.id,
          preserveIconColors: tool.preserveIconColors,
          onClick: () => _onToolSelected(tool.id),
        );
      }).toList(),
    );
  }

  Widget _buildColorSwatch(
    ColorScheme colors, {
    required ColorDerivative primary,
    required ColorDerivative secondary,
  }) {
    return SizedBox(
      height: 92,
      child: Stack(
        clipBehavior: Clip.none,
        children: [
          const Positioned(left: 0, top: 19, child: SectionLabel('Primary')),
          Positioned(
            left: 56,
            top: 0,
            child: _ColorSwatch(
              color: primary,
              tooltip: 'Primary color',
              onTap: (context) => _openColorPicker(context, ColorSlot.primary),
            ),
          ),
          Positioned(
            left: 83,
            top: 29,
            child: _ColorSwatch(
              color: secondary,
              tooltip: 'Secondary color',
              onTap: (context) =>
                  _openColorPicker(context, ColorSlot.secondary),
            ),
          ),
          Positioned(
            left: 97,
            top: 4,
            child: AppIconButton(
              CustomIcon.convert,
              hoverGlow: true,
              size: 24,
              tooltip: 'Swap colors',
              onClick: () => ref
                  .read(toolbarControllerProvider.notifier)
                  .swapPrimarySecondary(),
            ),
          ),
          Positioned(left: 12, top: 48, child: const SectionLabel('Secondary')),
        ],
      ),
    );
  }

  Widget _buildLastUsedGrid(
    ColorScheme colors,
    List<ColorDerivative> lastUsed,
  ) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(12, (i) {
        final color = i < lastUsed.length ? lastUsed[i] : null;
        return SizedBox.square(
          dimension: AppDims.toolSize,
          child: color != null
              ? GestureDetector(
                  onTap: () => _applyHistoryColor(color),
                  child: ColoredBox(color: color.toColor()),
                )
              : ColoredBox(color: colors.timelineClip),
        );
      }),
    );
  }
}

class _ColorSwatch extends StatelessWidget {
  final ColorDerivative color;
  final String tooltip;
  final void Function(BuildContext) onTap;

  const _ColorSwatch({
    required this.color,
    required this.tooltip,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return AppTooltip(
      message: tooltip,
      child: GestureDetector(
        onTap: () => onTap(context),
        child: Container(
          width: AppDims.toolSize,
          height: AppDims.toolSize,
          decoration: BoxDecoration(
            color: color.toColor(),
            border: Border.all(
              color: ColorScheme.of(context).background,
              width: 2,
            ),
          ),
          foregroundDecoration: BoxDecoration(
            border: Border.all(
              color: ColorScheme.of(context).foreground.withValues(alpha: 0.2),
              width: 2,
            ),
          ),
        ),
      ),
    );
  }
}
