import 'package:flutter/foundation.dart';

enum TimelineGraphViewportCommand { fitAll, fitSelection }

class TimelineGraphViewportController extends ChangeNotifier {
  TimelineGraphViewportCommand? _pendingCommand;
  int _commandVersion = 0;

  TimelineGraphViewportCommand? get pendingCommand => _pendingCommand;

  int get commandVersion => _commandVersion;

  void requestFitAll() {
    _pendingCommand = TimelineGraphViewportCommand.fitAll;
    _commandVersion += 1;
    notifyListeners();
  }

  void requestFitSelection() {
    _pendingCommand = TimelineGraphViewportCommand.fitSelection;
    _commandVersion += 1;
    notifyListeners();
  }
}
