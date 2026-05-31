import 'package:shadcn_flutter/shadcn_flutter.dart';

class EyeDropperButton extends StatefulWidget {
  const EyeDropperButton({
    required this.pickColor,
    required this.onPicked,
    super.key,
  });

  final Future<Color?> Function()? pickColor;
  final ValueChanged<Color> onPicked;

  @override
  State<EyeDropperButton> createState() => _EyeDropperButtonState();
}

class _EyeDropperButtonState extends State<EyeDropperButton> {
  bool _isPicking = false;

  Future<void> _pick() async {
    final pickColor = widget.pickColor;
    if (_isPicking || pickColor == null) {
      return;
    }

    setState(() => _isPicking = true);
    try {
      final result = await pickColor();
      if (!mounted || result == null) {
        return;
      }
      widget.onPicked(result);
    } catch (error, stackTrace) {
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'color_picker',
          context: ErrorDescription('while picking a global color'),
        ),
      );
    } finally {
      if (mounted) {
        setState(() => _isPicking = false);
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(top: 13),
      child: IconButton.outline(
        icon: Icon(_isPicking ? Icons.hourglass_empty : Icons.colorize),
        onPressed: widget.pickColor == null || _isPicking ? null : _pick,
      ),
    );
  }
}
