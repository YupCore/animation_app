import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/app_dimensions.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:animation_app/widgets/shared/app_icon_button.dart';
import 'package:animation_app/widgets/shared/section_label.dart';
import 'package:flutter/material.dart';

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

  @override
  Widget build(BuildContext context) {
    return Container(
      width: 150,
      color: kBgPanel,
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
            _buildLastUsedGrid(),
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
          iconColor: tool.asset == CustomIcon.gradientRect
              ? null
              : Colors.white,
          onClick: () => setState(() => _selectedTool = i),
        );
      }),
    );
  }

  Widget _buildColorSwatch() {
    return SizedBox(
      height: 68,
      child: Stack(
        children: [
          // Secondary (black) — behind, lower-right
          Positioned(
            left: 77,
            top: 29,
            child: Container(
              width: AppDims.toolSize,
              height: AppDims.toolSize,
              decoration: BoxDecoration(
                color: Colors.black,
                border: Border.all(color: Colors.white, width: 2),
              ),
            ),
          ),
          // Primary (white) — front, upper
          Positioned(
            left: 50,
            top: 0,
            child: Container(
              width: AppDims.toolSize,
              height: AppDims.toolSize,
              decoration: BoxDecoration(
                color: Colors.white,
                border: Border.all(color: Colors.black, width: 2),
              ),
            ),
          ),
          Positioned(
            left: 95,
            top: 3,
            child: AppIconButton(
              CustomIcon.convert,
              hoverGlow: true,
              size: 20,
              onClick: () {},
            ),
          ),
          const Positioned(
            left: 0,
            top: 12,
            child: Text(
              'Primary',
              style: TextStyle(
                color: Colors.white,
                fontSize: 13,
                fontWeight: FontWeight.bold,
              ),
            ),
          ),
          const Positioned(
            left: 9,
            top: 46,
            child: Text(
              'Secondary',
              style: TextStyle(
                color: Colors.white,
                fontSize: 11,
                fontWeight: FontWeight.bold,
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildLastUsedGrid() {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(
        12,
        (_) => Container(
          width: AppDims.toolSize,
          height: AppDims.toolSize,
          color: const Color(0xFFD9D9D9),
        ),
      ),
    );
  }
}
