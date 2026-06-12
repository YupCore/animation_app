import 'dart:async';

import 'package:animation_app/features/export/application/composition_export_controller.dart';
import 'package:animation_app/features/export/application/export_file_dialog_client.dart';
import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const _containerSelectWidth = 110.0;
const _codecSelectWidth = 130.0;
const _encoderSelectWidth = 140.0;
const _rateControlSelectWidth = 150.0;
const _bitrateFieldWidth = 92.0;
const _minBitrateMbps = 0.5;
const _maxBitrateMbps = 200.0;

class CompositionExportWindowHost extends ConsumerWidget {
  const CompositionExportWindowHost({super.key});

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final window = ref.watch(
      compositionExportControllerProvider.select(
        (state) => (
          open: state.open,
          compositionId: state.compositionId,
          requestId: state.requestId,
        ),
      ),
    );
    if (!window.open) {
      return const widgets.SizedBox.shrink();
    }
    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey('composition-export-window-${window.requestId}'),
        title: 'Export Composition',
        titleIcon: Builder(
          builder: (context) => m.Icon(
            m.Icons.ios_share_rounded,
            size: 16,
            color: ColorScheme.of(context).mutedForeground,
          ),
        ),
        preferredSize: const widgets.Size(460, 0),
        minSize: const widgets.Size(380, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey('composition-export-window-surface'),
        titleBarKey: const widgets.ValueKey(
          'composition-export-window-titlebar',
        ),
        onClose: () {
          ref
              .read(compositionExportControllerProvider.notifier)
              .closeExportWindow();
        },
        child: _CompositionExportBody(
          key: widgets.ValueKey(
            'composition-export-body-${window.compositionId}',
          ),
          compositionId: window.compositionId,
        ),
      ),
    );
  }
}

class _CompositionExportBody extends ConsumerStatefulWidget {
  const _CompositionExportBody({super.key, required this.compositionId});

  final int compositionId;

  @override
  ConsumerState<_CompositionExportBody> createState() =>
      _CompositionExportBodyState();
}

