import 'package:shadcn_flutter/shadcn_flutter.dart';

class EyeDropperButton extends StatelessWidget {
  const EyeDropperButton({required this.onPicked, super.key});

  final ValueChanged<Color> onPicked;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(top: 13),
      child: IconButton.outline(
        icon: const Icon(Icons.colorize),
        onPressed: () async {
          final result = await pickColorFromScreen(context);
          if (result != null) {
            onPicked(result);
          }
        },
      ),
    );
  }
}
