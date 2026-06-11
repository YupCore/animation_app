import 'package:animation_app/features/editor_shell/application/hardware_capability_controller.dart';
import 'package:animation_app/features/editor_shell/domain/hardware_capability_state.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class HardwareCapabilityWindowHost extends ConsumerWidget {
  const HardwareCapabilityWindowHost({super.key});

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final state = ref.watch(hardwareCapabilityControllerProvider);
    if (!state.windowOpen) {
      return const widgets.SizedBox.shrink();
    }
    final colors = ColorScheme.of(context);
    return widgets.Positioned.fill(
      child: widgets.Stack(
        children: [
          widgets.ModalBarrier(
            color: colors.background.withValues(alpha: 0.58),
            dismissible: false,
          ),
          FloatingEditorWindow(
            key: widgets.ValueKey(
              'hardware-capability-window-${state.source.name}-${state.busy}',
            ),
            title: 'Hardware Capabilities',
            titleIcon: widgets.Builder(
              builder: (context) => m.Icon(
                m.Icons.memory_rounded,
                size: 16,
                color: ColorScheme.of(context).mutedForeground,
              ),
            ),
            preferredSize: const widgets.Size(980, 560),
            minSize: const widgets.Size(760, 400),
            margin: const widgets.EdgeInsets.all(32),
            closable: state.canClose,
            surfaceKey: const widgets.ValueKey(
              'hardware-capability-window-surface',
            ),
            titleBarKey: const widgets.ValueKey(
              'hardware-capability-window-titlebar',
            ),
            onClose: () {
              ref
                  .read(hardwareCapabilityControllerProvider.notifier)
                  .closeWindow();
            },
            child: _HardwareCapabilityBody(state: state),
          ),
        ],
      ),
    );
  }
}

class _HardwareCapabilityBody extends ConsumerWidget {
  const _HardwareCapabilityBody({required this.state});

  final HardwareCapabilityState state;

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    if (state.busy) {
      return _TestingBody(progress: state.progress);
    }

    final result = state.result;
    final capabilities = result?.capabilities;
    final errorMessage = state.errorMessage;
    return widgets.Column(
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.Expanded(
          child: widgets.Padding(
            padding: const widgets.EdgeInsets.all(AppDims.panelPadLg),
            child: errorMessage != null
                ? _ErrorBody(message: errorMessage)
                : capabilities == null
                ? _EmptyResultBody(result: result)
                : _ResultBody(result: result, capabilities: capabilities),
          ),
        ),
        _Footer(
          result: result,
          onClose: () {
            ref
                .read(hardwareCapabilityControllerProvider.notifier)
                .closeWindow();
          },
        ),
      ],
    );
  }
}

class _TestingBody extends StatelessWidget {
  const _TestingBody({required this.progress});

  final EngineHardwareCapsProgress? progress;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final fraction = progress?.fraction;
    final phase = progress?.phase.trim();
    final detail = progress?.detail.trim();
    final completedSteps = progress?.completedSteps ?? 0;
    final totalSteps = progress?.totalSteps ?? 0;
    return widgets.Center(
      child: widgets.ConstrainedBox(
        constraints: const widgets.BoxConstraints(maxWidth: 420),
        child: widgets.Column(
          mainAxisSize: widgets.MainAxisSize.min,
          children: [
            SizedBox.square(
              dimension: 28,
              child: CircularProgressIndicator(
                strokeWidth: 2.4,
                color: colors.primary,
              ),
            ),
            const widgets.SizedBox(height: 14),
            Text(
              'Testing hardware capabilities',
              style: TextStyle(
                color: colors.foreground,
                fontSize: 13,
                fontWeight: FontWeight.w600,
              ),
            ),
            const widgets.SizedBox(height: 10),
            widgets.ClipRRect(
              borderRadius: widgets.BorderRadius.circular(3),
              child: LinearProgressIndicator(
                value: fraction,
                minHeight: 5,
                backgroundColor: colors.editorControlSurface,
                color: colors.primary,
              ),
            ),
            const widgets.SizedBox(height: 8),
            Text(
              phase == null || phase.isEmpty ? 'Preparing probe' : phase,
              textAlign: widgets.TextAlign.center,
              style: TextStyle(
                color: colors.foreground,
                fontSize: 11,
                fontWeight: FontWeight.w600,
              ),
            ),
            const widgets.SizedBox(height: 4),
            Text(
              detail == null || detail.isEmpty
                  ? 'Decode and encode support will appear here when the probe finishes.'
                  : detail,
              textAlign: widgets.TextAlign.center,
              style: TextStyle(color: colors.mutedForeground, fontSize: 11),
            ),
            if (totalSteps > 0) ...[
              const widgets.SizedBox(height: 6),
              Text(
                '$completedSteps / $totalSteps steps',
                style: TextStyle(color: colors.mutedForeground, fontSize: 10),
              ),
            ],
          ],
        ),
      ),
    );
  }
}