class _CompositionExportBodyState
    extends ConsumerState<_CompositionExportBody> {
  late CompositionExportDraft _draft;
  late final TextEditingController _pathController;
  late final TextEditingController _bitrateController;
  String? _validationText;
  bool _audioToggleTouched = false;

  @override
  void initState() {
    super.initState();
    final controller = ref.read(compositionExportControllerProvider.notifier);
    _draft = controller.buildInitialDraft(widget.compositionId);
    _pathController = TextEditingController(text: _draft.outputPath);
    _bitrateController = TextEditingController(
      text: _formatBitrate(_draft.bitrateMbps),
    );
  }

  @override
  void dispose() {
    _pathController.dispose();
    _bitrateController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    ref.listen(
      compositionExportControllerProvider.select(
        (state) => (
          capabilities: state.capabilities,
          capabilitiesLoaded: state.capabilitiesLoaded,
          hasAudibleAudioLayers: state.hasAudibleAudioLayers,
        ),
      ),
      (_, next) {
        final normalized = _normalizeDraftWithCapabilities(
          _draft.copyWith(outputPath: _pathController.text.trim()),
          capabilities: next.capabilities,
          capabilitiesLoaded: next.capabilitiesLoaded,
          hasAudibleAudioLayers: next.hasAudibleAudioLayers,
        );
        final nextDraft =
            !_audioToggleTouched &&
                next.hasAudibleAudioLayers &&
                !normalized.includeAudio
            ? normalized.copyWith(includeAudio: true)
            : normalized;
        if (nextDraft == _draft) {
          return;
        }
        setState(() {
          _draft = nextDraft;
          _pathController.text = nextDraft.outputPath;
          _refreshValidationIfVisibleInState();
        });
      },
    );
    final state = ref.watch(compositionExportControllerProvider);
    final controller = ref.read(compositionExportControllerProvider.notifier);
    final composition = controller.lookupComposition(widget.compositionId);
    if (composition == null) {
      return Padding(
        padding: const EdgeInsets.all(AppDims.panelPadLg),
        child: Text(
          'Composition ${widget.compositionId} is not available in the current project.',
          style: TextStyle(color: colors.destructive, fontSize: 12),
        ),
      );
    }
    final currentDraft = _currentDraftForValidation();
    final currentError = _validateDraft(controller);
    final busy = state.jobState.status == CompositionExportJobStatus.running;
    final canStart = !busy && currentError == null && currentDraft != null;
    final fpsText = _formatFps(composition);
    final summary = resolveCompositionExportEncoderSummary(
      draft: _draft.copyWith(outputPath: _pathController.text.trim()),
      capabilities: state.capabilities,
      capabilitiesLoaded: state.capabilitiesLoaded,
    );

    return Padding(
      key: const ValueKey('composition-export-body'),
      padding: const EdgeInsets.all(AppDims.panelPadLg),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text(
            composition.name,
            style: TextStyle(
              color: colors.foreground,
              fontSize: 13,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(height: 4),
          Text(
            '${composition.width}×${composition.height} • $fpsText fps • ${composition.durationFrames}f',
            style: TextStyle(color: colors.mutedForeground, fontSize: 11),
          ),
          const SizedBox(height: 14),
          _OutputPathField(
            pathController: _pathController,
            onChanged: (text) {
              setState(() {
                _draft = _draft.copyWith(outputPath: text);
                _refreshValidationIfVisibleInState();
              });
            },
            onSubmit: () {
              setState(() {
                _draft = _draft.copyWith(
                  outputPath: _pathController.text.trim(),
                );
                _refreshValidationIfVisibleInState();
              });
            },
            onBrowse: _browse,
          ),
          const SizedBox(height: 14),
          _PresetField(
            selectedPresetId: _draft.presetId,
            capabilities: state.capabilities,
            capabilitiesLoaded: state.capabilitiesLoaded,
            onChanged: _applyPreset,
          ),
          const SizedBox(height: 12),
          _ContainerField(
            container: _draft.container,
            capabilities: state.capabilities,
            capabilitiesLoaded: state.capabilitiesLoaded,
            onChanged: _applyContainer,
          ),
          const SizedBox(height: 10),
          _CodecField(
            container: _draft.container,
            codec: _draft.codec,
            capabilities: state.capabilities,
            capabilitiesLoaded: state.capabilitiesLoaded,
            onChanged: (codec) {
              setState(() {
                _draft = _normalizeDraftWithCapabilities(
                  _draft.copyWith(
                    codec: codec,
                    presetId: CompositionExportPreset.custom.id,
                  ),
                  capabilities: state.capabilities,
                  capabilitiesLoaded: state.capabilitiesLoaded,
                  hasAudibleAudioLayers: state.hasAudibleAudioLayers,
                );
                _refreshValidationIfVisibleInState();
              });
            },
          ),
          const SizedBox(height: 10),
          _EncoderField(
            draft: _draft,
            mode: _draft.encoderMode,
            capabilities: state.capabilities,
            capabilitiesLoaded: state.capabilitiesLoaded,
            onChanged: (mode) {
              setState(() {
                _draft = _normalizeDraftWithCapabilities(
                  _draft.copyWith(
                    encoderMode: mode,
                    presetId: CompositionExportPreset.custom.id,
                  ),
                  capabilities: state.capabilities,
                  capabilitiesLoaded: state.capabilitiesLoaded,
                  hasAudibleAudioLayers: state.hasAudibleAudioLayers,
                );
                _refreshValidationIfVisibleInState();
              });
            },
          ),
          const SizedBox(height: 10),
          _RateControlField(
            rateControl: _draft.rateControl,
            onChanged: (rateControl) {
              setState(() {
                _draft = _draft.copyWith(
                  rateControl: rateControl,
                  presetId: CompositionExportPreset.custom.id,
                );
                _refreshValidationIfVisibleInState();
              });
            },
          ),
          const SizedBox(height: 10),
          _BitrateField(
            bitrateController: _bitrateController,
            onChanged: (text) {
              setState(() {
                final bitrate = _parseBitrate(text);
                _draft = _draft.copyWith(
                  presetId: CompositionExportPreset.custom.id,
                  bitrateMbps: bitrate ?? _draft.bitrateMbps,
                );
                _refreshValidationIfVisibleInState();
              });
            },
            onSubmit: () {
              setState(() {
                final bitrate = _parseBitrate(_bitrateController.text);
                if (bitrate != null) {
                  _draft = _draft.copyWith(bitrateMbps: bitrate);
                }
                _refreshValidationIfVisibleInState();
              });
            },
          ),
          if (state.hasAudibleAudioLayers) ...[
            const SizedBox(height: 10),
            _IncludeAudioField(
              value: _draft.includeAudio,
              enabled:
                  exportDraftSupportsAudio(
                    draft: _draft,
                    capabilities: state.capabilities,
                  ) ||
                  !_draft.includeAudio,
              onChanged: (value) {
                setState(() {
                  _audioToggleTouched = true;
                  _draft = _draft.copyWith(includeAudio: value);
                  _refreshValidationIfVisibleInState();
                });
              },
            ),
          ],
          const SizedBox(height: 10),
          _EncoderSummaryRow(summary: summary),
          if (_validationText != null) ...[
            const SizedBox(height: 10),
            Text(
              _validationText!,
              key: const ValueKey('composition-export-validation'),
              style: TextStyle(color: colors.destructive, fontSize: 11),
            ),
          ],
          const SizedBox(height: 12),
          _ActionBar(
            busy: busy,
            canStart: canStart,
            onStart: () => _startExport(currentDraft),
            onCancel: () {
              ref.read(compositionExportControllerProvider.notifier).cancel();
            },
          ),
          if (state.jobState.status == CompositionExportJobStatus.running ||
              state.jobState.status == CompositionExportJobStatus.completed)
            Padding(
              padding: const EdgeInsets.only(top: 10),
              child: _ProgressBar(jobState: state.jobState),
            ),
          if (state.jobState.status == CompositionExportJobStatus.failed &&
              state.jobState.errorText != null)
            Padding(
              padding: const EdgeInsets.only(top: 10),
              child: Text(
                state.jobState.errorText!,
                style: TextStyle(color: colors.destructive, fontSize: 11),
              ),
            ),
        ],
      ),
    );
  }

  void _applyPreset(String presetId) {
    setState(() {
      if (presetId == CompositionExportPreset.custom.id) {
        _draft = _draft.copyWith(presetId: presetId);
      } else {
        final preset = CompositionExportPreset.byId(presetId);
        final capabilities = ref.read(
          compositionExportControllerProvider.select(
            (state) => state.capabilities,
          ),
        );
        final capabilitiesLoaded = ref.read(
          compositionExportControllerProvider.select(
            (state) => state.capabilitiesLoaded,
          ),
        );
        final unsupportedReason = unsupportedCompositionExportPresetReason(
          preset: preset,
          capabilities: capabilities,
          capabilitiesLoaded: capabilitiesLoaded,
        );
        if (unsupportedReason != null) {
          _refreshValidationIfVisibleInState();
          return;
        }
        _draft = _normalizeDraftWithCapabilities(
          applyPresetToExportDraft(
            _draft.copyWith(outputPath: _pathController.text.trim()),
            preset,
          ),
          capabilities: capabilities,
          capabilitiesLoaded: capabilitiesLoaded,
          hasAudibleAudioLayers: ref.read(
            compositionExportControllerProvider.select(
              (state) => state.hasAudibleAudioLayers,
            ),
          ),
        );
        if (_draft.container != preset.container ||
            _draft.codec != preset.codec) {
          _draft = _draft.copyWith(presetId: CompositionExportPreset.custom.id);
        }
        _pathController.text = _draft.outputPath;
        _bitrateController.text = _formatBitrate(_draft.bitrateMbps);
      }
      _refreshValidationIfVisibleInState();
    });
  }

  void _applyContainer(CompositionExportContainer container) {
    setState(() {
      final capabilities = ref.read(
        compositionExportControllerProvider.select(
          (state) => state.capabilities,
        ),
      );
      final capabilitiesLoaded = ref.read(
        compositionExportControllerProvider.select(
          (state) => state.capabilitiesLoaded,
        ),
      );
      _draft = _normalizeDraftWithCapabilities(
        applyContainerToExportDraft(
          _draft.copyWith(outputPath: _pathController.text.trim()),
          container,
        ),
        capabilities: capabilities,
        capabilitiesLoaded: capabilitiesLoaded,
        hasAudibleAudioLayers: ref.read(
          compositionExportControllerProvider.select(
            (state) => state.hasAudibleAudioLayers,
          ),
        ),
      );
      if (_draft.container != container) {
        _draft = _draft.copyWith(presetId: CompositionExportPreset.custom.id);
      }
      _pathController.text = _draft.outputPath;
      _refreshValidationIfVisibleInState();
    });
  }

  Future<void> _browse() async {
    final controller = ref.read(compositionExportControllerProvider.notifier);
    final dialogClient = ref.read(exportFileDialogClientProvider);
    final result = await dialogClient.pickExportSavePath(
      dialogTitle: 'Export Composition',
      fileName: controller.buildDefaultFileName(
        widget.compositionId,
        _draft.container,
      ),
      containerId: _draft.container.id,
    );
    if (!mounted || result == null || result.trim().isEmpty) {
      return;
    }
    setState(() {
      final trimmed = result.trim();
      _pathController.text = trimmed;
      _draft = _draft.copyWith(outputPath: trimmed);
      _refreshValidationIfVisibleInState();
    });
  }

  Future<void> _startExport(CompositionExportDraft? draft) async {
    final controller = ref.read(compositionExportControllerProvider.notifier);
    final error = _validateDraft(controller);
    if (error != null || draft == null) {
      setState(() {
        _validationText = error ?? 'Choose a valid export target.';
      });
      return;
    }
    setState(() {
      _validationText = null;
    });
    await controller.submit(draft);
  }

  CompositionExportDraft? _currentDraftForValidation() {
    final outputPath = _pathController.text.trim();
    final bitrate = _parseBitrate(_bitrateController.text);
    if (bitrate == null) {
      return null;
    }
    return _draft.copyWith(outputPath: outputPath, bitrateMbps: bitrate);
  }

  String? _validateDraft(CompositionExportController controller) {
    final outputPath = _pathController.text.trim();
    if (outputPath.isEmpty) {
      return 'Choose an output file before starting export.';
    }
    final bitrate = _parseBitrate(_bitrateController.text);
    if (bitrate == null) {
      return 'Enter a valid bitrate in Mbps.';
    }
    return controller.validateDraft(
      _draft.copyWith(outputPath: outputPath, bitrateMbps: bitrate),
    );
  }

  void _refreshValidationIfVisibleInState() {
    if (_validationText == null) {
      return;
    }
    _validationText = _validateDraft(
      ref.read(compositionExportControllerProvider.notifier),
    );
  }

  String _formatBitrate(double value) {
    if (value == value.roundToDouble()) {
      return value.toStringAsFixed(0);
    }
    return value.toStringAsFixed(1);
  }

  double? _parseBitrate(String text) {
    final trimmed = text.trim();
    if (trimmed.isEmpty) {
      return null;
    }
    final value = double.tryParse(trimmed);
    if (value == null || !value.isFinite) {
      return null;
    }
    return value.clamp(_minBitrateMbps, _maxBitrateMbps);
  }

  String _formatFps(EngineCompositionSnapshot composition) {
    if (composition.fpsDenominator == 0) {
      return '?';
    }
    return (composition.fpsNumerator / composition.fpsDenominator)
        .toStringAsFixed(3)
        .replaceAll(RegExp(r'0+$'), '')
        .replaceAll(RegExp(r'\.$'), '');
  }

  CompositionExportDraft _normalizeDraftWithCapabilities(
    CompositionExportDraft draft, {
    required List<CompositionExportCapability> capabilities,
    required bool capabilitiesLoaded,
    required bool hasAudibleAudioLayers,
  }) {
    return normalizeCompositionExportDraft(
      draft: draft,
      capabilities: capabilities,
      capabilitiesLoaded: capabilitiesLoaded,
      hasAudibleAudioLayers: hasAudibleAudioLayers,
    );
  }
}

