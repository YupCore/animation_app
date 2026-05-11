import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushBoolField extends StatelessWidget {
  const BrushBoolField({
    required this.fieldId,
    required this.label,
    required this.value,
    required this.onChanged,
    super.key,
  });

  final String fieldId;
  final String label;
  final bool value;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    return BrushControlRow(
      label: label,
      child: Align(
        alignment: Alignment.centerRight,
        child: EditorSwitch(
          key: Key('brush-$fieldId-bool'),
          value: value,
          onChanged: onChanged,
        ),
      ),
    );
  }
}
