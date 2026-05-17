import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/dense_brush_text_field.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushTextField extends StatefulWidget {
  const BrushTextField({
    required this.label,
    required this.value,
    required this.onChanged,
    this.fieldId,
    super.key,
  });

  final String label;
  final String value;
  final ValueChanged<String> onChanged;
  final String? fieldId;

  @override
  State<BrushTextField> createState() => _BrushTextFieldState();
}

class _BrushTextFieldState extends State<BrushTextField> {
  late final TextEditingController _controller;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value);
  }

  @override
  void didUpdateWidget(covariant BrushTextField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focused && oldWidget.value != widget.value) {
      _controller.text = widget.value;
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return BrushControlRow(
      label: widget.label,
      child: Focus(
        onFocusChange: (focused) => _focused = focused,
        child: DenseBrushTextField(
          fieldKey: widget.fieldId == null
              ? null
              : Key('brush-${widget.fieldId}-input'),
          controller: _controller,
          onChanged: widget.onChanged,
        ),
      ),
    );
  }
}