class _IncludeAudioField extends StatelessWidget {
  const _IncludeAudioField({
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final bool value;
  final bool enabled;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      children: [
        SizedBox(
          width: 110,
          child: Text(
            'Audio',
            style: TextStyle(color: colors.mutedForeground, fontSize: 11),
          ),
        ),
        IgnorePointer(
          ignoring: !enabled,
          child: Opacity(
            opacity: enabled ? 1.0 : 0.45,
            child: Row(
              children: [
                EditorSwitch(
                  key: const ValueKey('composition-export-include-audio'),
                  value: value,
                  onChanged: onChanged,
                  enabled: enabled,
                ),
                const SizedBox(width: 8),
                Text('Include muxed audio').xSmall,
              ],
            ),
          ),
        ),
      ],
    );
  }
}

class _OutputPathField extends StatelessWidget {
  const _OutputPathField({
    required this.pathController,
    required this.onChanged,
    required this.onSubmit,
    required this.onBrowse,
  });

  final TextEditingController pathController;
  final ValueChanged<String> onChanged;
  final VoidCallback onSubmit;
  final VoidCallback onBrowse;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.fromLTRB(10, 8, 10, 10),
      decoration: BoxDecoration(
        color: colors.editorControlSurface,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text(
            'Output file',
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(height: 6),
          Row(
            children: [
              Expanded(
                child: SizedBox(
                  height: 28,
                  child: TextField(
                    key: const ValueKey('composition-export-path'),
                    controller: pathController,
                    filled: true,
                    onChanged: onChanged,
                    onSubmitted: (_) => onSubmit(),
                    onEditingComplete: onSubmit,
                  ),
                ),
              ),
              const SizedBox(width: 8),
              Button.outline(
                key: const ValueKey('composition-export-browse'),
                onPressed: onBrowse,
                child: const Text('Browse...').xSmall,
              ),
            ],
          ),
        ],
      ),
    );
  }
}

