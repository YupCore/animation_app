import 'dart:async';

import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

enum AudioLayerEditorLayout { inspector, timelineTree }

enum AudioLayerEditorPropertyId { gain, pan, muted, solo }

class AudioLayerEditorValue {
  const AudioLayerEditorValue({
    required this.gain,
    required this.pan,
    required this.muted,
    required this.solo,
  });

  static const defaults = AudioLayerEditorValue(
    gain: 1,
    pan: 0,
    muted: false,
    solo: false,
  );

  final double gain;
  final double pan;
  final bool muted;
  final bool solo;

  AudioLayerEditorValue copyWith({
    double? gain,
    double? pan,
    bool? muted,
    bool? solo,
  }) {
    return AudioLayerEditorValue(
      gain: gain ?? this.gain,
      pan: pan ?? this.pan,
      muted: muted ?? this.muted,
      solo: solo ?? this.solo,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is AudioLayerEditorValue &&
        other.gain == gain &&
        other.pan == pan &&
        other.muted == muted &&
        other.solo == solo;
  }

  @override
  int get hashCode => Object.hash(gain, pan, muted, solo);
}

class AudioLayerEditor extends StatefulWidget {
  const AudioLayerEditor({
    required this.value,
    required this.onCommit,
    this.readOnly = false,
    this.showStopwatch = true,
    this.showReset = false,
    this.onResetValue,
    this.keyPrefix = 'audio-layer',
    this.layout = AudioLayerEditorLayout.inspector,
    this.timelineLeadingWidth = 0,
    this.expanded = true,
    this.onToggleExpanded,
    this.headerToggleKey,
    this.propertyStates = const {},
    this.onSelectProperty,
    this.onTogglePropertyAnimation,
    this.onTogglePropertyKeyframe,
    this.onPreviousPropertyKeyframe,
    this.onNextPropertyKeyframe,
    super.key,
  });

  final AudioLayerEditorValue value;
  final FutureOr<void> Function(AudioLayerEditorValue value) onCommit;
  final bool readOnly;
  final bool showStopwatch;
  final bool showReset;
  final ValueChanged<AudioLayerEditorValue>? onResetValue;
  final String keyPrefix;
  final AudioLayerEditorLayout layout;
  final double timelineLeadingWidth;
  final bool expanded;
  final VoidCallback? onToggleExpanded;
  final Key? headerToggleKey;
  final Map<AudioLayerEditorPropertyId, LayerTransformEditorPropertyState>
  propertyStates;
  final ValueChanged<AudioLayerEditorPropertyId>? onSelectProperty;
  final ValueChanged<AudioLayerEditorPropertyId>? onTogglePropertyAnimation;
  final ValueChanged<AudioLayerEditorPropertyId>? onTogglePropertyKeyframe;
  final ValueChanged<AudioLayerEditorPropertyId>? onPreviousPropertyKeyframe;
  final ValueChanged<AudioLayerEditorPropertyId>? onNextPropertyKeyframe;

  @override
  State<AudioLayerEditor> createState() => _AudioLayerEditorState();
}

class _AudioLayerEditorState extends State<AudioLayerEditor> {
  late AudioLayerEditorValue _draft;
  bool _hasLocalDraft = false;

  bool get _isTimelineTree =>
      widget.layout == AudioLayerEditorLayout.timelineTree;

  LayerTransformEditorLayout get _sharedLayout => _isTimelineTree
      ? LayerTransformEditorLayout.timelineTree
      : LayerTransformEditorLayout.inspector;

  @override
  void initState() {
    super.initState();
    _draft = widget.value;
  }

  @override
  void didUpdateWidget(covariant AudioLayerEditor oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_hasLocalDraft) {
      if (widget.value == _draft) {
        _hasLocalDraft = false;
      }
      return;
    }
    if (widget.value != _draft) {
      _draft = widget.value;
    }
  }

