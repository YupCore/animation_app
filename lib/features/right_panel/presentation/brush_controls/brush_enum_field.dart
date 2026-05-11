import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushEnumField<T extends Enum> extends StatelessWidget {
  const BrushEnumField({
    required this.label,
    required this.value,
    required this.values,
    required this.labelBuilder,
    required this.onChanged,
    super.key,
  });

  final String label;
  final T value;
  final List<T> values;
  final String Function(T value) labelBuilder;
  final ValueChanged<T> onChanged;

  @override
  Widget build(BuildContext context) {
    return BrushControlRow(
      label: label,
      child: BrushControlFrame(
        child: Select<T>(
          value: value,
          itemBuilder: (context, item) => Text(labelBuilder(item)),
          onChanged: (next) {
            if (next != null) onChanged(next);
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final item in values)
                  SelectItemButton(
                    value: item,
                    child: Text(labelBuilder(item)),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}
