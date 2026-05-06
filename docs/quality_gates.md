# Quality Gates

## Required pre-merge checks
Run from repo root:

```bash
flutter analyze
flutter test -r compact
```

## Targeted quick checks
Use when iterating on one feature before full suite:

```bash
flutter test test/features/toolbar/
flutter test test/features/timeline/
flutter test test/features/media/
flutter test test/features/viewport/
```

## Definition of done for refactor phases
- Analyzer reports no issues.
- Relevant feature tests pass.
- Full test suite passes.

## Flutter layer rule
- For pure UI-shell state, prefer `state + controller/notifier + presentation`.
- Add a per-feature `data/repository` layer only when that feature has a real external boundary (native bridge, disk persistence, network, cache, or background process).
- Avoid repository wrappers that only forward in-memory `copyWith` state transitions.
