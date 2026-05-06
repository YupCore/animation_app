enum BlendModeId {
  normal('Normal'),
  dissolve('Dissolve'),
  darken('Darken'),
  multiply('Multiply'),
  colorBurn('Color Burn'),
  lighten('Lighten'),
  screen('Screen'),
  colorDodge('Color Dodge'),
  overlay('Overlay'),
  softLight('Soft Light'),
  hardLight('Hard Light'),
  difference('Difference'),
  exclusion('Exclusion'),
  hue('Hue'),
  saturation('Saturation'),
  color('Color'),
  luminosity('Luminosity');

  final String label;
  const BlendModeId(this.label);
}

class TrackId {
  final int value;

  const TrackId(this.value);

  @override
  bool operator ==(Object other) =>
      identical(this, other) || other is TrackId && value == other.value;

  @override
  int get hashCode => value.hashCode;
}

class TimelineTrack {
  final TrackId id;
  final int index;
  final String name;

  const TimelineTrack({
    required this.id,
    required this.index,
    required this.name,
  });
}

const timelineTracks = [
  TimelineTrack(id: TrackId(1), index: 1, name: '[WhiteSolid]'),
  TimelineTrack(id: TrackId(2), index: 2, name: '[BlackSolid]'),
];

