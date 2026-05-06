import 'package:shadcn_flutter/shadcn_flutter.dart';

class EditorPanelHeader extends StatelessWidget {
  final double height;
  final Color color;
  final EdgeInsetsGeometry padding;
  final Widget child;

  const EditorPanelHeader({
    super.key,
    required this.height,
    required this.color,
    this.padding = EdgeInsets.zero,
    required this.child,
  });

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: height,
      child: ColoredBox(
        color: color,
        child: Padding(padding: padding, child: child),
      ),
    );
  }
}
