import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/app_dimensions.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:animation_app/widgets/shared/app_icon_button.dart';
import 'package:animation_app/widgets/shared/section_label.dart';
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
  const Toolbar({super.key});

  @override
  State<Toolbar> createState() => _ToolbarState();
}

class _ToolbarState extends State<Toolbar> {
  int _selectedTool = 0;
  ColorDerivative? _primaryColor;
  ColorDerivative? _secondaryColor;

  void _ensureColorInputs(ColorScheme colors) {
    _primaryColor ??= ColorDerivative.fromColor(colors.foreground);
    _secondaryColor ??= ColorDerivative.fromColor(colors.background);
  }

  void _swapColors() {
    setState(() {
      if (_primaryColor == null || _secondaryColor == null) return;
      final tmp = _primaryColor;
      _primaryColor = _secondaryColor;
      _secondaryColor = tmp;
    });
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    _ensureColorInputs(colors);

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
            _buildColorSwatch(colors),
            const SizedBox(height: 13),
            const SectionLabel('Last Used'),
            const SizedBox(height: 13),
            _buildLastUsedGrid(colors),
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
          onClick: () => setState(() => _selectedTool = i),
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
            child: _ToolbarColorInput(
              value: _primaryColor!,
              tooltip: 'Primary color',
              onChanged: (value) {
                setState(() => _primaryColor = value);
              },
            ),
          ),
          Positioned(
            left: 83,
            top: 29,
            child: _ToolbarColorInput(
              value: _secondaryColor!,
              tooltip: 'Secondary color',
              onChanged: (value) {
                setState(() => _secondaryColor = value);
              },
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
              onClick: _swapColors,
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
      children: List.generate(
        12,
        (_) => SizedBox.square(
          dimension: AppDims.toolSize,
          child: ColoredBox(color: colors.timelineClip),
        ),
      ),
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

class _ToolbarColorInput extends StatelessWidget {
  final ColorDerivative value;
  final String tooltip;
  final ValueChanged<ColorDerivative> onChanged;

  const _ToolbarColorInput({
    required this.value,
    required this.tooltip,
    required this.onChanged,
  });

  @override
  Widget build(BuildContext context) {
    return Tooltip(
      tooltip: (context) => Text(tooltip),
      child: ControlledColorInput(
        initialValue: value,
        onChanged: onChanged,
        onChanging: onChanged,

        // Keeps your toolbar clean.
        showLabel: false,

        // Most useful for editor colors.
        showAlpha: true,

        // Desktop/editor-style popover instead of a full dialog.
        promptMode: PromptMode.popover,

        // Usually fits better in a narrow vertical toolbar.
        orientation: Axis.vertical,

        // Nice for an animation/image editor.
        enableEyeDropper: true,

        // Start on HEX because precise color entry is useful.
        initialMode: ColorPickerMode.hex,

        // This is the important part:
        // your own swatch stays the visible trigger.
        placeholder: Container(
          width: AppDims.toolSize,
          height: AppDims.toolSize,
          decoration: BoxDecoration(
            color: value.toColor(),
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

        popoverAnchorAlignment: Alignment.topRight,
        popoverAlignment: Alignment.topLeft,
        popoverPadding: const EdgeInsets.all(8),
      ),
    );
  }
}
