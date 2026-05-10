import 'package:docking/docking.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  testWidgets('docking split builder uses local child order', (tester) async {
    final layout = DockingLayout(
      root: DockingColumn([
        DockingRow([
          DockingItem(
            id: 'left',
            name: 'Left',
            widget: const Text('Left content'),
          ),
          DockingItem(
            id: 'center',
            name: 'Center',
            widget: const Text('Center content'),
          ),
        ]),
        DockingItem(
          id: 'bottom',
          name: 'Bottom',
          widget: const Text('Bottom content'),
        ),
      ]),
    );

    await tester.pumpWidget(
      MaterialApp(
        home: SizedBox(width: 800, height: 600, child: Docking(layout: layout)),
      ),
    );

    expect(tester.takeException(), isNull);
    expect(find.text('Left content'), findsOneWidget);
    expect(find.text('Center content'), findsOneWidget);
    expect(find.text('Bottom content'), findsOneWidget);
  });
}
