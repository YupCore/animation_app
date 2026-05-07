# Quality Gates

Run the checks that match the files changed. If a tool cannot run in the current environment, report the skipped command and reason.

## Flutter Required Checks

Run from repo root:

```bash
flutter analyze
dart run build_runner build --delete-conflicting-outputs
flutter test -r compact
```

Run `build_runner` after changing any `@Riverpod` provider, provider signature, generated part, or dependency version in the Riverpod stack.

## Flutter Targeted Checks

Use while iterating on one feature before the full suite:

```bash
flutter test test/features/toolbar/
flutter test test/features/timeline/
flutter test test/features/media/
flutter test test/features/viewport/
```

For bridge/viewport work, include:

```bash
flutter test test/features/viewport/
flutter test test/widget_test.dart
```

## Native Engine Checks

On Windows, prefer existing presets:

```bash
cmake --preset x64-debug-tests -S EngineCore
cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests
cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests
ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure
```

Use `engine_core_tests` for non-GL logic. Use `engine_gl_tests` when changing GL wrappers, framebuffers, shaders, textures, or context-loss behavior.

## Integrated Windows Checks

For changes touching `windows/`, `lib/shared/engine`, viewport texture hosting, or `EngineCore/include/engine_api.h`, run:

```bash
flutter build windows --debug
```

## Definition Of Done For Refactor Phases

- Analyzer reports no issues.
- Generated Riverpod files are current.
- Relevant feature tests pass.
- Full Flutter test suite passes when Flutter behavior changed.
- Native CMake build/tests pass when EngineCore changed.
- Integrated Windows build passes when the bridge or host plugin changed.

## Flutter Layer Rule

- For pure UI-shell state, prefer `domain + application/controller + presentation`.
- Add a per-feature `data/repository` layer only when that feature has a real external boundary or nontrivial isolated policy.
- Avoid repository wrappers that only forward in-memory `copyWith` state transitions.
