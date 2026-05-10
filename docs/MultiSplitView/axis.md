## You can split the Widget horizontally or vertically, creating distinct areas.

# Horizontal
## This is the default axis.

```dart
import 'package:flutter/material.dart';
import 'package:multi_split_view/multi_split_view.dart';

class HorizontalExample extends StatelessWidget {
  const HorizontalExample({Key? key}) : super(key: key);

  @override
  Widget build(BuildContext context) {
    return MultiSplitView(initialAreas: [
      Area(builder: (context, area) => Draft.blue()),
      Area(builder: (context, area) => Draft.yellow()),
      Area(builder: (context, area) => Draft.green())
    ]);
  }
}
```
# Vertical
```dart
import 'package:flutter/material.dart';
import 'package:multi_split_view/multi_split_view.dart';

class HorizontalExample extends StatelessWidget {
  const HorizontalExample({Key? key}) : super(key: key);

  @override
  Widget build(BuildContext context) {
    return MultiSplitView(initialAreas: [
      Area(builder: (context, area) => Draft.blue()),
      Area(builder: (context, area) => Draft.yellow()),
      Area(builder: (context, area) => Draft.green())
    ]);
  }
}
```
# Combining both
```dart
import 'package:flutter/material.dart';
import 'package:multi_split_view/multi_split_view.dart';

class CombineExample extends StatelessWidget {
  const CombineExample({Key? key}) : super(key: key);

  @override
  Widget build(BuildContext context) {
    return MultiSplitView(axis: Axis.vertical, initialAreas: [
      Area(
          builder: (context, area) => MultiSplitView(initialAreas: [
                Area(builder: (context, area) => Draft.blue()),
                Area(builder: (context, area) => Draft.yellow()),
                Area(builder: (context, area) => Draft.green())
              ])),
      Area(builder: (context, area) => Draft.orange())
    ]);
  }
}
```