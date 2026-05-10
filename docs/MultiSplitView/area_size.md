# Determines the fixed size in pixels.

```dart
var controller = MultiSplitViewController(areas: [
  Area(size: 50, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(flex: 1, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(flex: 1, builder: (context, area) => Draft.green(), data: 'green')
]);
```

## Note that resizing area "blue" implies resizing all other flex areas as they fill the available space.

# Max/Min

```dart
var controller = MultiSplitViewController(areas: [
  Area(
      size: 50,
      max: 250,
      min: 20,
      builder: (context, area) => Draft.blue(),
      data: 'blue'),
  Area(flex: 1, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(flex: 1, builder: (context, area) => Draft.green(), data: 'green')
]);
```