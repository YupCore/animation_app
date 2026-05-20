import 'package:docking/docking.dart';
import 'package:docking/src/internal/widgets/drop/content_wrapper.dart';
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

  testWidgets('docking drop anchors only exist while docking drag is active', (
    tester,
  ) async {
    final layout = DockingLayout(
      root: DockingItem(
        id: 'item',
        name: 'Item',
        widget: const Text('Item content'),
      ),
    );
    final item = layout.root! as DockingItem;

    await tester.pumpWidget(
      MaterialApp(
        home: SizedBox(
          width: 400,
          height: 300,
          child: ItemContentWrapper(
            layout: layout,
            listener: (_) {},
            dropAnchorsEnabled: false,
            dockingItem: item,
            child: const Text('Item content'),
          ),
        ),
      ),
    );

    expect(find.text('Item content'), findsOneWidget);
    expect(_itemDropAnchors(), findsNothing);

    await tester.pumpWidget(
      MaterialApp(
        home: SizedBox(
          width: 400,
          height: 300,
          child: ItemContentWrapper(
            layout: layout,
            listener: (_) {},
            dropAnchorsEnabled: true,
            dockingItem: item,
            child: const Text('Item content'),
          ),
        ),
      ),
    );

    expect(find.text('Item content'), findsOneWidget);
    expect(_itemDropAnchors(), findsNWidgets(4));
  });
}

Finder _itemDropAnchors() {
  return find.byWidgetPredicate(
    (widget) => widget.runtimeType.toString() == 'ItemDropAnchorWidget',
    description: 'ItemDropAnchorWidget',
  );
}
