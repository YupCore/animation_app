# The id is used as an internal Key. It will never be null and must be unique in the layout.

## You need to reuse the id if you want to maintain the area state when reconfiguring areas in the controller.

```dart
_controller.areas = [
  Area(id: 1, flex: 1, builder: (c, a) => Container()),
  Area(id: 2, flex: 2, builder: (c, a) => Container())
];
```
or
```dart
dynamic oldId1 = _controller.areas[0].id;
dynamic oldId2 = _controller.areas[1].id;
_controller.areas = [
  Area(id: oldId1, flex: 1, builder: (c, a) => Container()),
  Area(id: oldId2, flex: 2, builder: (c, a) => Container())
];
```