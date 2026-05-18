import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';

Future<List<String>> captureRebuildLogs(
  WidgetTester tester,
  Future<void> Function() action,
) async {
  final logs = <String>[];
  final previousDebugPrint = debugPrint;
  debugPrint = (String? message, {int? wrapWidth}) {
    if (message != null) {
      logs.add(message);
    }
  };
  debugPrintRebuildDirtyWidgets = true;
  try {
    await action();
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 100));
  } finally {
    debugPrintRebuildDirtyWidgets = false;
    debugPrint = previousDebugPrint;
  }
  return logs;
}

int rebuildCount(List<String> logs, String widgetName) {
  final pattern = RegExp(
    '^(?:Rebuilding|Building) ${RegExp.escape(widgetName)}(?:\$|[\\[(])',
  );
  return logs.where((line) => pattern.hasMatch(line)).length;
}

void expectNoRebuilds(List<String> logs, List<String> widgetNames) {
  for (final widgetName in widgetNames) {
    expect(
      rebuildCount(logs, widgetName),
      0,
      reason: '$widgetName rebuilt from unrelated state churn',
    );
  }
}
