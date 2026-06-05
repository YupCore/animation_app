import 'package:animation_app/shared/engine/engine_export_models.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('export request serializes typed payload', () {
    const request = EngineMediaExportRequest(
      compositionId: 7,
      outputPath: r'D:\exports\shot.mp4',
      container: EngineMediaExportContainer.mp4,
      codec: EngineMediaExportCodec.h264,
      encoderMode: EngineMediaExportEncoderMode.auto,
      rateControl: EngineMediaExportRateControl.vbr,
      bitrateMbps: 12.5,
    );

    expect(request.toMethodChannelPayload(), <String, Object?>{
      'compositionId': 7,
      'outputPath': r'D:\exports\shot.mp4',
      'container': 'mp4',
      'codec': 'h264',
      'encoderMode': 'auto',
      'rateControl': 'vbr',
      'bitrateMbps': 12.5,
    });
  });

  test('capabilities parse typed container codec and encoder families', () {
    final capabilities = EngineMediaExportCapabilities.fromMethodChannelResult(
      <String, Object?>{
        'capabilities': <Object?>[
          <String, Object?>{
            'container': 'mp4',
            'codec': 'h264',
            'hardwareEncoders': <Object?>[
              <String, Object?>{
                'id': 'h264_nvenc',
                'name': 'NVIDIA H.264',
                'family': 'hardware',
              },
            ],
            'softwareEncoders': <Object?>[
              <String, Object?>{
                'id': 'libx264',
                'name': 'libx264',
                'family': 'software',
              },
            ],
          },
        ],
      },
    );

    final capability = capabilities.findCapability(
      container: EngineMediaExportContainer.mp4,
      codec: EngineMediaExportCodec.h264,
    );
    expect(capability, isNotNull);
    expect(capability!.isUsable, isTrue);
    expect(capability.hasHardware, isTrue);
    expect(capability.hardwareEncoders.single.id, 'h264_nvenc');
    expect(
      capability.softwareEncoders.single.family,
      EngineMediaExportEncoderFamily.software,
    );
  });

  test('export events parse started progress completed and failed', () {
    final started = EngineMediaExportEvent.fromEvent(<String, Object?>{
      'type': 'started',
      'compositionId': 3,
      'outputPath': r'D:\exports\shot.webm',
      'totalFrames': 240,
      'completedFrames': 0,
      'resolvedEncoderId': 'vp9_qsv',
      'resolvedEncoderName': 'Intel VP9',
    });
    expect(started, isA<EngineMediaExportStartedEvent>());

    final progress = EngineMediaExportEvent.fromEvent(<String, Object?>{
      'type': 'progress',
      'compositionId': 3,
      'outputPath': r'D:\exports\shot.webm',
      'totalFrames': 240,
      'completedFrames': 120,
      'resolvedEncoderId': 'vp9_qsv',
      'resolvedEncoderName': 'Intel VP9',
    });
    expect(progress, isA<EngineMediaExportProgressEvent>());
    expect(progress.completedFrames, 120);

    final completed = EngineMediaExportEvent.fromEvent(<String, Object?>{
      'type': 'completed',
      'compositionId': 3,
      'outputPath': r'D:\exports\shot.webm',
      'totalFrames': 240,
      'completedFrames': 240,
      'resolvedEncoderId': 'vp9_qsv',
      'resolvedEncoderName': 'Intel VP9',
    });
    expect(completed, isA<EngineMediaExportCompletedEvent>());
    final completedEvent = completed as EngineMediaExportCompletedEvent;
    expect(completedEvent.completion.totalFrames, 240);

    final failed = EngineMediaExportEvent.fromEvent(<String, Object?>{
      'type': 'failed',
      'compositionId': 3,
      'outputPath': r'D:\exports\shot.webm',
      'totalFrames': 240,
      'completedFrames': 75,
      'resolvedEncoderId': 'vp9_qsv',
      'resolvedEncoderName': 'Intel VP9',
      'errorText': 'disk full',
    });
    expect(failed, isA<EngineMediaExportFailedEvent>());
    final failedEvent = failed as EngineMediaExportFailedEvent;
    expect(failedEvent.failure.errorText, 'disk full');
  });

  test('export event parsing rejects malformed payload', () {
    expect(
      () => EngineMediaExportEvent.fromEvent(<String, Object?>{
        'type': 'failed',
        'compositionId': 3,
        'outputPath': r'D:\exports\shot.webm',
        'totalFrames': 240,
        'completedFrames': 75,
        'resolvedEncoderId': 'vp9_qsv',
        'resolvedEncoderName': 'Intel VP9',
      }),
      throwsA(
        isA<PlatformException>().having(
          (error) => error.code,
          'code',
          'ENGINE_INVALID_EXPORT_EVENT',
        ),
      ),
    );
  });
}