class _ErrorBody extends StatelessWidget {
  const _ErrorBody({required this.message});

  final String message;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Center(
      child: widgets.ConstrainedBox(
        constraints: const widgets.BoxConstraints(maxWidth: 520),
        child: widgets.Column(
          mainAxisSize: widgets.MainAxisSize.min,
          children: [
            m.Icon(m.Icons.error_outline, size: 30, color: colors.destructive),
            const widgets.SizedBox(height: 12),
            Text(
              'Hardware capability probe failed',
              style: TextStyle(
                color: colors.foreground,
                fontSize: 13,
                fontWeight: FontWeight.w600,
              ),
            ),
            const widgets.SizedBox(height: 8),
            Text(
              message,
              textAlign: widgets.TextAlign.center,
              style: TextStyle(color: colors.mutedForeground, fontSize: 11),
            ),
          ],
        ),
      ),
    );
  }
}

class _EmptyResultBody extends StatelessWidget {
  const _EmptyResultBody({required this.result});

  final EngineHardwareCapsReprobeResult? result;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final reason = result?.reason.trim();
    return widgets.Center(
      child: Text(
        reason == null || reason.isEmpty
            ? 'No hardware capability details were returned.'
            : reason,
        textAlign: widgets.TextAlign.center,
        style: TextStyle(color: colors.mutedForeground, fontSize: 12),
      ),
    );
  }
}

class _ResultBody extends StatelessWidget {
  const _ResultBody({required this.result, required this.capabilities});

  final EngineHardwareCapsReprobeResult? result;
  final EngineHardwareCapabilities capabilities;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.SingleChildScrollView(
      child: widgets.Column(
        crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
        children: [
          widgets.Row(
            children: [
              _ProbeBadge(
                label: result?.cacheUsed == true ? 'Cached' : 'Probed',
                color: result?.cacheUsed == true
                    ? colors.mutedForeground
                    : colors.primary,
              ),
              const widgets.SizedBox(width: AppDims.gapMd),
              if (capabilities.cpuArch.isNotEmpty)
                _ProbeBadge(label: capabilities.cpuArch, color: colors.ring),
              const widgets.Spacer(),
              Text(
                '${capabilities.decode.length} decode, ${capabilities.encode.length} encode',
                style: TextStyle(color: colors.mutedForeground, fontSize: 11),
              ),
            ],
          ),
          const widgets.SizedBox(height: AppDims.sectionGap),
          _DecodeMatrix(rows: capabilities.decode),
          const widgets.SizedBox(height: AppDims.sectionGap),
          _EncodeMatrix(rows: capabilities.encode),
        ],
      ),
    );
  }
}

class _ProbeBadge extends StatelessWidget {
  const _ProbeBadge({required this.label, required this.color});

  final String label;
  final Color color;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return widgets.DecoratedBox(
      decoration: BoxDecoration(
        border: Border.all(color: color.withValues(alpha: 0.5)),
        color: color.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: widgets.Padding(
        padding: const widgets.EdgeInsets.symmetric(horizontal: 8, vertical: 3),
        child: Text(
          label,
          style: TextStyle(
            color: color,
            fontSize: 11,
            fontWeight: FontWeight.w600,
          ),
        ),
      ),
    );
  }
}

class _DecodeMatrix extends StatelessWidget {
  const _DecodeMatrix({required this.rows});

  final List<EngineDecodeCapabilityRow> rows;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return _MatrixShell(
      title: 'Decode',
      emptyText: 'No decode capability rows were returned.',
      header: const _MatrixRow(
        cells: [
          'Status',
          'Codec',
          'Backend',
          'Decoder',
          'Pixel Format',
          'Details',
        ],
        header: true,
      ),
      rows: [
        for (final row in rows)
          _MatrixRow(
            supported: row.supported,
            cells: [
              '',
              _decodeCodecText(row.codecId, row.sampleAsset),
              _fallback(row.backend),
              _fallback(row.decoderId),
              _fallback(row.hwPixFmt),
              _detailText(
                supported: row.supported,
                failureReason: row.failureReason,
              ),
            ],
          ),
      ],
    );
  }
}

class _EncodeMatrix extends StatelessWidget {
  const _EncodeMatrix({required this.rows});

  final List<EngineEncodeCapabilityRow> rows;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return _MatrixShell(
      title: 'Encode',
      emptyText: 'No encode capability rows were returned.',
      header: const _MatrixRow(
        cells: ['Status', 'Codec', 'Encoder', 'Pixel Format', 'Details'],
        header: true,
      ),
      rows: [
        for (final row in rows)
          _MatrixRow(
            supported: row.supported,
            cells: [
              '',
              _fallback(row.codecId),
              _fallback(row.encoderId),
              _fallback(row.chosenPixFmt),
              _fallback(row.failureReason),
            ],
          ),
      ],
    );
  }
}

class _MatrixShell extends StatelessWidget {
  const _MatrixShell({
    required this.title,
    required this.emptyText,
    required this.header,
    required this.rows,
  });

