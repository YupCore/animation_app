import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class SolidLayerSettingsDialogHost extends ConsumerWidget {
  const SolidLayerSettingsDialogHost({super.key});

  @override
  Widget build(widgets.BuildContext context, WidgetRef ref) {
    final dialogState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          open: state.solidLayerSettingsOpen,
          requestId: state.solidLayerSettingsRequestId,
          layerId: state.solidLayerSettingsLayerId,
        ),
      ),
    );
    if (!dialogState.open || dialogState.layerId == 0) {
      return const widgets.SizedBox.shrink();
    }
    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey(
          'timeline-solid-settings-window-${dialogState.requestId}',
        ),
        title: 'Solid Layer',
        preferredSize: const widgets.Size(360, 0),
        minSize: const widgets.Size(320, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey('timeline-solid-settings-surface'),
        titleBarKey: const widgets.ValueKey('timeline-solid-settings-titlebar'),
        onClose: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .closeSolidLayerSettings();
        },
        child: _SolidLayerSettingsBody(layerId: dialogState.layerId),
      ),
    );
  }
}

class _SolidLayerSettingsBody extends ConsumerStatefulWidget {
  const _SolidLayerSettingsBody({required this.layerId});

  final int layerId;

  @override
  ConsumerState<_SolidLayerSettingsBody> createState() =>
      _SolidLayerSettingsBodyState();
}

