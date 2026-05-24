import 'dart:async';

import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:shadcn_flutter/shadcn_flutter.dart';

Future<void> showFloatingConfirmationWindow({
  required widgets.BuildContext context,
  required String title,
  required String message,
  required String confirmLabel,
  required FutureOr<void> Function() onConfirm,
  String cancelLabel = 'Cancel',
  bool destructive = false,
  widgets.Widget? details,
}) async {
  final completer = Completer<void>();
  late final widgets.OverlayEntry entry;
  void close() {
    if (entry.mounted) {
      entry.remove();
    }
    if (!completer.isCompleted) {
      completer.complete();
    }
  }

  entry = widgets.OverlayEntry(
    builder: (overlayContext) => widgets.Positioned.fill(
      child: widgets.Stack(
        children: [
          widgets.ModalBarrier(
            dismissible: true,
            color: const widgets.Color(0x66000000),
            onDismiss: close,
          ),
          FloatingEditorWindow(
            title: title,
            preferredSize: const widgets.Size(380, 0),
            minSize: const widgets.Size(320, 0),
            margin: widgets.EdgeInsets.zero,
            shrinkWrapHeight: true,
            onClose: close,
            child: _FloatingConfirmationBody(
              message: message,
              confirmLabel: confirmLabel,
              cancelLabel: cancelLabel,
              destructive: destructive,
              details: details,
              onCancel: close,
              onConfirm: () async {
                await onConfirm();
                close();
              },
            ),
          ),
        ],
      ),
    ),
  );
  widgets.Overlay.of(context, rootOverlay: true).insert(entry);
  return completer.future;
}

class _FloatingConfirmationBody extends widgets.StatefulWidget {
  const _FloatingConfirmationBody({
    required this.message,
    required this.confirmLabel,
    required this.cancelLabel,
    required this.destructive,
    required this.onCancel,
    required this.onConfirm,
    this.details,
  });

  final String message;
  final String confirmLabel;
  final String cancelLabel;
  final bool destructive;
  final widgets.Widget? details;
  final widgets.VoidCallback onCancel;
  final Future<void> Function() onConfirm;

  @override
  widgets.State<_FloatingConfirmationBody> createState() =>
      _FloatingConfirmationBodyState();
}

class _FloatingConfirmationBodyState
    extends widgets.State<_FloatingConfirmationBody> {
  bool _busy = false;
  String? _errorMessage;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Column(
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.Padding(
          padding: const widgets.EdgeInsets.fromLTRB(16, 14, 16, 14),
          child: widgets.Column(
            mainAxisSize: widgets.MainAxisSize.min,
            crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
            children: [
              widgets.Text(
                widget.message,
                style: widgets.TextStyle(
                  color: colors.foreground,
                  fontSize: 12,
                ),
              ),
              if (widget.details != null) ...[
                const widgets.SizedBox(height: AppDims.gapMd),
                widget.details!,
              ],
              if (_errorMessage != null) ...[
                const widgets.SizedBox(height: AppDims.gapMd),
                widgets.DecoratedBox(
                  decoration: widgets.BoxDecoration(
                    color: colors.destructive.withValues(alpha: 0.12),
                    border: widgets.Border.all(
                      color: colors.destructive.withValues(alpha: 0.42),
                    ),
                    borderRadius: widgets.BorderRadius.circular(AppDims.radius),
                  ),
                  child: widgets.Padding(
                    padding: const widgets.EdgeInsets.all(AppDims.gapMd),
                    child: widgets.Text(
                      _errorMessage!,
                      overflow: widgets.TextOverflow.ellipsis,
                      style: widgets.TextStyle(color: colors.destructive),
                    ).xSmall.singleLine.ellipsis,
                  ),
                ),
              ],
            ],
          ),
        ),
        widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            border: widgets.Border(
              top: widgets.BorderSide(color: colors.border),
            ),
          ),
          child: widgets.Padding(
            padding: const widgets.EdgeInsets.fromLTRB(16, 12, 16, 12),
            child: widgets.Row(
              mainAxisAlignment: widgets.MainAxisAlignment.end,
              children: [
                _ConfirmActionButton(
                  label: widget.cancelLabel,
                  enabled: !_busy,
                  onTap: widget.onCancel,
                ),
                const widgets.SizedBox(width: AppDims.gapMd),
                _ConfirmActionButton(
                  label: _busy ? 'Working' : widget.confirmLabel,
                  enabled: !_busy,
                  destructive: widget.destructive,
                  onTap: _confirm,
                ),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Future<void> _confirm() async {
    if (_busy) {
      return;
    }
    setState(() {
      _busy = true;
      _errorMessage = null;
    });
    try {
      await widget.onConfirm();
    } catch (error) {
      if (mounted) {
        setState(() {
          _busy = false;
          _errorMessage = error.toString();
        });
      }
    }
  }
}

class _ConfirmActionButton extends widgets.StatelessWidget {
  const _ConfirmActionButton({
    required this.label,
    required this.enabled,
    required this.onTap,
    this.destructive = false,
  });

  final String label;
  final bool enabled;
  final bool destructive;
  final widgets.VoidCallback onTap;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final baseColor = destructive ? colors.destructive : colors.primary;
    return widgets.GestureDetector(
      behavior: widgets.HitTestBehavior.opaque,
      onTap: enabled ? onTap : null,
      child: widgets.Container(
        height: 26,
        constraints: const widgets.BoxConstraints(minWidth: 72),
        alignment: widgets.Alignment.center,
        padding: const widgets.EdgeInsets.symmetric(
          horizontal: AppDims.panelPadLg,
        ),
        decoration: widgets.BoxDecoration(
          color: enabled
              ? baseColor.withValues(alpha: destructive ? 0.22 : 0.18)
              : colors.card.withValues(alpha: 0.45),
          border: widgets.Border.all(
            color: enabled
                ? baseColor.withValues(alpha: destructive ? 0.7 : 0.55)
                : colors.border,
          ),
          borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
        ),
        child: widgets.Text(
          label,
          overflow: widgets.TextOverflow.ellipsis,
        ).xSmall.singleLine.ellipsis.foreground,
      ),
    );
  }
}
