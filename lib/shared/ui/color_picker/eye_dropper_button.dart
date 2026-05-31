import 'package:animation_app/shared/engine/bridge_transport_metrics.dart';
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
      _debugLog(
        'button ignored isPicking=$_isPicking hasPickColor=${pickColor != null}',
      );
      return;
    }

    _debugLog('button pressed; setting pending');
    setState(() => _isPicking = true);
    try {
      final result = await pickColor();
      if (!mounted || result == null) {
        _debugLog(
          'button pick completed mounted=$mounted resultNull=${result == null}',
        );
        return;
      }
      _debugLog(
        'button pick completed color=0x${result.toARGB32().toRadixString(16).padLeft(8, '0')}',
      );
      widget.onPicked(result);
      _debugLog('button onPicked invoked');
    } catch (error, stackTrace) {
      _debugLog('button pick error type=${error.runtimeType} value=$error');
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
        _debugLog('button pending cleared');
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

  void _debugLog(String message) {
    BridgeTransportMetrics.instance.recordDebug(
      'global_color_picker.button $message',
    );
  }
}
