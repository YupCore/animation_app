## Flutter has some problems with drawing straight lines. Example: https://github.com/flutter/flutter/issues/14288
## An alternative solution to minimize the problem is to round the coordinates to integer values. As a side effect, some areas may stretch or shrink slightly as the divider is dragged.

# Workaround off
```dart
MultiSplitView view = MultiSplitView(initialAreas: [
  Area(builder: (context, area) => Draft.blue()),
  Area(builder: (context, area) => Draft.yellow()),
  Area(builder: (context, area) => Draft.green()),
  Area(builder: (context, area) => Draft.orange())
]);
```

# Workaround on
```dart
MultiSplitView view =
    MultiSplitView(antiAliasingWorkaround: true, initialAreas: [
  Area(builder: (context, area) => Draft.blue()),
  Area(builder: (context, area) => Draft.yellow()),
  Area(builder: (context, area) => Draft.green()),
  Area(builder: (context, area) => Draft.orange())
]);
```