import 'package:shadcn_flutter/shadcn_flutter.dart';

enum ColorSlot { primary, secondary }

@immutable
class ToolbarColorSnapshot {
  final ColorDerivative primary;
  final ColorDerivative secondary;

  const ToolbarColorSnapshot({required this.primary, required this.secondary});
}

class ToolbarColorState extends ChangeNotifier {
  static const int historyCapacity = 12;

  ColorDerivative _primary = ColorDerivative.fromColor(Colors.black);
  ColorDerivative _secondary = ColorDerivative.fromColor(Colors.white);
  ColorSlot _activeSlot = ColorSlot.primary;
  final List<ColorDerivative> _lastUsed = [];

  ColorDerivative get primary => _primary;
  ColorDerivative get secondary => _secondary;
  ColorSlot get activeSlot => _activeSlot;
  List<ColorDerivative> get lastUsed => List.unmodifiable(_lastUsed);

  void setActiveSlot(ColorSlot slot) {
    if (_activeSlot != slot) {
      _activeSlot = slot;
      notifyListeners();
    }
  }

  void setSlotColor(
    ColorSlot slot,
    ColorDerivative color, {
    bool commit = false,
  }) {
    if (slot == ColorSlot.primary) {
      _primary = color;
    } else {
      _secondary = color;
    }
    if (commit) {
      _pushHistory(color);
    }
    notifyListeners();
  }

  void applyToActiveSlot(ColorDerivative color, {bool commit = true}) {
    setSlotColor(_activeSlot, color, commit: commit);
  }

  void swapPrimarySecondary() {
    final tmp = _primary;
    _primary = _secondary;
    _secondary = tmp;
    notifyListeners();
  }

  void _pushHistory(ColorDerivative color) {
    _lastUsed.removeWhere(
      (c) => c.toColor().toARGB32() == color.toColor().toARGB32(),
    );
    _lastUsed.insert(0, color);
    if (_lastUsed.length > historyCapacity) {
      _lastUsed.removeLast();
    }
  }

  ToolbarColorSnapshot toSnapshot() =>
      ToolbarColorSnapshot(primary: _primary, secondary: _secondary);
}
