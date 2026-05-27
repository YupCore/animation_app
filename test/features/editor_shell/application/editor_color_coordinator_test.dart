import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('primary toolbar commit syncs brush color', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    const color = EditorColor(0xFF3366AA);
    await container
        .read(editorColorCoordinatorProvider)
        .commitToolbarSlotColor(ColorSlot.primary, color, commit: true);

    final toolbarState = container.read(toolbarControllerProvider);
    final brushState = container.read(rightPanelBrushControllerProvider);
    expect(toolbarState.primary, color);
    expect(brushState.settings.color.r, closeTo(0x33 / 255.0, 0.0001));
    expect(brushState.settings.color.g, closeTo(0x66 / 255.0, 0.0001));
    expect(brushState.settings.color.b, closeTo(0xAA / 255.0, 0.0001));
  });

  test('secondary toolbar commit does not sync brush color', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    const primary = EditorColor(0xFF112233);
    await container
        .read(editorColorCoordinatorProvider)
        .commitToolbarSlotColor(ColorSlot.primary, primary, commit: true);
    final before = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .color;

    const secondary = EditorColor(0xFFAABBCC);
    await container
        .read(editorColorCoordinatorProvider)
        .commitToolbarSlotColor(ColorSlot.secondary, secondary, commit: true);

    final toolbarState = container.read(toolbarControllerProvider);
    final after = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .color;
    expect(toolbarState.secondary, secondary);
    expect(after.r, closeTo(before.r, 0.0001));
    expect(after.g, closeTo(before.g, 0.0001));
    expect(after.b, closeTo(before.b, 0.0001));
    expect(after.a, closeTo(before.a, 0.0001));
  });

  test('swapping toolbar colors syncs new primary to brush color', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    const primary = EditorColor(0xFF112233);
    const secondary = EditorColor(0xFFAABBCC);
    final coordinator = container.read(editorColorCoordinatorProvider);

    await coordinator.commitToolbarSlotColor(
      ColorSlot.primary,
      primary,
      commit: true,
    );
    await coordinator.commitToolbarSlotColor(
      ColorSlot.secondary,
      secondary,
      commit: true,
    );

    await coordinator.swapToolbarPrimarySecondary();

    final toolbarState = container.read(toolbarControllerProvider);
    final brushColor = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .color;

    expect(toolbarState.primary, secondary);
    expect(toolbarState.secondary, primary);
    expect(brushColor.r, closeTo(0xAA / 255.0, 0.0001));
    expect(brushColor.g, closeTo(0xBB / 255.0, 0.0001));
    expect(brushColor.b, closeTo(0xCC / 255.0, 0.0001));
  });

  test('brush color commit syncs brush state and toolbar primary', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    const brushColor = BrushColor(r: 0.25, g: 0.5, b: 0.75, a: 1.0);
    await container
        .read(editorColorCoordinatorProvider)
        .commitBrushColor(brushColor);

    final brushState = container.read(rightPanelBrushControllerProvider);
    final toolbarState = container.read(toolbarControllerProvider);
    expect(brushState.settings.color, brushColor);
    expect(toolbarState.primary, const EditorColor(0xFF4080BF));
  });

  test('toolbar color commit undoes and redoes brush sync', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);
    final coordinator = container.read(editorColorCoordinatorProvider);

    await coordinator.commitToolbarSlotColor(
      ColorSlot.primary,
      const EditorColor(0xFF3366AA),
      commit: true,
    );
    await container.read(editorHistoryControllerProvider.notifier).undo();
    expect(
      container.read(toolbarControllerProvider).primary,
      EditorColor.black,
    );

    await container.read(editorHistoryControllerProvider.notifier).redo();
    expect(
      container.read(toolbarControllerProvider).primary,
      const EditorColor(0xFF3366AA),
    );
    expect(
      container.read(rightPanelBrushControllerProvider).settings.color.b,
      closeTo(0xAA / 255.0, 0.0001),
    );
  });

  test('global primary pick commits toolbar and brush color', () async {
    final picker = _FakeGlobalColorPickerClient(const EditorColor(0xFF884422));
    final container = ProviderContainer.test(
      overrides: [globalColorPickerClientProvider.overrideWithValue(picker)],
    );
    addTearDown(container.dispose);

    final picked = await container
        .read(editorColorCoordinatorProvider)
        .pickGlobalPrimaryColor();

    expect(picked, const EditorColor(0xFF884422));
    expect(
      container.read(toolbarControllerProvider).primary,
      const EditorColor(0xFF884422),
    );
    final brushColor = container
        .read(rightPanelBrushControllerProvider)
        .settings
        .color;
    expect(brushColor.r, closeTo(0x88 / 255.0, 0.0001));
    expect(brushColor.g, closeTo(0x44 / 255.0, 0.0001));
    expect(brushColor.b, closeTo(0x22 / 255.0, 0.0001));
  });

  test('cancelled global primary pick leaves color unchanged', () async {
    final picker = _FakeGlobalColorPickerClient(null);
    final container = ProviderContainer.test(
      overrides: [globalColorPickerClientProvider.overrideWithValue(picker)],
    );
    addTearDown(container.dispose);

    final picked = await container
        .read(editorColorCoordinatorProvider)
        .pickGlobalPrimaryColor();

    expect(picked, isNull);
    expect(
      container.read(toolbarControllerProvider).primary,
      EditorColor.black,
    );
  });
}

class _FakeGlobalColorPickerClient extends GlobalColorPickerClient {
  const _FakeGlobalColorPickerClient(this.color);

  final EditorColor? color;

  @override
  Future<EditorColor?> pickGlobalColor() async => color;
}
