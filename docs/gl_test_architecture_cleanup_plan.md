# GL Test Architecture Cleanup Plan

## Goal

Reduce order-dependent GL test failures by removing hidden mutable GL state from test code, centralizing context ownership, and separating render-contract coverage from low-level GL state/lifecycle coverage.

This plan treats the current failures as an architecture problem, not a one-off flake problem.

## Problems To Solve

- Too many `EngineCore/tests` cases are effectively GPU integration tests but are shaped like ordinary unit tests.
- Hidden mutable GL helper state can outlive the context that created it.
- WGL setup is duplicated across many test fixtures.
- Tests directly manipulate internal framebuffers and textures instead of going through runtime-owned APIs.
- Passes and helpers do not expose a clear testable GL state contract at their boundaries.
- Raw `glReadPixels`, framebuffer binds, pack alignment changes, and other stateful operations are open-coded in many tests.

## Target End State

- Pure logic tests run without a GL context.
- Render-contract tests use a shared GL test harness and engine-owned setup/readback helpers.
- Low-level GL tests are the only place allowed to manipulate raw GL state directly.
- Shared scratch resources are explicitly owned by a context-scoped runtime owner, not by process-global hidden state.
- Passes/helpers define and test their GL postconditions explicitly.

## Principles

- Keep the cleanup biased toward deletion and consolidation, not wrappers around the current mess.
- Do not build a large test framework. Add only the smallest shared harness and RAII guards that remove real failure modes.
- Tests for renderer behavior should go through runtime-owned APIs, not direct internal framebuffer mutation.
- Hidden process-global GL names are a design bug unless they are explicitly keyed to context lifetime.

## Phase 1: Stabilize The Existing GL Test Surface

Objective: stop repeated fixture-local context setup and make basic GL test entry/exit deterministic.

Changes:

- Add a shared `GlTestEnvironment` / `GlTestFixture` under `EngineCore/tests/`.
- Move hidden WGL context ownership, `makeCurrent()`, asset path setup, GL error drain, and shared helper reset into that harness.
- Migrate current WGL-backed fixtures to derive from the shared fixture instead of copy-pasting `SetUpTestSuite()` / `TearDownTestSuite()`.
- Keep this harness minimal and concrete. It should not become a new abstraction layer over rendering.

Deliverables:

- One shared GL fixture implementation.
- Removal of duplicated WGL bootstrapping from existing GL-backed test files.
- Existing GL suite still builds and runs with no behavioral expansion.

Exit criteria:

- All current WGL-backed test files use the shared fixture.
- Context setup/teardown behavior is defined in one place.
- Shared helper reset is no longer an ad hoc responsibility of each fixture.

## Phase 2: Add Small RAII Test Guards For GL State

Objective: make test-side state mutation local and self-restoring.

Changes:

- Add a tiny `gl_test_scopes.h` with focused guards such as:
  - `ScopedCurrentContext`
  - `ScopedFramebufferBind`
  - `ScopedViewport`
  - `ScopedPackAlignment`
  - `ScopedBlendDisable`
  - `ScopedScissorDisable`
  - optional `ScopedGlErrorScope`
- Use these guards in test helpers and new GL-facing tests.
- Convert open-coded bind/restore patterns in the most stateful tests first.

Deliverables:

- A small set of test-only RAII utilities.
- Fewer tests manually restoring GL state at the end of a case.

Exit criteria:

- Common test-side GL state mutations are handled through guards rather than open-coded restore paths.
- New GL tests no longer need to remember ambient bind/state cleanup manually.

## Phase 3: Separate Test Classes By Responsibility

Objective: stop mixing pure logic tests, render-contract tests, and GL state/lifecycle tests in one mental bucket.

Changes:

- Split `EngineCore/tests` conceptually and in CMake target grouping:
  - `engine_core_tests`
  - `engine_render_contract_tests`
  - `engine_gl_low_level_tests`
- Reclassify current suites:
  - tiled assembler, media render, present, composition, readback path coverage -> render-contract
  - texture/framebuffer/resource restore/state smoke tests -> low-level GL
  - math/serialization/URI/command logic -> core
- Keep test binaries Windows-specific where required by WGL, but make the categories explicit.

Deliverables:

- Clear ownership of what each test target is meant to prove.
- Easier diagnosis when a failure is in behavior coverage versus GL state/lifetime coverage.

Exit criteria:

- The suite structure makes it obvious which tests require a real context and why.
- “Unit test” no longer implicitly means “might spin up half the renderer.”

