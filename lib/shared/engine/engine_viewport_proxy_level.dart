enum EngineViewportProxyLevel {
  full(0),
  half(1),
  third(2),
  quarter(3);

  const EngineViewportProxyLevel(this.value);
  final int value;
}
