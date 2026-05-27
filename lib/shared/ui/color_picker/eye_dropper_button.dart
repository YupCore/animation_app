import 'package:shadcn_flutter/shadcn_flutter.dart';

class EyeDropperButton extends StatelessWidget {
  const EyeDropperButton({
    required this.pickColor,
    required this.onPicked,
    super.key,
  });

  final Future<Color?> Function()? pickColor;
  final ValueChanged<Color> onPicked;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(top: 13),
      child: IconButton.outline(
        icon: const Icon(Icons.colorize),
        onPressed: pickColor == null
            ? null
            : () async {
                final result = await pickColor!();
                if (result != null) {
                  onPicked(result);
                }
              },
      ),
    );
  }
}