## Phase 4: Replace Direct Internal GL Mutation In Behavior Tests

Objective: make render-contract tests exercise engine contracts rather than implementation shortcuts.

Changes:

- Audit render-behavior tests that directly call `ensureTile()`, clear internal framebuffers, bind textures directly, or manually write into runtime-owned targets.
- Replace those paths with runtime-owned or pass-owned APIs, for example:
  - tile restore/import APIs
  - source upload helpers
  - composition/present invocation helpers
  - standardized texture/framebuffer readback helpers
- Keep raw GL poking only in low-level GL tests that explicitly test wrappers or resource behavior.

Deliverables:

- Tiled/media/present/composition behavior tests stop depending on private render internals.
- Fewer stale tests that keep passing only because they bypass real runtime bookkeeping.

Exit criteria:

- Render-contract tests prove user-facing renderer behavior through canonical engine paths.
- Direct framebuffer mutation is limited to explicit low-level GL tests.

## Phase 5: Remove Hidden Process-Global GL Scratch State

Objective: eliminate the class of bugs where helper-owned GL objects survive the context they belong to.

Changes:

- Audit `GlHelpers` and nearby GL support code for hidden process-global mutable GL objects and names.
- Move scratch resources behind explicit ownership:
  - preferred: context-scoped owner object
  - acceptable interim: helper state keyed by current context with centralized reset
- Make context teardown/reset semantics explicit and testable.
- Update tests to use the new ownership boundary instead of depending on static helper lifetime.

Deliverables:

- Explicit scratch/supplementary GL resource ownership model.
- No helper-owned GL objects with ambiguous lifetime across context recreation.

Exit criteria:

- Recreating the hidden WGL context does not leave dangling helper-owned GL names behind.
- Shared helper state is tied to an explicit lifetime owner.

## Phase 6: Define And Test GL State Contracts For Passes

Objective: make pass boundaries explicit so regressions fail in one focused place instead of leaking through unrelated tests.

Changes:

- For key passes/helpers, document and test postconditions such as:
  - whether the pass restores framebuffer binding
  - whether it preserves viewport/scissor/blend state
  - whether it expects the caller to set those states
  - whether it leaves any debug or scratch state live
- Start with the most reused owners:
  - `LayerCompositePass`
  - `PresentPass`
  - readback helpers
  - media upload/present helpers where applicable
- Add narrow contract tests rather than rediscovering state contamination through broader integration failures.

Deliverables:

- Explicit GL state contract tests for pass boundaries.
- Fewer downstream failures caused by undocumented state leakage.

Exit criteria:

- Shared passes have documented caller/callee state expectations.
- A pass that leaks or corrupts state fails its own contract test first.

## Suggested Execution Order

1. Phase 1
2. Phase 2
3. Phase 4
4. Phase 5
5. Phase 6
6. Phase 3

Reasoning:

- Shared fixture and RAII guards reduce immediate flake risk first.
- Replacing direct internal mutation should happen before large-scale reclassification so the new structure reflects cleaner contracts.
- Target splitting is valuable, but it is easier once the actual cleanup has reduced ambiguity.

## Risks

- Some tests currently pass only because they bypass runtime bookkeeping. Expect failures when switching them to canonical APIs.
- A few helpers may be relied on by both tests and production code in ways that hide ownership bugs today.
- If the shared fixture grows too much, it can become another opaque framework. Keep it narrow.

## Validation Plan

- Rebuild and run existing GL-backed suites after each phase.
- Prefer targeted shuffled/repeated runs for order-dependent regressions during Phases 1, 2, 4, and 5.
- Keep at least one broad render-contract slice running regularly to catch cross-suite contamination.
- Confirm that pure non-GL tests remain runnable without bringing in the GL harness.

## Non-Goals

- No migration to a different graphics API.
- No attempt to make all renderer behavior testable without a GL context.
- No large compatibility layer preserving every current helper shape.
- No broad rewrite of render passes just to satisfy tests.

## First Concrete Milestone

Implement Phase 1 and Phase 2 together for a small representative subset:

- shared `GlTestFixture`
- small RAII test scopes
- migrate:
  - `tiled_layer_assembler_test.cpp`
  - `gl_resource_lifecycle_test.cpp`
  - `media_source_resolver_gl_test.cpp`

That subset is enough to prove whether the cleanup direction materially reduces hidden state coupling before migrating the rest of the suite.
