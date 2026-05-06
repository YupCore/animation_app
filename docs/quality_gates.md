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
