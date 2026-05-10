# When the total size of the areas is greater than the available space, shrinking is necessary according to the policy.
## Shrinkage will occur even if the min value is set.
overflow areas
```dart
MultiSplitViewController controller = MultiSplitViewController(areas: [
  Area(size: 200, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(size: 200, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      size: 200,
      min: 100,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
```
3 children
```dart
MultiSplitView view =
    MultiSplitView(resizable: false, controller: controller);
```
"green" may expand but not shrink as it is already below the minimum.

# Overflow Policy
## You can change the resizing policy by setting SizeOverflowPolicy.
There are the following options:
- shrinkFirst
- shrinkLast (default)

overflow areas
```dart
MultiSplitViewController controller2 = MultiSplitViewController(areas: [
  Area(size: 200, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(size: 200, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      size: 200,
      min: 100,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
```
3 children
```dart
MultiSplitViewController controller2 = MultiSplitViewController(areas: [
  Area(size: 200, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(size: 200, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      size: 200,
      min: 100,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
```