  @override
  Widget build(BuildContext context) {
    final spacing = _isTimelineTree ? 0.0 : AppDims.gapSm;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_isTimelineTree) _buildTimelineHeader(),
        if (!_isTimelineTree && widget.showReset)
          Padding(
            padding: EdgeInsets.only(bottom: spacing),
            child: Row(
              children: [
                Text('Audio').small.foreground,
                const Spacer(),
                AnimatedPropertyTextAction(
                  label: 'Reset',
                  enabled: !widget.readOnly,
                  onPressed: _handleReset,
                ),
              ],
            ),
          ),
        if (!_isTimelineTree || widget.expanded) ...[
          _buildNumericRow(
            property: AudioLayerEditorPropertyId.gain,
            label: 'Gain',
            value: _draft.gain,
            min: 0,
            max: 4,
            decimals: 2,
            suffix: 'x',
            onCommit: (value) => _apply(_draft.copyWith(gain: value)),
          ),
          SizedBox(height: spacing),
          _buildNumericRow(
            property: AudioLayerEditorPropertyId.pan,
            label: 'Pan',
            value: _draft.pan,
            min: -1,
            max: 1,
            decimals: 2,
            onCommit: (value) => _apply(_draft.copyWith(pan: value)),
          ),
          SizedBox(height: spacing),
          _buildToggleRow(
            property: AudioLayerEditorPropertyId.muted,
            label: 'Muted',
            value: _draft.muted,
            onChanged: (value) => _apply(_draft.copyWith(muted: value)),
          ),
          SizedBox(height: spacing),
          _buildToggleRow(
            property: AudioLayerEditorPropertyId.solo,
            label: 'Solo',
            value: _draft.solo,
            onChanged: (value) => _apply(_draft.copyWith(solo: value)),
          ),
        ],
      ],
    );
  }

  Widget _buildTimelineHeader() {
    final colors = ColorScheme.of(context);
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: widget.timelineLeadingWidth + 4),
          GestureDetector(
            key: widget.headerToggleKey,
            behavior: HitTestBehavior.opaque,
            onTap: widget.onToggleExpanded,
            child: SizedBox(
              width: 16,
              child: Center(
                child: Icon(
                  widget.expanded
                      ? LucideIcons.chevronDown
                      : LucideIcons.chevronRight,
                  size: 12,
                  color: colors.editorValueText,
                ),
              ),
            ),
          ),
          Expanded(child: Text('Audio').small.foreground),
          if (widget.showReset)
            AnimatedPropertyTextAction(
              label: 'Reset',
              enabled: !widget.readOnly,
              onPressed: _handleReset,
            ),
        ],
      ),
    );
  }

  Widget _buildNumericRow({
    required AudioLayerEditorPropertyId property,
    required String label,
    required double value,
    required double min,
    required double max,
    required int decimals,
    required ValueChanged<double> onCommit,
    String? suffix,
  }) {
    return AnimatedPropertyEditorRow(
      rowKey: ValueKey('${widget.keyPrefix}-row-${property.name}'),
      layout: _sharedLayout,
      timelineLeadingWidth: widget.timelineLeadingWidth,
      label: label,
      showStopwatch: widget.showStopwatch,
      propertyState: _propertyState(property),
      onPropertyTap: _callback(property, widget.onSelectProperty),
      onToggleAnimation: _callback(property, widget.onTogglePropertyAnimation),
      animationButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-toggle-animation',
      ),
      onToggleKeyframe: _callback(property, widget.onTogglePropertyKeyframe),
      keyframeButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-toggle-keyframe',
      ),
      onPreviousKey: _callback(property, widget.onPreviousPropertyKeyframe),
      previousButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-previous-key',
      ),
      onNextKey: _callback(property, widget.onNextPropertyKeyframe),
      nextButtonKey: ValueKey('${widget.keyPrefix}-${property.name}-next-key'),
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: _isTimelineTree ? 44 : 92,
            child: AnimatedPropertyNumericField(
              model: AnimatedPropertyNumericFieldModel(
                id: '${widget.keyPrefix}-${property.name}',
                value: value,
                readOnly: widget.readOnly,
                decimals: decimals,
                minValue: min,
                maxValue: max,
                onCommit: onCommit,
              ),
            ),
          ),
          if (suffix != null) ...[
            const SizedBox(width: 4),
            Text(suffix).xSmall.muted,
          ],
        ],
      ),
    );
  }

  Widget _buildToggleRow({
    required AudioLayerEditorPropertyId property,
    required String label,
    required bool value,
    required ValueChanged<bool> onChanged,
  }) {
    return AnimatedPropertyEditorRow(
      rowKey: ValueKey('${widget.keyPrefix}-row-${property.name}'),
      layout: _sharedLayout,
      timelineLeadingWidth: widget.timelineLeadingWidth,
      label: label,
      showStopwatch: widget.showStopwatch,
      propertyState: _propertyState(property),
      onPropertyTap: _callback(property, widget.onSelectProperty),
      onToggleAnimation: _callback(property, widget.onTogglePropertyAnimation),
      animationButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-toggle-animation',
      ),
      onToggleKeyframe: _callback(property, widget.onTogglePropertyKeyframe),
      keyframeButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-toggle-keyframe',
      ),
      onPreviousKey: _callback(property, widget.onPreviousPropertyKeyframe),
      previousButtonKey: ValueKey(
        '${widget.keyPrefix}-${property.name}-previous-key',
      ),
      onNextKey: _callback(property, widget.onNextPropertyKeyframe),
      nextButtonKey: ValueKey('${widget.keyPrefix}-${property.name}-next-key'),
      values: EditorSwitch(
        key: ValueKey('${widget.keyPrefix}-${property.name}'),
        value: value,
        enabled: !widget.readOnly,
        onChanged: onChanged,
      ),
    );
  }

  LayerTransformEditorPropertyState _propertyState(
    AudioLayerEditorPropertyId propertyId,
  ) {
    return widget.propertyStates[propertyId] ??
        LayerTransformEditorPropertyState.empty;
  }

  VoidCallback? _callback(
    AudioLayerEditorPropertyId propertyId,
    ValueChanged<AudioLayerEditorPropertyId>? callback,
  ) {
    if (callback == null) {
      return null;
    }
    return () => callback(propertyId);
  }

  void _handleReset() {
    widget.onResetValue?.call(_draft);
  }

  void _apply(AudioLayerEditorValue next) {
    if (next == _draft) {
      return;
    }
    setState(() {
      _draft = next;
      _hasLocalDraft = true;
    });
    unawaited(_finishCommit(next));
  }

  Future<void> _finishCommit(AudioLayerEditorValue value) async {
    await widget.onCommit(value);
    if (!mounted || _draft != value || !_hasLocalDraft) {
      return;
    }
    setState(() {
      _hasLocalDraft = false;
    });
  }
}