class _PresetField extends StatelessWidget {
  const _PresetField({
    required this.selectedPresetId,
    required this.capabilities,
    required this.capabilitiesLoaded,
    required this.onChanged,
  });

  final String selectedPresetId;
  final List<CompositionExportCapability> capabilities;
  final bool capabilitiesLoaded;
  final ValueChanged<String> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _FieldRow(
      label: 'Preset',
      child: Select<String>(
        key: const ValueKey('composition-export-preset'),
        filled: true,
        value: selectedPresetId,
        itemBuilder: (context, value) => Text(
          _presetLabel(
            value,
            capabilities: capabilities,
            capabilitiesLoaded: capabilitiesLoaded,
          ),
        ).xSmall,
        onChanged: (value) {
          if (value != null) {
            onChanged(value);
          }
        },
        popup: SelectPopup(
          items: SelectItemList(
            children: [
              for (final preset in CompositionExportPreset.defaults)
                Builder(
                  builder: (context) {
                    final unsupportedReason =
                        unsupportedCompositionExportPresetReason(
                          preset: preset,
                          capabilities: capabilities,
                          capabilitiesLoaded: capabilitiesLoaded,
                        );
                    final enabled = unsupportedReason == null;
                    final label = _presetLabel(
                      preset.id,
                      capabilities: capabilities,
                      capabilitiesLoaded: capabilitiesLoaded,
                    );
                    final item = SizedBox(
                      width: 220,
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Text(
                            label,
                            style: TextStyle(
                              color: enabled
                                  ? colors.foreground
                                  : colors.mutedForeground,
                              fontSize: 11,
                            ),
                          ),
                          Text(
                            _presetDescription(
                              preset,
                              unsupportedReason: unsupportedReason,
                            ),
                            style: TextStyle(
                              color: colors.mutedForeground,
                              fontSize: 11,
                            ),
                          ),
                        ],
                      ),
                    );
                    return SelectItemButton(
                      value: preset.id,
                      enabled: enabled,
                      child: unsupportedReason == null
                          ? item
                          : AppTooltip(message: unsupportedReason, child: item),
                    );
                  },
                ),
            ],
          ),
        ).call,
      ),
    );
  }

  String _presetLabel(
    String id, {
    required List<CompositionExportCapability> capabilities,
    required bool capabilitiesLoaded,
  }) {
    try {
      final preset = CompositionExportPreset.byId(id);
      final unsupportedReason = unsupportedCompositionExportPresetReason(
        preset: preset,
        capabilities: capabilities,
        capabilitiesLoaded: capabilitiesLoaded,
      );
      if (unsupportedReason != null) {
        return '${preset.label} (Unavailable on this system)';
      }
      return preset.label;
    } catch (_) {
      return id;
    }
  }

  String _presetDescription(
    CompositionExportPreset preset, {
    required String? unsupportedReason,
  }) {
    if (unsupportedReason != null) {
      return unsupportedReason;
    }
    return '${preset.container.label} • ${preset.codec.label} • '
        '${preset.rateControl.label.toLowerCase()} • '
        '${preset.bitrateMbps.toStringAsFixed(preset.bitrateMbps == preset.bitrateMbps.roundToDouble() ? 0 : 1)} Mbps';
  }
}

