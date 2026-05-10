# When the total area size is smaller than the available space and there is no flex area to fill that space, it is necessary to stretch according to the policy.
## Stretching will occur even if the maximum limit is set.

overflow areas
```dart
MultiSplitViewController controller = MultiSplitViewController(areas: [
  Area(size: 100, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(size: 100, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      size: 50,
      max: 100,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
```
3 children
```dart
MultiSplitView view =
    MultiSplitView(resizable: false, controller: controller);
```

“green” can shrink, but not stretch, as it is already abovethe maximum.

# Underflow Policy
## You can change the resizing policy by setting SizeUnderflowPolicy.
There are the following options:
- stretchFirst
- stretchLast (default)
- stretchAll

Underflow areas
```dart
MultiSplitViewController controller2 = MultiSplitViewController(areas: [
  Area(size: 100, builder: (context, area) => Draft.blue(), data: 'blue'),
  Area(size: 100, builder: (context, area) => Draft.yellow(), data: 'yellow'),
  Area(
      size: 50,
      max: 100,
      builder: (context, area) => Draft.green(),
      data: 'green')
]);
```
3 children
```dart
MultiSplitView view = MultiSplitView(
    resizable: false,
    controller: controller2,
    sizeUnderflowPolicy: SizeUnderflowPolicy.stretchFirst);
```