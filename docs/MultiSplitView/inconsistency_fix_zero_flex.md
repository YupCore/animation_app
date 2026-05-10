# If the total flex of the areas is 0, each flex will be changed to 1.
## The max value will be reset to null.
total flex 0
```dart
MultiSplitViewController controller = MultiSplitViewController(areas: [
  Area(size: 100, data: 'A'),
  Area(flex: 0, data: 'B'),
  Area(flex: 0, max: 2, data: 'C')
]);
```