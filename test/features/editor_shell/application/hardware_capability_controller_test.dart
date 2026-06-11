import 'package:animation_app/features/editor_shell/application/hardware_capability_controller.dart';
import 'package:animation_app/features/editor_shell/domain/hardware_capability_state.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test('startup probe stays silent', () async {
    final engine = _FakeEngineService();
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(hardwareCapabilityControllerProvider.notifier)
        .initializeEngineAndProbe(1920, 1080);

    final state = container.read(hardwareCapabilityControllerProvider);
    expect(engine.initCalls, 1);
    expect(engine.startupProbeCalls, 1);
    expect(state.windowOpen, isFalse);
    expect(state.busy, isFalse);
    expect(state.result, isNotNull);
  });

  test('manual recheck opens the capabilities window', () async {
    final engine = _FakeEngineService(initialized: true);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(hardwareCapabilityControllerProvider.notifier)
        .recheckHardwareCapabilities();

    final state = container.read(hardwareCapabilityControllerProvider);
    expect(engine.reprobeCalls, 1);
    expect(state.windowOpen, isTrue);
    expect(state.canClose, isTrue);
    expect(state.result, isNotNull);
  });
}

class _FakeEngineService extends EngineService {
  _FakeEngineService({this.initialized = false});

  final bool initialized;
  int initCalls = 0;
  int startupProbeCalls = 0;
  int reprobeCalls = 0;

  @override
  EngineState build() =>
      EngineState(initialized: initialized, textureId: initialized ? 1 : -1);

  @override
  Future<int> init(int width, int height) async {
    initCalls++;
    state = state.copyWith(initialized: true, textureId: 1);
    return 1;
  }

  @override
  Future<EngineHardwareCapsReprobeResult> hardwareCapsStartupProbe() async {
    startupProbeCalls++;
    return const EngineHardwareCapsReprobeResult(
      statusCode: 0,
      cacheUsed: true,
      reprobed: false,
      reason: 'cached',
      capabilities: null,
    );
  }

  @override
  Future<EngineHardwareCapsReprobeResult> hardwareCapsReprobe() async {
    reprobeCalls++;
    return const EngineHardwareCapsReprobeResult(
      statusCode: 0,
      cacheUsed: false,
      reprobed: true,
      reason: 'manual',
      capabilities: null,
    );
  }

  @override
  Future<double> pollHardwareCapsProgress() async => 1.0;
}