class _SolidLayerSettingsBodyState
    extends ConsumerState<_SolidLayerSettingsBody> {
  late final widgets.TextEditingController _nameController;
  EngineLayerSnapshot? _lastResolvedLayer;
  bool _nameCommitted = false;
  double? _draftOpacity;

  @override
  void initState() {
    super.initState();
    _nameController = widgets.TextEditingController();
  }

  @override
  void dispose() {
    _nameController.dispose();
    super.dispose();
  }

  EngineLayerSnapshot? _resolveLayer() {
    final controllerState = ref.read(timelinePanelControllerProvider);
    for (final layer in controllerState.layers) {
      if (layer.id == widget.layerId) {
        return layer;
      }
    }
    return null;
  }

  void _syncNameField(EngineLayerSnapshot layer) {
    if (_nameController.text == layer.name) {
      return;
    }
    _nameController.value = widgets.TextEditingValue(
      text: layer.name,
      selection: widgets.TextSelection.collapsed(
        offset: layer.name.length,
      ),
    );
  }

  void _commitOpacity(EngineLayerSnapshot layer, double opacity) {
    final clamped = opacity.clamp(0.0, 1.0).toDouble();
    ref
        .read(timelinePanelControllerProvider.notifier)
        .commitSolidLayerOpacity(layerId: layer.id, opacity: clamped);
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final layer = _resolveLayer();
    if (layer == null) {
      return widgets.Padding(
        padding: const widgets.EdgeInsets.all(AppDims.gapMd),
        child: widgets.Text(
          'Solid layer not found in active composition.',
          style: widgets.TextStyle(color: ColorScheme.of(context).mutedForeground),
        ),
      );
    }
    if (layer.id != _lastResolvedLayer?.id || layer.name != _lastResolvedLayer?.name) {
      _lastResolvedLayer = layer;
      _syncNameField(layer);
    }

    final pickerValue = ColorDerivative.fromColor(_colorFromLayer(layer));
    final effectiveOpacity = _draftOpacity ?? layer.opacity;
    final opacityPercent = (effectiveOpacity * 100.0).round();
    return widgets.Column(
      key: const widgets.ValueKey('timeline-solid-settings-dialog'),
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.Padding(
          padding: const widgets.EdgeInsets.fromLTRB(16, 14, 16, 12),
          child: widgets.Column(
            crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
            spacing: 12,
            children: [
              _SolidSettingsFieldRow(
                label: 'Name:',
                child: widgets.SizedBox(
                  height: 28,
                  child: TextField(
                    key: const widgets.ValueKey('solid-settings-name-field'),
                    controller: _nameController,
                    filled: true,
                    border: widgets.Border.all(
                      color: ColorScheme.of(context).editorControlBorder,
                    ),
                    borderRadius: widgets.BorderRadius.circular(
                      AppDims.radiusSm,
                    ),
                    padding: const widgets.EdgeInsets.symmetric(
                      horizontal: 8,
                      vertical: 5,
                    ),
                    style: widgets.TextStyle(
                      color: ColorScheme.of(context).foreground,
                      fontSize: 12,
                    ),
                    onSubmitted: (value) {
                      _nameCommitted = true;
                      ref
                          .read(timelinePanelControllerProvider.notifier)
                          .renameLayer(
                            compositionId: layer.compositionId,
                            layerId: layer.id,
                            name: value,
                          );
                    },
                    onTapOutside: (_) {
                      if (!_nameCommitted && _nameController.text.trim() != layer.name) {
                        _nameCommitted = true;
                        ref
                            .read(timelinePanelControllerProvider.notifier)
                            .renameLayer(
                              compositionId: layer.compositionId,
                              layerId: layer.id,
                              name: _nameController.text,
                            );
                      }
                    },
                  ),
                ),
              ),
              _SolidSettingsFieldRow(
                label: 'Color:',
                child: ColorPickerPanel(
                  value: pickerValue,
                  onChanged: (color) {
                    final rgba = _rgbaFromColor(color.toColor());
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .commitSolidLayerColor(layerId: layer.id, rgba: rgba);
                  },
                ),
              ),
              _SolidSettingsFieldRow(
                label: 'Opacity:',
                child: _SolidOpacityControl(
                  value: effectiveOpacity,
                  percentLabel: '$opacityPercent%',
                  onChangeStart: () {
                    _draftOpacity = effectiveOpacity;
                  },
                  onChanged: (value) {
                    setState(() {
                      _draftOpacity = value.clamp(0.0, 1.0).toDouble();
                    });
                  },
                  onChangeEnd: (value) {
                    final committed = value.clamp(0.0, 1.0).toDouble();
                    _draftOpacity = null;
                    _commitOpacity(layer, committed);
                  },
                ),
              ),
            ],
          ),
        ),
        widgets.Padding(
          padding: const widgets.EdgeInsets.fromLTRB(16, 0, 16, 12),
          child: widgets.Row(
            spacing: 8,
            mainAxisAlignment: widgets.MainAxisAlignment.end,
            children: [
              Button.outline(
                key: const widgets.ValueKey('solid-settings-close'),
                onPressed: () {
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .closeSolidLayerSettings();
                },
                child: const widgets.Text('Close').xSmall,
              ),
            ],
          ),
        ),
      ],
    );
  }

  static Color _colorFromLayer(EngineLayerSnapshot layer) {
    final r = (layer.solidR * 255.0).round().clamp(0, 255);
    final g = (layer.solidG * 255.0).round().clamp(0, 255);
    final b = (layer.solidB * 255.0).round().clamp(0, 255);
    final a = (layer.solidA * 255.0).round().clamp(0, 255);
    return Color.fromARGB(a, r, g, b);
  }

  static List<double> _rgbaFromColor(Color color) {
    return <double>[
      (color.r * 255.0).round().clamp(0, 255) / 255.0,
      (color.g * 255.0).round().clamp(0, 255) / 255.0,
      (color.b * 255.0).round().clamp(0, 255) / 255.0,
      (color.a * 255.0).round().clamp(0, 255) / 255.0,
    ];
  }
}

class _SolidSettingsFieldRow extends widgets.StatelessWidget {
  const _SolidSettingsFieldRow({required this.label, required this.child});

  final String label;
  final widgets.Widget child;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return widgets.Row(
      crossAxisAlignment: widgets.CrossAxisAlignment.start,
      children: [
        widgets.SizedBox(
          width: 60,
          child: widgets.Padding(
            padding: const widgets.EdgeInsets.only(top: 4),
            child: widgets.Text(
              label,
              style: widgets.TextStyle(
                color: ColorScheme.of(context).mutedForeground,
                fontSize: 12,
              ),
            ),
          ),
        ),
        widgets.Expanded(child: child),
      ],
    );
  }
}

