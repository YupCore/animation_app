import 'package:flutter/foundation.dart';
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
  final ValueNotifier<int> _colorRevision = ValueNotifier(0);
  final ValueNotifier<int> _historyRevision = ValueNotifier(0);

  ColorDerivative get primary => _primary;
  ColorDerivative get secondary => _secondary;
  ColorSlot get activeSlot => _activeSlot;
  List<ColorDerivative> get lastUsed => List.unmodifiable(_lastUsed);
  ValueListenable<int> get colorListenable => _colorRevision;
  ValueListenable<int> get historyListenable => _historyRevision;

  void setActiveSlot(ColorSlot slot) {
    _activeSlot = slot;
  }

  void setSlotColor(
    ColorSlot slot,
    ColorDerivative color, {
    bool commit = false,
  }) {
    final previous = slot == ColorSlot.primary ? _primary : _secondary;
    if (previous == color) {
      return;
    }

    if (slot == ColorSlot.primary) {
      _primary = color;
    } else {
      _secondary = color;
    }

    _bumpColorRevision();

    if (commit) {
      final historyChanged = _pushHistory(color);
      if (historyChanged) {
        _historyRevision.value += 1;
      }
    }
  }

  void applyToActiveSlot(ColorDerivative color, {bool commit = true}) {
    setSlotColor(_activeSlot, color, commit: commit);
  }

  void swapPrimarySecondary() {
    if (_primary == _secondary) {
      return;
    }
    final tmp = _primary;
    _primary = _secondary;
    _secondary = tmp;
    _bumpColorRevision();
  }

  bool _pushHistory(ColorDerivative color) {
    final colorArgb = color.toColor().toARGB32();
    if (_lastUsed.isNotEmpty &&
        _lastUsed.first.toColor().toARGB32() == colorArgb) {
      return false;
    }

    _lastUsed.removeWhere((c) => c.toColor().toARGB32() == colorArgb);
    _lastUsed.insert(0, color);
    if (_lastUsed.length > historyCapacity) {
      _lastUsed.removeLast();
    }
    return true;
  }

  void _bumpColorRevision() {
    _colorRevision.value += 1;
    notifyListeners();
  }

  @override
  void dispose() {
    _colorRevision.dispose();
    _historyRevision.dispose();
    super.dispose();
  }

  ToolbarColorSnapshot toSnapshot() =>
      ToolbarColorSnapshot(primary: _primary, secondary: _secondary);
}
