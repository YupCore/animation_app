import 'package:animation_app/features/export/domain/composition_export_models.dart';

class CompositionExportState {
  const CompositionExportState({
    this.open = false,
    this.compositionId = 0,
    this.requestId = 0,
    this.capabilities = CompositionExportCapability.defaults,
    this.jobState = const CompositionExportJobState(),
  });

  final bool open;
  final int compositionId;
  final int requestId;
  final List<CompositionExportCapability> capabilities;
  final CompositionExportJobState jobState;

  CompositionExportState copyWith({
    bool? open,
    int? compositionId,
    int? requestId,
    List<CompositionExportCapability>? capabilities,
    CompositionExportJobState? jobState,
  }) {
    return CompositionExportState(
      open: open ?? this.open,
      compositionId: compositionId ?? this.compositionId,
      requestId: requestId ?? this.requestId,
      capabilities: capabilities ?? this.capabilities,
      jobState: jobState ?? this.jobState,
    );
  }
}
