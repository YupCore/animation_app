import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/app_dimensions.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:animation_app/widgets/shared/app_icon_button.dart';
import 'package:animation_app/widgets/shared/section_label.dart';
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
      width: 150,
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
            _buildColorSwatch(),
            const SizedBox(height: 13),
            const SectionLabel('Last used'),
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

  Widget _buildColorSwatch() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            const Text('Primary').bold.small,
            const Spacer(),
            AppIconButton(
              CustomIcon.convert,
              hoverGlow: true,
              size: 20,
              tooltip: 'Swap colors',
              onClick: _swapColors,
            ),
          ],
        ),
        const SizedBox(height: 6),
        ColorInput(
          value: _primaryColor!,
          onChanged: (c) => setState(() => _primaryColor = c),
          showAlpha: false,
          enableEyeDropper: false,
          showHistory: false,
        ),
        const SizedBox(height: 10),
        const Text('Secondary').bold.small,
        const SizedBox(height: 6),
        ColorInput(
          value: _secondaryColor!,
          onChanged: (c) => setState(() => _secondaryColor = c),
          showAlpha: false,
          enableEyeDropper: false,
          showHistory: false,
        ),
      ],
    );
  }

  Widget _buildLastUsedGrid(ColorScheme colors) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(
        12,
        (_) => Container(
          width: AppDims.toolSize,
          height: AppDims.toolSize,
          color: colors.muted,
        ),
      ),
    );
  }
}
