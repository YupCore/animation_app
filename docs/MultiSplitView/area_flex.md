# Determines the proportion in which an area should fill the available space.
## The available space refers to the total space within the layout, excluding any areas configured with fixed sizes in pixels.

```dart
var controller = MultiSplitViewController(areas: [
  Area(flex: 1, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(flex: 3, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(flex: 1, builder: (context, area) => Draft.green(), data: 'green')
]);

var view = MultiSplitView(controller: controller);
```

# Max/Min
```dart
var controller = MultiSplitViewController(areas: [
  Area(
      flex: 2,
      min: 1,
      builder: (context, area) => Draft.blue(),
      data: 'blue'),
  Area(flex: 2, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      flex: 1,
      max: 3,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
var view = MultiSplitView(controller: controller);
```