  final String title;
  final String emptyText;
  final _MatrixRow header;
  final List<_MatrixRow> rows;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Column(
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        Text(
          title,
          style: TextStyle(
            color: colors.foreground,
            fontSize: 12,
            fontWeight: FontWeight.w700,
          ),
        ),
        const widgets.SizedBox(height: AppDims.gapMd),
        widgets.DecoratedBox(
          decoration: BoxDecoration(
            border: Border.all(color: colors.border),
            borderRadius: BorderRadius.circular(AppDims.radius),
          ),
          child: rows.isEmpty
              ? widgets.Padding(
                  padding: const widgets.EdgeInsets.all(AppDims.panelPadLg),
                  child: Text(
                    emptyText,
                    style: TextStyle(
                      color: colors.mutedForeground,
                      fontSize: 11,
                    ),
                  ),
                )
              : widgets.Column(
                  crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
                  children: [header, for (final row in rows) row],
                ),
        ),
      ],
    );
  }
}

class _MatrixRow extends StatelessWidget {
  const _MatrixRow({required this.cells, this.supported, this.header = false});

  final List<String> cells;
  final bool? supported;
  final bool header;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final textColor = header ? colors.foreground : colors.mutedForeground;
    final background = header
        ? colors.editorControlSurface.withValues(alpha: 0.62)
        : colors.panel;
    return widgets.Container(
      decoration: BoxDecoration(
        color: background,
        border: Border(
          top: BorderSide(
            color: header
                ? colors.border.withValues(alpha: 0)
                : colors.border.withValues(alpha: 0.55),
          ),
        ),
      ),
      padding: const widgets.EdgeInsets.symmetric(horizontal: 8, vertical: 6),
      child: widgets.Row(
        crossAxisAlignment: widgets.CrossAxisAlignment.start,
        children: [
          widgets.SizedBox(
            width: 48,
            child: header
                ? _CellText(cells[0], color: textColor, strong: true)
                : _StatusIcon(supported: supported == true),
          ),
          for (final cell in cells.skip(1))
            widgets.Expanded(
              child: widgets.Padding(
                padding: const widgets.EdgeInsets.only(left: 8),
                child: _CellText(cell, color: textColor, strong: header),
              ),
            ),
        ],
      ),
    );
  }
}

class _CellText extends StatelessWidget {
  const _CellText(this.text, {required this.color, this.strong = false});

  final String text;
  final Color color;
  final bool strong;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    return Text(
      text,
      maxLines: 3,
      overflow: TextOverflow.ellipsis,
      style: TextStyle(
        color: color,
        fontSize: 11,
        fontWeight: strong ? FontWeight.w700 : FontWeight.w500,
      ),
    );
  }
}

class _StatusIcon extends StatelessWidget {
  const _StatusIcon({required this.supported});

  final bool supported;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Align(
      alignment: widgets.Alignment.centerLeft,
      child: m.Icon(
        supported ? m.Icons.check_circle_rounded : m.Icons.cancel_rounded,
        size: 16,
        color: supported ? colors.primary : colors.destructive,
      ),
    );
  }
}

class _Footer extends StatelessWidget {
  const _Footer({required this.result, required this.onClose});

  final EngineHardwareCapsReprobeResult? result;
  final widgets.VoidCallback onClose;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final reason = result?.reason.trim();
    return widgets.Container(
      decoration: BoxDecoration(
        color: colors.editorControlSurface.withValues(alpha: 0.42),
        border: Border(top: BorderSide(color: colors.border)),
      ),
      padding: const widgets.EdgeInsets.all(AppDims.panelPadLg),
      child: widgets.Row(
        children: [
          widgets.Expanded(
            child: Text(
              reason == null || reason.isEmpty ? 'Probe complete.' : reason,
              overflow: TextOverflow.ellipsis,
              style: TextStyle(color: colors.mutedForeground, fontSize: 11),
            ),
          ),
          const widgets.SizedBox(width: AppDims.gapLg),
          Button.primary(onPressed: onClose, child: const Text('Close')),
        ],
      ),
    );
  }
}

String _fallback(String value) {
  final trimmed = value.trim();
  return trimmed.isEmpty ? '-' : trimmed;
}

String _decodeCodecText(String codecId, String sampleAsset) {
  final codec = _fallback(codecId);
  final sample = sampleAsset.trim().toLowerCase();
  if (sample.contains('main10')) {
    return '$codec Main10';
  }
  if (sample.contains('profile2')) {
    return '$codec Profile 2';
  }
  if (sample.contains('main')) {
    return '$codec Main';
  }
  if (sample.contains('profile0')) {
    return '$codec Profile 0';
  }
  return codec;
}

String _detailText({required bool supported, required String failureReason}) {
  final failure = failureReason.trim();
  if (failure.isNotEmpty) {
    return failure;
  }
  return supported ? 'Success!' : '-';
}
