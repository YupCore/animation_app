import 'package:animation_app/features/export/domain/composition_export_models.dart';

class CompositionExportState {
  const CompositionExportState({
    this.open = false,
    this.compositionId = 0,
    this.requestId = 0,
    this.capabilities = const <CompositionExportCapability>[],
    this.capabilitiesLoaded = false,
    this.jobState = const CompositionExportJobState(),
  });

  final bool open;
  final int compositionId;
  final int requestId;
  final List<CompositionExportCapability> capabilities;
  final bool capabilitiesLoaded;
  final CompositionExportJobState jobState;

  CompositionExportState copyWith({
    bool? open,
    int? compositionId,
    int? requestId,
    List<CompositionExportCapability>? capabilities,
    bool? capabilitiesLoaded,
    CompositionExportJobState? jobState,
  }) {
    return CompositionExportState(
      open: open ?? this.open,
      compositionId: compositionId ?? this.compositionId,
      requestId: requestId ?? this.requestId,
      capabilities: capabilities ?? this.capabilities,
      capabilitiesLoaded: capabilitiesLoaded ?? this.capabilitiesLoaded,
      jobState: jobState ?? this.jobState,
    );
  }
}