class _SolidOpacityControl extends StatelessWidget {
  const _SolidOpacityControl({
    required this.value,
    required this.percentLabel,
    required this.onChangeStart,
    required this.onChanged,
    required this.onChangeEnd,
  });

  final double value;
  final String percentLabel;
  final VoidCallback onChangeStart;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onChangeEnd;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    const thumbSize = 10.0;
    const trackHeight = 4.0;
    return widgets.Row(
      children: [
        widgets.Expanded(
          child: widgets.LayoutBuilder(
            builder: (context, constraints) {
              final width = constraints.maxWidth;
              final usableWidth =
                  (width - thumbSize).clamp(1.0, double.infinity);
              final normalized = value.clamp(0.0, 1.0);
              final thumbLeft = normalized * usableWidth;
              void setFromX(double x) {
                final next = ((x - thumbSize / 2) / usableWidth)
                    .clamp(0.0, 1.0)
                    .toDouble();
                onChanged(next);
              }

              return widgets.SizedBox(
                height: 22,
                child: widgets.GestureDetector(
                  key: const widgets.ValueKey('solid-settings-opacity-slider'),
                  behavior: widgets.HitTestBehavior.opaque,
                  onTapDown: (details) {
                    onChangeStart();
                    setFromX(details.localPosition.dx);
                    onChangeEnd(
                      ((details.localPosition.dx - thumbSize / 2) /
                              usableWidth)
                          .clamp(0.0, 1.0)
                          .toDouble(),
                    );
                  },
                  onHorizontalDragStart: (_) => onChangeStart(),
                  onHorizontalDragUpdate: (details) =>
                      setFromX(details.localPosition.dx),
                  onHorizontalDragEnd: (_) => onChangeEnd(value),
                  onHorizontalDragCancel: () => onChangeEnd(value),
                  child: widgets.MouseRegion(
                    cursor: SystemMouseCursors.click,
                    child: widgets.Stack(
                      alignment: widgets.Alignment.centerLeft,
                      children: [
                        widgets.Positioned(
                          left: thumbSize / 2,
                          right: thumbSize / 2,
                          child: widgets.Container(
                            height: trackHeight,
                            decoration: widgets.BoxDecoration(
                              color: colors.editorSliderTrack,
                              borderRadius:
                                  widgets.BorderRadius.circular(999),
                            ),
                          ),
                        ),
                        widgets.Positioned(
                          left: thumbSize / 2,
                          right: thumbSize / 2,
                          child: widgets.FractionallySizedBox(
                            widthFactor: normalized,
                            child: widgets.Container(
                              height: trackHeight,
                              decoration: widgets.BoxDecoration(
                                color: colors.primary,
                                borderRadius:
                                    widgets.BorderRadius.circular(999),
                              ),
                            ),
                          ),
                        ),
                        widgets.Positioned(
                          left: thumbLeft,
                          child: widgets.SizedBox.square(
                            key: const widgets.ValueKey(
                              'solid-settings-opacity-thumb',
                            ),
                            dimension: thumbSize,
                            child: widgets.DecoratedBox(
                              decoration: widgets.BoxDecoration(
                                color: colors.editorSliderThumb,
                                borderRadius:
                                    widgets.BorderRadius.circular(8),
                                border: widgets.Border.all(
                                  color: colors.editorControlBorder,
                                ),
                              ),
                            ),
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              );
            },
          ),
        ),
        const widgets.SizedBox(width: 8),
        widgets.SizedBox(
          width: 44,
          child: widgets.Text(
            percentLabel,
            textAlign: widgets.TextAlign.right,
            style: widgets.TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              fontFeatures: const [widgets.FontFeature.tabularFigures()],
            ),
          ),
        ),
      ],
    );
  }
}
