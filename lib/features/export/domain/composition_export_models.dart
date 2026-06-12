/// Domain types for the composition export draft UI.
///
/// These types stay local to the export feature. They describe the user's
/// draft form state and the resolved encoder summary that the form reads
/// back from the native capability snapshot. They are intentionally not
/// `EngineService` shapes; that is a Phase 3 concern.
library;

enum CompositionExportContainer {
  mp4('mp4', 'MP4'),
  webm('webm', 'WebM');

  const CompositionExportContainer(this.id, this.label);

  final String id;
  final String label;

  static CompositionExportContainer fromId(String id) {
    for (final container in CompositionExportContainer.values) {
      if (container.id == id) {
        return container;
      }
    }
    throw FormatException('Unknown export container id: $id');
  }
}

enum CompositionExportCodec {
  h264('h264', 'H.264'),
  av1('av1', 'AV1'),
  vp8('vp8', 'VP8'),
  vp9('vp9', 'VP9');

  const CompositionExportCodec(this.id, this.label);

  final String id;
  final String label;

  static CompositionExportCodec fromId(String id) {
    for (final codec in CompositionExportCodec.values) {
      if (codec.id == id) {
        return codec;
      }
    }
    throw FormatException('Unknown export codec id: $id');
  }

  bool isSupportedIn(CompositionExportContainer container) {
    switch (container) {
      case CompositionExportContainer.mp4:
        return this == CompositionExportCodec.h264 ||
            this == CompositionExportCodec.av1;
      case CompositionExportContainer.webm:
        return this == CompositionExportCodec.vp8 ||
            this == CompositionExportCodec.vp9 ||
            this == CompositionExportCodec.av1;
    }
  }

  List<CompositionExportCodec> compatibleWith(CompositionExportContainer c) => [
    for (final codec in CompositionExportCodec.values)
      if (codec.isSupportedIn(c)) codec,
  ];
}

enum CompositionExportEncoderMode {
  auto('auto', 'Auto'),
  hardware('hardware', 'Hardware'),
  software('software', 'Software');

  const CompositionExportEncoderMode(this.id, this.label);

  final String id;
  final String label;

  static CompositionExportEncoderMode fromId(String id) {
    for (final mode in CompositionExportEncoderMode.values) {
      if (mode.id == id) {
        return mode;
      }
    }
    throw FormatException('Unknown export encoder mode id: $id');
  }
}

enum CompositionExportRateControl {
  cbr('cbr', 'CBR'),
  vbr('vbr', 'VBR'),
  cq('cq', 'Constant Quality');

  const CompositionExportRateControl(this.id, this.label);

  final String id;
  final String label;

  static CompositionExportRateControl fromId(String id) {
    for (final rc in CompositionExportRateControl.values) {
      if (rc.id == id) {
        return rc;
      }
    }
    throw FormatException('Unknown export rate control id: $id');
  }
}

class CompositionExportPreset {
  const CompositionExportPreset({
    required this.id,
    required this.label,
    required this.container,
    required this.codec,
    required this.encoderMode,
    required this.rateControl,
    required this.bitrateMbps,
  });

  final String id;
  final String label;
  final CompositionExportContainer container;
  final CompositionExportCodec codec;
  final CompositionExportEncoderMode encoderMode;
  final CompositionExportRateControl rateControl;
  final double bitrateMbps;

  static const CompositionExportPreset webSocialH264 = CompositionExportPreset(
    id: 'web_social_h264',
    label: 'Web / Social (H.264)',
    container: CompositionExportContainer.mp4,
    codec: CompositionExportCodec.h264,
    encoderMode: CompositionExportEncoderMode.auto,
    rateControl: CompositionExportRateControl.vbr,
    bitrateMbps: 12,
  );

  static const CompositionExportPreset webSocialVp9 = CompositionExportPreset(
    id: 'web_social_vp9',
    label: 'Web / Social (VP9)',
    container: CompositionExportContainer.webm,
    codec: CompositionExportCodec.vp9,
    encoderMode: CompositionExportEncoderMode.auto,
    rateControl: CompositionExportRateControl.vbr,
    bitrateMbps: 8,
  );

