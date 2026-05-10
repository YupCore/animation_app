# Controller
```dart
final TabbedViewController _controller = TabbedViewController([
  TabData(id: 'tab1', text: 'Tab 1', value: 1),
  TabData(id: 'tab2', text: 'Tab 2', value: 2)
]);
```
# Drag Target
```dart
import 'package:flutter/material.dart';
import 'package:tabbed_view/tabbed_view.dart';

class TabDragTarget extends StatefulWidget {
  @override
  State<StatefulWidget> createState() => TabDragTargetState();
}

class TabDragTargetState extends State<TabDragTarget> {
  dynamic _acceptedData;

  @override
  Widget build(BuildContext context) {
    return DragTarget<DraggableTabData>(
      builder: (
        BuildContext context,
        List<dynamic> accepted,
        List<dynamic> rejected,
      ) {
        return Container(
          padding: EdgeInsets.all(8),
          color: Colors.yellow[100],
          child: Center(
              child: ListTile(
                  title: Text('Drop here'),
                  subtitle: Text('Last tab value: ${_acceptedData ?? ''}'))),
        );
      },
      onAcceptWithDetails: (details) {
        final DraggableTabData data = details.data;
        setState(() {
          _acceptedData = data.tab.value;
        });
      },
    );
  }
}
```