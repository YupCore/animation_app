import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class DenseBrushTextField extends StatelessWidget {
  const DenseBrushTextField({
    required this.controller,
    required this.onChanged,
    super.key,
    this.fieldKey,
    this.inputFormatters,
    this.textAlign = TextAlign.start,
    this.onSubmitted,
  });

  final Key? fieldKey;
  final TextEditingController controller;
  final ValueChanged<String> onChanged;
  final ValueChanged<String>? onSubmitted;
  final List<TextInputFormatter>? inputFormatters;
  final TextAlign textAlign;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: brushControlHeight,
      child: TextField(
        key: fieldKey,
        controller: controller,
        textAlign: textAlign,
        style: const TextStyle(fontSize: 13, height: 1.2),
        inputFormatters: inputFormatters,
        onChanged: onChanged,
        onSubmitted: onSubmitted,
      ),
    );
  }
}