class _ContainerField extends StatelessWidget {
  const _ContainerField({
    required this.container,
    required this.capabilities,
    required this.capabilitiesLoaded,
    required this.onChanged,
  });

  final CompositionExportContainer container;
  final List<CompositionExportCapability> capabilities;
  final bool capabilitiesLoaded;
  final ValueChanged<CompositionExportContainer> onChanged;

  @override
  Widget build(BuildContext context) {
    final options = supportedCompositionExportContainers(
      capabilities: capabilities,
      capabilitiesLoaded: capabilitiesLoaded,
    );
    return _FieldRow(
      label: 'Container',
      childWidth: _containerSelectWidth,
      child: SizedBox(
        height: 28,
        child: Select<CompositionExportContainer>(
          key: const ValueKey('composition-export-container'),
          filled: true,
          value: container,
          itemBuilder: (context, value) => Text(value.label).xSmall,
          onChanged: (next) {
            if (next != null) {
              onChanged(next);
            }
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final option in options)
                  SelectItemButton(
                    value: option,
                    child: SizedBox(
                      width: _containerSelectWidth - 28,
                      child: Text(option.label).xSmall,
                    ),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}

class _CodecField extends StatelessWidget {
  const _CodecField({
    required this.container,
    required this.codec,
    required this.capabilities,
    required this.capabilitiesLoaded,
    required this.onChanged,
  });

  final CompositionExportContainer container;
  final CompositionExportCodec codec;
  final List<CompositionExportCapability> capabilities;
  final bool capabilitiesLoaded;
  final ValueChanged<CompositionExportCodec> onChanged;

  @override
  Widget build(BuildContext context) {
    final options = supportedCompositionExportCodecsForContainer(
      container: container,
      capabilities: capabilities,
      capabilitiesLoaded: capabilitiesLoaded,
    );
    return _FieldRow(
      label: 'Codec',
      childWidth: _codecSelectWidth,
      child: SizedBox(
        height: 28,
        child: Select<CompositionExportCodec>(
          key: const ValueKey('composition-export-codec'),
          filled: true,
          value: codec,
          itemBuilder: (context, value) => Text(value.label).xSmall,
          onChanged: (next) {
            if (next != null && next.isSupportedIn(container)) {
              onChanged(next);
            }
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final option in options)
                  SelectItemButton(
                    value: option,
                    child: SizedBox(
                      width: _codecSelectWidth - 28,
                      child: Text(option.label).xSmall,
                    ),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}

class _EncoderField extends StatelessWidget {
  const _EncoderField({
    required this.draft,
    required this.mode,
    required this.capabilities,
    required this.capabilitiesLoaded,
    required this.onChanged,
  });

  final CompositionExportDraft draft;
  final CompositionExportEncoderMode mode;
  final List<CompositionExportCapability> capabilities;
  final bool capabilitiesLoaded;
  final ValueChanged<CompositionExportEncoderMode> onChanged;

  @override
  Widget build(BuildContext context) {
    final options = supportedCompositionExportEncoderModes(
      draft: draft,
      capabilities: capabilities,
      capabilitiesLoaded: capabilitiesLoaded,
    );
    return _FieldRow(
      label: 'Encoder mode',
      childWidth: _encoderSelectWidth,
      child: SizedBox(
        height: 28,
        child: Select<CompositionExportEncoderMode>(
          key: const ValueKey('composition-export-encoder-mode'),
          filled: true,
          value: mode,
          itemBuilder: (context, value) => Text(value.label).xSmall,
          onChanged: (next) {
            if (next != null) {
              onChanged(next);
            }
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final option in options)
                  SelectItemButton(
                    value: option,
                    child: SizedBox(
                      width: _encoderSelectWidth - 28,
                      child: Text(option.label).xSmall,
                    ),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}

class _RateControlField extends StatelessWidget {
  const _RateControlField({required this.rateControl, required this.onChanged});

  final CompositionExportRateControl rateControl;
  final ValueChanged<CompositionExportRateControl> onChanged;

  @override
  Widget build(BuildContext context) {
    return _FieldRow(
      label: 'Rate control',
      childWidth: _rateControlSelectWidth,
      child: SizedBox(
        height: 28,
        child: Select<CompositionExportRateControl>(
          key: const ValueKey('composition-export-rate-control'),
          filled: true,
          value: rateControl,
          itemBuilder: (context, value) => Text(value.label).xSmall,
          onChanged: (next) {
            if (next != null) {
              onChanged(next);
            }
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final option in CompositionExportRateControl.values)
                  SelectItemButton(
                    value: option,
                    child: SizedBox(
                      width: _rateControlSelectWidth - 28,
                      child: Text(option.label).xSmall,
                    ),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}

class _BitrateField extends StatelessWidget {
  const _BitrateField({
    required this.bitrateController,
    required this.onChanged,
    required this.onSubmit,
  });

  final TextEditingController bitrateController;
  final ValueChanged<String> onChanged;
  final VoidCallback onSubmit;

  @override
  Widget build(BuildContext context) {
    return _FieldRow(
      label: 'Bitrate',
      trailing: 'Mbps',
      child: SizedBox(
        width: _bitrateFieldWidth,
        height: 28,
        child: TextField(
          key: const ValueKey('composition-export-bitrate'),
          controller: bitrateController,
          keyboardType: const TextInputType.numberWithOptions(decimal: true),
          inputFormatters: [
            FilteringTextInputFormatter.allow(RegExp(r'[0-9.]')),
          ],
          onChanged: onChanged,
          onSubmitted: (_) => onSubmit(),
          onEditingComplete: onSubmit,
        ),
      ),
    );
  }
}

class _EncoderSummaryRow extends StatelessWidget {
  const _EncoderSummaryRow({required this.summary});

  final CompositionExportEncoderSummary summary;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      key: const ValueKey('composition-export-encoder-summary'),
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
      decoration: BoxDecoration(
        color: colors.editorControlSurface.withValues(alpha: 0.5),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Row(
        children: [
          Icon(
            summary.isHardwareAccelerated
                ? m.Icons.bolt_rounded
                : m.Icons.memory_rounded,
            size: 14,
            color: colors.mutedForeground,
          ),
          const SizedBox(width: 6),
          Expanded(
            child: Text(
              summary.encoderName.isEmpty
                  ? 'Encoder: unavailable'
                  : 'Encoder: ${summary.encoderName}',
              style: TextStyle(color: colors.mutedForeground, fontSize: 11),
              overflow: TextOverflow.ellipsis,
            ),
          ),
        ],
      ),
    );
  }
}

class _ActionBar extends StatelessWidget {
  const _ActionBar({
    required this.busy,
    required this.canStart,
    required this.onStart,
    required this.onCancel,
  });

  final bool busy;
  final bool canStart;
  final VoidCallback onStart;
  final VoidCallback onCancel;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisAlignment: MainAxisAlignment.end,
      children: [
        if (busy)
          Button.outline(
            key: const ValueKey('composition-export-cancel'),
            onPressed: onCancel,
            child: const Text('Cancel').xSmall,
          )
        else
          Button.primary(
            key: const ValueKey('composition-export-start'),
            enabled: canStart,
            onPressed: onStart,
            child: const Text('Start Export').xSmall,
          ),
      ],
    );
  }
}

class _ProgressBar extends StatelessWidget {
  const _ProgressBar({required this.jobState});

  final CompositionExportJobState jobState;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        ClipRRect(
          borderRadius: BorderRadius.circular(2),
          child: LinearProgressIndicator(
            value: jobState.progress.clamp(0.0, 1.0),
            minHeight: 4,
            backgroundColor: colors.editorControlSurface,
            color: colors.primary,
          ),
        ),
      ],
    );
  }
}

class _FieldRow extends StatelessWidget {
  const _FieldRow({
    required this.label,
    this.child,
    this.childWidth,
    this.trailing,
  });

  final String label;
  final Widget? child;
  final double? childWidth;
  final String? trailing;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      crossAxisAlignment: CrossAxisAlignment.center,
      children: [
        SizedBox(
          width: 110,
          child: Text(
            label,
            style: TextStyle(color: colors.mutedForeground, fontSize: 11),
          ),
        ),
        if (child != null) SizedBox(width: childWidth ?? 160, child: child),
        if (trailing != null) ...[
          const SizedBox(width: 6),
          Text(
            trailing!,
            style: TextStyle(color: colors.mutedForeground, fontSize: 11),
          ),
        ],
      ],
    );
  }
}
