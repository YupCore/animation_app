import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:animation_app/features/toolbar/presentation/color_picker_panel.dart';
import 'package:animation_app/features/toolbar/application/color_state.dart';
import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class _ToolDef {
  final String asset;
  final String tooltip;
  const _ToolDef(this.asset, this.tooltip);
}

final List<_ToolDef?> _tools = [
  const _ToolDef(CustomIcon.cursor, 'Selection'),
  const _ToolDef(CustomIcon.transform, 'Transform'),
  const _ToolDef(CustomIcon.crop, 'Crop'),
  const _ToolDef(CustomIcon.brush, 'Paint'),
  const _ToolDef(CustomIcon.penTool, 'Pen'),
  const _ToolDef(CustomIcon.eraser, 'Eraser'),
  const _ToolDef(CustomIcon.colorPicker, 'Color Picker'),
  const _ToolDef(CustomIcon.paintBucket, 'Fill Bucket'),
  const _ToolDef(CustomIcon.gradientRect, 'Gradient'),
  const _ToolDef(CustomIcon.shapeRect, 'Shapes'),
  const _ToolDef(CustomIcon.textLetter, 'Text'),
  const _ToolDef(CustomIcon.lasso, 'Lasso'),
  const _ToolDef(CustomIcon.selectArea, 'Area Select'),
  const _ToolDef(CustomIcon.magnifyingGlass, 'Zoom'),
  const _ToolDef(CustomIcon.droplet, 'Blur'),
  const _ToolDef(CustomIcon.handMovingRight, 'Smudge'),
  const _ToolDef(CustomIcon.lightbulb, 'Auto-Lighting'),
  const _ToolDef(CustomIcon.skeleton, 'Skeletal Mesh'),
  const _ToolDef(CustomIcon.ruler, 'Ruler'),
];

class Toolbar extends StatefulWidget {
  const Toolbar({super.key, this.onToolChanged, this.onColorsChanged});

  final ValueChanged<int>? onToolChanged;
  final ValueChanged<ToolbarColorSnapshot>? onColorsChanged;

  @override
  State<Toolbar> createState() => _ToolbarState();
}

class _ToolbarState extends State<Toolbar> {
  static const String _colorPickerRegionGroup = 'toolbar-color-picker';

  int _selectedTool = 0;
  late final ToolbarColorState _colorState;
  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(debugLabel: 'toolbar-color-picker');

  // Popover reuse: track the open picker so clicking the other swatch
  // just switches slot instead of close-then-reopen.
  OverlayCompleter<void>? _pickerCompleter;
  ColorSlot _pickerSlot = ColorSlot.primary;
  ValueNotifier<ColorDerivative>? _pickerValueNotifier;

  @override
  void initState() {
    super.initState();
    _colorState = ToolbarColorState();
    _colorState.addListener(_onColorStateChanged);
  }

  @override
  void dispose() {
    _colorState.removeListener(_onColorStateChanged);
    _pickerValueNotifier?.dispose();
    super.dispose();
  }

  void _onColorStateChanged() {
    widget.onColorsChanged?.call(_colorState.toSnapshot());
  }

  void _onToolSelected(int index) {
    setState(() => _selectedTool = index);
    widget.onToolChanged?.call(index);
  }

  void _openColorPicker(BuildContext context, ColorSlot slot) {
    // If a popover is already open, just switch its slot/value.
    if (_pickerCompleter != null && !_pickerCompleter!.isCompleted) {
      _pickerSlot = slot;
      _colorState.setActiveSlot(slot);
      _pickerOverlayKey.currentState?.anchorContext = context;
      _pickerValueNotifier?.value = slot == ColorSlot.primary
          ? _colorState.primary
          : _colorState.secondary;
      return;
    }

    _pickerSlot = slot;
    _colorState.setActiveSlot(slot);

    _pickerValueNotifier?.dispose();
    _pickerValueNotifier = ValueNotifier(
      slot == ColorSlot.primary ? _colorState.primary : _colorState.secondary,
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
            ? _colorState.primary
            : _colorState.secondary,
        externalValue: _pickerValueNotifier,
        onChanging: (color) {
          _colorState.setSlotColor(_pickerSlot, color, commit: false);
        },
        onChanged: (color) {
          _colorState.setSlotColor(_pickerSlot, color, commit: true);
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
    _colorState.applyToActiveSlot(color, commit: true);
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      width: AppDims.toolbarWidth,
      color: colors.panel,
      child: SingleChildScrollView(
        padding: const EdgeInsets.fromLTRB(5, 13, 5, 5),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            const SectionLabel('TOOLS'),
            const SizedBox(height: 13),
            _buildToolGrid(),
            const SizedBox(height: 13),
            const SectionLabel('COLORS'),
            const SizedBox(height: 13),
            TapRegion(
              groupId: _colorPickerRegionGroup,
              child: ListenableBuilder(
                listenable: _colorState.colorListenable,
                builder: (context, _) => _buildColorSwatch(colors),
              ),
            ),
            const SizedBox(height: 13),
            const SectionLabel('Last Used'),
            const SizedBox(height: 13),
            ListenableBuilder(
              listenable: _colorState.historyListenable,
              builder: (context, _) => _buildLastUsedGrid(colors),
            ),
          ],
        ),
      ),
    );
  }

  Widget _buildToolGrid() {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(_tools.length, (i) {
        final tool = _tools[i];
        if (tool == null) {
          return const SizedBox(
            width: AppDims.toolSize,
            height: AppDims.toolSize,
          );
        }
        return AppIconButton(
          tool.asset,
          tooltip: tool.tooltip,
          size: AppDims.toolSize,
          selected: _selectedTool == i,
          preserveIconColors: tool.asset == CustomIcon.gradientRect,
          onClick: () => _onToolSelected(i),
        );
      }),
    );
  }

  Widget _buildColorSwatch(ColorScheme colors) {
    return SizedBox(
      height: 92,
      child: Stack(
        clipBehavior: Clip.none,
        children: [
          const Positioned(left: 0, top: 19, child: _ToolbarLabel('Primary')),
          Positioned(
            left: 56,
            top: 0,
            child: _ColorSwatch(
              color: _colorState.primary,
              tooltip: 'Primary color',
              onTap: (context) => _openColorPicker(context, ColorSlot.primary),
            ),
          ),
          Positioned(
            left: 83,
            top: 29,
            child: _ColorSwatch(
              color: _colorState.secondary,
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
              onClick: () => _colorState.swapPrimarySecondary(),
            ),
          ),
          Positioned(
            left: 12,
            top: 48,
            child: const _ToolbarLabel('Secondary'),
          ),
        ],
      ),
    );
  }

  Widget _buildLastUsedGrid(ColorScheme colors) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(12, (i) {
        final color = i < _colorState.lastUsed.length
            ? _colorState.lastUsed[i]
            : null;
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

class _ToolbarLabel extends StatelessWidget {
  final String text;

  const _ToolbarLabel(this.text);

  @override
  Widget build(BuildContext context) {
    return Text(
      text,
      textAlign: TextAlign.center,
      style: GoogleFonts.inriaSans(
        color: ColorScheme.of(context).foreground,
        fontSize: 14,
        fontWeight: FontWeight.w700,
      ),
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
    return Tooltip(
      tooltip: (context) => Text(tooltip),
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