  static const CompositionExportPreset archivalAv1 = CompositionExportPreset(
    id: 'archival_av1',
    label: 'Archival (AV1)',
    container: CompositionExportContainer.mp4,
    codec: CompositionExportCodec.av1,
    encoderMode: CompositionExportEncoderMode.software,
    rateControl: CompositionExportRateControl.cq,
    bitrateMbps: 6,
  );

  static const CompositionExportPreset custom = CompositionExportPreset(
    id: 'custom',
    label: 'Custom',
    container: CompositionExportContainer.mp4,
    codec: CompositionExportCodec.h264,
    encoderMode: CompositionExportEncoderMode.auto,
    rateControl: CompositionExportRateControl.vbr,
    bitrateMbps: 10,
  );

  static const List<CompositionExportPreset> defaults = [
    webSocialH264,
    webSocialVp9,
    archivalAv1,
    custom,
  ];

  static CompositionExportPreset byId(String id) {
    for (final preset in defaults) {
      if (preset.id == id) {
        return preset;
      }
    }
    throw FormatException('Unknown export preset id: $id');
  }
}

bool isCompositionExportPresetSupported({
  required CompositionExportPreset preset,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  return unsupportedCompositionExportPresetReason(
        preset: preset,
        capabilities: capabilities,
        capabilitiesLoaded: capabilitiesLoaded,
      ) ==
      null;
}

String? unsupportedCompositionExportPresetReason({
  required CompositionExportPreset preset,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  if (preset == CompositionExportPreset.custom || !capabilitiesLoaded) {
    return null;
  }

  CompositionExportCapability? capability;
  for (final entry in capabilities) {
    if (entry.container == preset.container && entry.codec == preset.codec) {
      capability = entry;
      break;
    }
  }
  if (capability == null || !capability.isUsable) {
    return 'Unavailable on this system: no usable encoder for '
        '${preset.container.label} / ${preset.codec.label}.';
  }

  switch (preset.encoderMode) {
    case CompositionExportEncoderMode.auto:
      return null;
    case CompositionExportEncoderMode.hardware:
      if (capability.hardwareEncoders.isEmpty) {
        return 'Unavailable on this system: no hardware encoder for '
            '${preset.codec.label}.';
      }
      return null;
    case CompositionExportEncoderMode.software:
      if (capability.softwareEncoders.isEmpty) {
        return 'Unavailable on this system: no software encoder for '
            '${preset.codec.label}.';
      }
      return null;
  }
}

/// Snapshot of native capability for one container/codec pair.
///
/// Phase 3 will populate this from real native results; the UI consumes
/// it through the controller.
class CompositionExportCapability {
  const CompositionExportCapability({
    required this.container,
    required this.codec,
    required this.hardwareEncoders,
    required this.softwareEncoders,
    required this.supportsAudio,
    this.audioEncoderName,
  });

  final CompositionExportContainer container;
  final CompositionExportCodec codec;
  final List<String> hardwareEncoders;
  final List<String> softwareEncoders;
  final bool supportsAudio;
  final String? audioEncoderName;

  bool get isUsable =>
      hardwareEncoders.isNotEmpty || softwareEncoders.isNotEmpty;
  bool get hasHardware => hardwareEncoders.isNotEmpty;
}

List<CompositionExportContainer> supportedCompositionExportContainers({
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  if (!capabilitiesLoaded) {
    return const <CompositionExportContainer>[];
  }
  return [
    for (final container in CompositionExportContainer.values)
      if (capabilities.any(
        (capability) =>
            capability.container == container && capability.isUsable,
      ))
        container,
  ];
}

List<CompositionExportCodec> supportedCompositionExportCodecsForContainer({
  required CompositionExportContainer container,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  if (!capabilitiesLoaded) {
    return const <CompositionExportCodec>[];
  }
  return [
    for (final capability in capabilities)
      if (capability.container == container && capability.isUsable)
        capability.codec,
  ];
}

List<CompositionExportEncoderMode> supportedCompositionExportEncoderModes({
  required CompositionExportDraft draft,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  if (!capabilitiesLoaded) {
    return const <CompositionExportEncoderMode>[];
  }
  final capability = findCompositionExportCapability(
    capabilities: capabilities,
    draft: draft,
  );
  if (capability == null || !capability.isUsable) {
    return const <CompositionExportEncoderMode>[];
  }

  final modes = <CompositionExportEncoderMode>[
    CompositionExportEncoderMode.auto,
  ];
  if (capability.hasHardware) {
    modes.add(CompositionExportEncoderMode.hardware);
  }
  if (capability.softwareEncoders.isNotEmpty) {
    modes.add(CompositionExportEncoderMode.software);
  }
  return modes;
}

/// A read-only summary string resolved against capabilities.
///
/// The export window renders this as a muted single line under the
/// encoder controls so the user sees the effective encoder before submit.
class CompositionExportEncoderSummary {
  const CompositionExportEncoderSummary({
    required this.encoderMode,
    required this.encoderId,
    required this.encoderName,
    required this.isHardwareAccelerated,
  });

  final CompositionExportEncoderMode encoderMode;
  final String encoderId;
  final String encoderName;
  final bool isHardwareAccelerated;
}

class CompositionExportDraft {
  const CompositionExportDraft({
    required this.outputPath,
    required this.presetId,
    required this.container,
    required this.codec,
    required this.encoderMode,
    required this.rateControl,
    required this.bitrateMbps,
    required this.includeAudio,
  });

  final String outputPath;
  final String presetId;
  final CompositionExportContainer container;
  final CompositionExportCodec codec;
  final CompositionExportEncoderMode encoderMode;
  final CompositionExportRateControl rateControl;
  final double bitrateMbps;
  final bool includeAudio;

  CompositionExportDraft copyWith({
    String? outputPath,
    String? presetId,
    CompositionExportContainer? container,
    CompositionExportCodec? codec,
    CompositionExportEncoderMode? encoderMode,
    CompositionExportRateControl? rateControl,
    double? bitrateMbps,
    bool? includeAudio,
  }) {
    return CompositionExportDraft(
      outputPath: outputPath ?? this.outputPath,
      presetId: presetId ?? this.presetId,
      container: container ?? this.container,
      codec: codec ?? this.codec,
      encoderMode: encoderMode ?? this.encoderMode,
      rateControl: rateControl ?? this.rateControl,
      bitrateMbps: bitrateMbps ?? this.bitrateMbps,
      includeAudio: includeAudio ?? this.includeAudio,
    );
  }

  bool get hasOutputPath => outputPath.trim().isNotEmpty;

  @override
  bool operator ==(Object other) {
    return other is CompositionExportDraft &&
        other.outputPath == outputPath &&
        other.presetId == presetId &&
        other.container == container &&
        other.codec == codec &&
        other.encoderMode == encoderMode &&
        other.rateControl == rateControl &&
        other.bitrateMbps == bitrateMbps &&
        other.includeAudio == includeAudio;
  }

  @override
  int get hashCode => Object.hash(
    outputPath,
    presetId,
    container,
    codec,
    encoderMode,
    rateControl,
    bitrateMbps,
    includeAudio,
  );
}

CompositionExportDraft applyPresetToExportDraft(
  CompositionExportDraft draft,
  CompositionExportPreset preset,
) {
  final nextPath = compositionExportAppendExtension(
    stripKnownExtension(draft.outputPath),
    preset.container,
  );
  return draft.copyWith(
    outputPath: nextPath,
    presetId: preset.id,
    container: preset.container,
    codec: preset.codec,
    encoderMode: preset.encoderMode,
    rateControl: preset.rateControl,
    bitrateMbps: preset.bitrateMbps,
    includeAudio: draft.includeAudio,
  );
}

CompositionExportDraft applyContainerToExportDraft(
  CompositionExportDraft draft,
  CompositionExportContainer container,
) {
  final nextCodec = draft.codec.isSupportedIn(container)
      ? draft.codec
      : container == CompositionExportContainer.mp4
      ? CompositionExportCodec.h264
      : CompositionExportCodec.vp9;
  final nextPath = compositionExportAppendExtension(
    stripKnownExtension(draft.outputPath),
    container,
  );
  return draft.copyWith(
    outputPath: nextPath,
    presetId: CompositionExportPreset.custom.id,
    container: container,
    codec: nextCodec,
  );
}

CompositionExportEncoderSummary resolveCompositionExportEncoderSummary({
  required CompositionExportDraft draft,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
}) {
  if (!capabilitiesLoaded) {
    return CompositionExportEncoderSummary(
      encoderMode: draft.encoderMode,
      encoderId: '',
      encoderName: '${draft.codec.label} (capability probe pending)',
      isHardwareAccelerated: false,
    );
  }
  final capability = findCompositionExportCapability(
    capabilities: capabilities,
    draft: draft,
  );
  if (capability == null) {
    return CompositionExportEncoderSummary(
      encoderMode: draft.encoderMode,
      encoderId: '',
      encoderName: 'No encoder available for ${draft.codec.label}',
      isHardwareAccelerated: false,
    );
  }
  switch (draft.encoderMode) {
    case CompositionExportEncoderMode.hardware:
      if (capability.hardwareEncoders.isNotEmpty) {
        return CompositionExportEncoderSummary(
          encoderMode: draft.encoderMode,
          encoderId: capability.hardwareEncoders.first,
          encoderName: capability.hardwareEncoders.first,
          isHardwareAccelerated: true,
        );
      }
      return CompositionExportEncoderSummary(
        encoderMode: draft.encoderMode,
        encoderId: '',
        encoderName: 'No hardware encoder available for ${draft.codec.label}',
        isHardwareAccelerated: false,
      );
    case CompositionExportEncoderMode.software:
      if (capability.softwareEncoders.isNotEmpty) {
        return CompositionExportEncoderSummary(
          encoderMode: draft.encoderMode,
          encoderId: capability.softwareEncoders.first,
          encoderName: capability.softwareEncoders.first,
          isHardwareAccelerated: false,
        );
      }
      return CompositionExportEncoderSummary(
        encoderMode: draft.encoderMode,
        encoderId: '',
        encoderName: 'No software encoder available for ${draft.codec.label}',
        isHardwareAccelerated: false,
      );
    case CompositionExportEncoderMode.auto:
      if (capability.hardwareEncoders.isNotEmpty) {
        return CompositionExportEncoderSummary(
          encoderMode: draft.encoderMode,
          encoderId: capability.hardwareEncoders.first,
          encoderName: '${capability.hardwareEncoders.first} (auto)',
          isHardwareAccelerated: true,
        );
      }
      if (capability.softwareEncoders.isNotEmpty) {
        return CompositionExportEncoderSummary(
          encoderMode: draft.encoderMode,
          encoderId: capability.softwareEncoders.first,
          encoderName:
              '${capability.softwareEncoders.first} (software fallback)',
          isHardwareAccelerated: false,
        );
      }
      return CompositionExportEncoderSummary(
        encoderMode: draft.encoderMode,
        encoderId: '',
        encoderName: 'No encoder available for ${draft.codec.label}',
        isHardwareAccelerated: false,
      );
  }
}

bool exportDraftSupportsAudio({
  required CompositionExportDraft draft,
  required List<CompositionExportCapability> capabilities,
}) {
  final capability = findCompositionExportCapability(
    capabilities: capabilities,
    draft: draft,
  );
  return capability?.supportsAudio ?? false;
}

CompositionExportDraft normalizeCompositionExportDraft({
  required CompositionExportDraft draft,
  required List<CompositionExportCapability> capabilities,
  required bool capabilitiesLoaded,
  bool hasAudibleAudioLayers = false,
}) {
  if (!capabilitiesLoaded) {
    return draft;
  }

  final usableCapabilities = [
    for (final capability in capabilities)
      if (capability.isUsable) capability,
  ];
  if (usableCapabilities.isEmpty) {
    return draft;
  }

  final currentCapability = findCompositionExportCapability(
    capabilities: capabilities,
    draft: draft,
  );

  final CompositionExportCapability chosenCapability;
  if (currentCapability != null && currentCapability.isUsable) {
    chosenCapability = currentCapability;
  } else {
    final currentContainerOptions =
        supportedCompositionExportCodecsForContainer(
          container: draft.container,
          capabilities: capabilities,
          capabilitiesLoaded: capabilitiesLoaded,
        );
    if (currentContainerOptions.isNotEmpty) {
      chosenCapability = usableCapabilities.firstWhere(
        (capability) =>
            capability.container == draft.container &&
            capability.codec == currentContainerOptions.first,
      );
    } else {
      chosenCapability = usableCapabilities.first;
    }
  }

  var nextDraft = draft;
  if (nextDraft.container != chosenCapability.container ||
      nextDraft.codec != chosenCapability.codec) {
    nextDraft = nextDraft.copyWith(
      container: chosenCapability.container,
      codec: chosenCapability.codec,
      outputPath: compositionExportAppendExtension(
        stripKnownExtension(nextDraft.outputPath),
        chosenCapability.container,
      ),
      presetId: CompositionExportPreset.custom.id,
    );
  }

  final supportedModes = supportedCompositionExportEncoderModes(
    draft: nextDraft,
    capabilities: capabilities,
    capabilitiesLoaded: capabilitiesLoaded,
  );
  if (supportedModes.isNotEmpty &&
      !supportedModes.contains(nextDraft.encoderMode)) {
    nextDraft = nextDraft.copyWith(
      encoderMode: CompositionExportEncoderMode.auto,
      presetId: CompositionExportPreset.custom.id,
    );
  }
  final supportsAudio = exportDraftSupportsAudio(
    draft: nextDraft,
    capabilities: capabilities,
  );
  if (!hasAudibleAudioLayers && nextDraft.includeAudio) {
    nextDraft = nextDraft.copyWith(includeAudio: false);
  } else if (hasAudibleAudioLayers &&
      nextDraft.includeAudio &&
      !supportsAudio) {
    nextDraft = nextDraft.copyWith(includeAudio: false);
  }
  return nextDraft;
}

CompositionExportCapability? findCompositionExportCapability({
  required List<CompositionExportCapability> capabilities,
  required CompositionExportDraft draft,
}) {
  for (final capability in capabilities) {
    if (capability.container == draft.container &&
        capability.codec == draft.codec) {
      return capability;
    }
  }
  return null;
}

enum CompositionExportJobStatus { idle, running, completed, failed }

class CompositionExportJobState {
  const CompositionExportJobState({
    this.status = CompositionExportJobStatus.idle,
    this.progress = 0,
    this.errorText,
  });

  final CompositionExportJobStatus status;
  final double progress;
  final String? errorText;

  CompositionExportJobState copyWith({
    CompositionExportJobStatus? status,
    double? progress,
    String? Function()? errorText,
  }) {
    return CompositionExportJobState(
      status: status ?? this.status,
      progress: progress ?? this.progress,
      errorText: errorText != null ? errorText() : this.errorText,
    );
  }
}

String compositionExportDefaultName(String compositionName) {
  final trimmed = compositionName.trim();
  if (trimmed.isEmpty) {
    return 'composition';
  }
  final invalid = RegExp(r'[\\/:*?"<>|]');
  return trimmed.replaceAll(invalid, '_');
}

String compositionExportAppendExtension(
  String path,
  CompositionExportContainer container,
) {
  final trimmed = path.trim();
  if (trimmed.isEmpty) {
    return trimmed;
  }
  final dotIndex = trimmed.lastIndexOf('.');
  final slashIndex = trimmed.lastIndexOf(RegExp(r'[\\/]'));
  if (dotIndex > slashIndex && dotIndex >= 0) {
    return trimmed;
  }
  return '$trimmed.${container.id}';
}

String stripKnownExtension(String path) {
  final trimmed = path.trim();
  if (trimmed.isEmpty) {
    return trimmed;
  }
  final dotIndex = trimmed.lastIndexOf('.');
  final slashIndex = trimmed.lastIndexOf(RegExp(r'[\\/]'));
  if (dotIndex > slashIndex && dotIndex >= 0) {
    return trimmed.substring(0, dotIndex);
  }
  return trimmed;
}
