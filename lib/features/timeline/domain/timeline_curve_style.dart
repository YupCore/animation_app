import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:flutter/painting.dart';

enum TimelineGraphCurveEmphasis { normal, active, selected, muted, hidden }

class TimelineGraphCurveStyle {
  const TimelineGraphCurveStyle({
    required this.strokeColor,
    required this.pointFillColor,
    required this.pointStrokeColor,
    required this.swatchColor,
  });

  final Color strokeColor;
  final Color pointFillColor;
  final Color pointStrokeColor;
  final Color swatchColor;
}

abstract class TimelineGraphCurveStyleResolver {
  const TimelineGraphCurveStyleResolver();

  TimelineGraphCurveStyle resolve(
    TimelineGraphChannelAddress address, {
    TimelineGraphCurveEmphasis emphasis = TimelineGraphCurveEmphasis.normal,
  });
}

class DefaultTimelineGraphCurveStyleResolver
    extends TimelineGraphCurveStyleResolver {
  const DefaultTimelineGraphCurveStyleResolver();

  static const Map<TimelineTransformPropertyId, double> _baseHues = {
    TimelineTransformPropertyId.anchorPoint: 174,
    TimelineTransformPropertyId.position: 212,
    TimelineTransformPropertyId.scale: 42,
    TimelineTransformPropertyId.rotation: 334,
    TimelineTransformPropertyId.opacity: 134,
  };

  @override
  TimelineGraphCurveStyle resolve(
    TimelineGraphChannelAddress address, {
    TimelineGraphCurveEmphasis emphasis = TimelineGraphCurveEmphasis.normal,
  }) {
    final base = _baseColorFor(address);
    final strokeColor = switch (emphasis) {
      TimelineGraphCurveEmphasis.active => _tint(base, 0.14),
      TimelineGraphCurveEmphasis.selected => _tint(base, 0.08),
      TimelineGraphCurveEmphasis.muted => _mute(base, alpha: 0.72),
      TimelineGraphCurveEmphasis.hidden => _mute(base, alpha: 0.34),
      TimelineGraphCurveEmphasis.normal => base,
    };
    return TimelineGraphCurveStyle(
      strokeColor: strokeColor,
      pointFillColor: _tint(strokeColor, 0.22),
      pointStrokeColor: _tint(strokeColor, 0.08),
      swatchColor: strokeColor,
    );
  }

  Color _baseColorFor(TimelineGraphChannelAddress address) {
    final property = address.propertyId.transformProperty;
    final componentCount = address.propertyId.componentCount;
    if (property != null) {
      final hue = _baseHues[property]!;
      return _contrastGuard(
        HSLColor.fromAHSL(
          1,
          _variantHue(hue, address.componentIndex, componentCount),
          0.78,
          componentCount > 1 ? 0.62 : 0.6,
        ).toColor(),
      );
    }
    final hash = Object.hash(
      address.propertyId.domain.name,
      address.propertyId.slotIndex,
      address.componentIndex,
    );
    final hue = (hash % 360).toDouble();
    final sat = 0.68 + ((hash >> 5) % 14) / 100;
    final light = 0.56 + ((hash >> 9) % 10) / 100;
    return _contrastGuard(
      HSLColor.fromAHSL(
        1,
        _variantHue(hue, address.componentIndex, componentCount),
        sat.clamp(0.64, 0.82),
        light.clamp(0.54, 0.68),
      ).toColor(),
    );
  }

  double _variantHue(double baseHue, int componentIndex, int componentCount) {
    if (componentCount <= 1) {
      return baseHue;
    }
    const offsets = [-14.0, 16.0, 32.0, -32.0];
    return (baseHue + offsets[componentIndex % offsets.length]) % 360;
  }

  Color _contrastGuard(Color color) {
    var candidate = color;
    var hsl = HSLColor.fromColor(candidate);
    while (candidate.computeLuminance() < 0.24) {
      hsl = hsl.withLightness((hsl.lightness + 0.04).clamp(0.0, 1.0));
      candidate = hsl.toColor();
    }
    return candidate;
  }

  Color _tint(Color color, double amount) {
    final hsl = HSLColor.fromColor(color);
    return hsl
        .withLightness((hsl.lightness + amount).clamp(0.0, 1.0))
        .toColor();
  }

  Color _mute(Color color, {required double alpha}) {
    final hsl = HSLColor.fromColor(color);
    return hsl
        .withSaturation((hsl.saturation * 0.52).clamp(0.0, 1.0))
        .withLightness((hsl.lightness - 0.08).clamp(0.0, 1.0))
        .toColor()
        .withValues(alpha: alpha);
  }
}
