# Native Core Streamline Progress

Use this as the refactor handoff hub. Every agent starting a phase should read:

1. `docs/native_core_streamline_refactor_master_plan.md`
2. This progress file
3. `docs/native_core_streamline_audit.md` once Phase 00 creates it
4. The current phase subplan under `docs/native_core_streamline_subplans/`
5. Any previous phase notes recorded here

Do not treat unchecked items as permission to skip the phase. Update this file at the end of each phase with status, changed files, tests run, deferred issues, and the next recommended phase.

## Shared Artifacts

- Audit document: `docs/native_core_streamline_audit.md`
- Master plan: `docs/native_core_streamline_refactor_master_plan.md`
- Subplans: `docs/native_core_streamline_subplans/`
- Generated project index: `docs/index.md`

## Status

- [ ] Phase 00: Baseline Audit And Contracts
- [ ] Phase 01: GL Pass Contracts And State Helpers
- [ ] Phase 02: Paint Layer Runtime And Canvas Removal
- [ ] Phase 03: Renderer Orchestration And Edit Sessions
- [ ] Phase 04: Composition, Effects, And Cache Pipeline
- [ ] Phase 05: Project Runtime Payloads And IO Boundaries
- [ ] Phase 06: Brush Resources And Shader ABI Cleanup
- [ ] Phase 07: GL Resource Lifecycle And Context Restore
- [ ] Phase 08: Validation, Tests, And Regression Gates

## Phase Notes

### Phase 00

- Status: not started.
- Output required: create `docs/native_core_streamline_audit.md`.
- Handoff required: summarize audit findings here before Phase 01 starts.

### Phase 01

- Status: not started.
- Depends on: Phase 00 audit pass state contracts.

### Phase 02

- Status: not started.
- Depends on: Phase 00 `Canvas` responsibility table and Phase 01 GL state contracts.

### Phase 03

- Status: not started.
- Depends on: Phase 02 paint runtime ownership shape.

### Phase 04

- Status: not started.
- Depends on: Phase 03 runtime/edit-session ownership and Phase 05 payload identity if cache key work broadens.

### Phase 05

- Status: not started.
- Depends on: Phase 00 payload identity audit.

### Phase 06

- Status: not started.
- Depends on: Phase 00 brush asset/API dependency audit.

### Phase 07

- Status: not started.
- Depends on: Phase 01 pass contracts and Phase 06 brush resource ownership notes.

### Phase 08

- Status: not started.
- Depends on: all implementation phases and their deferred issue notes.
