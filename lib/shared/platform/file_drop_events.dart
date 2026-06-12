import 'dart:async';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter/services.dart';

class NativeFileDropEvent {
  const NativeFileDropEvent({
    required this.paths,
    required this.x,
    required this.y,
  });

  final List<String> paths;
  final double x;
  final double y;

  static NativeFileDropEvent fromEvent(Object? event) {
    if (event is! Map) {
      throw const FormatException('file drop event must be a map');
    }
    final rawPaths = event['paths'];
    final rawX = event['x'];
    final rawY = event['y'];
    if (rawPaths is! List) {
      throw const FormatException('file drop event paths must be a list');
    }
    if (rawX is! num || rawY is! num) {
      throw const FormatException(
        'file drop event coordinates must be numeric',
      );
    }
    return NativeFileDropEvent(
      paths: List<String>.unmodifiable(rawPaths.whereType<String>()),
      x: rawX.toDouble(),
      y: rawY.toDouble(),
    );
  }
}

abstract class NativeFileDropClient {
  const NativeFileDropClient();

  Stream<NativeFileDropEvent> get drops;
}

class MethodChannelNativeFileDropClient implements NativeFileDropClient {
  const MethodChannelNativeFileDropClient({
    EventChannel channel = const EventChannel('app/file_drop_events'),
  }) : _channel = channel;

  final EventChannel _channel;

  @override
  Stream<NativeFileDropEvent> get drops {
    return _channel.receiveBroadcastStream().map(NativeFileDropEvent.fromEvent);
  }
}

final nativeFileDropClientProvider = Provider<NativeFileDropClient>(
  (ref) => const MethodChannelNativeFileDropClient(),
);
