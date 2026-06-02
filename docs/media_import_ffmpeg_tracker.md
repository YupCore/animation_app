# FFmpeg Media Import Tracker

Plan: `docs/media_import_ffmpeg_plan.md`

Status values:

- `Todo`: not started
- `Doing`: active work
- `Blocked`: cannot continue without decision or external fix
- `Done`: implemented and acceptance checks passed

Update rule:

- Update this tracker after each implementation phase.
- Keep the plan document stable unless scope or decisions change.
- Add short notes with concrete files/tests when a phase moves to `Done` or
  `Blocked`.

## Tracker

| Phase | Status | Area | Deliverable | Acceptance | Notes |
|---:|---|---|---|---|---|
| 0 | Todo | Baseline | Guardrails, readings, current test baseline | Current failures recorded or baseline tests pass |  |
| 1 | Todo | Native cache | Byte-budgeted frame cache and gated preview cache | Media under paint layers cannot create persistent composition-frame cache entries |  |
| 2 | Todo | Native assets | Media/cache roots through `AssetResolver` | Media references and disk cache paths resolve through `AssetResolver` |  |
| 3 | Todo | Native model | `LayerKind::Media` and `MediaLayerContent` | Save/load and summaries preserve media metadata |  |
| 4 | Todo | Native FFmpeg | Probe and image sequence detection | Static image, first-frame sequence, folder sequence, FPS default, corrupt/missing tests pass |  |
| 5 | Todo | Native FFmpeg | Video decode session with HW preference/fallback | Debug/test path reports selected hwaccel or software fallback |  |
| 6 | Todo | Native runtime | Media source resolver and GL upload cache | One timeline frame can produce valid media source framebuffer with correct mismatched-FPS timing |  |
| 7 | Todo | Native render | Media layer renderer in compositor | Static image, sequence, and video frames composite in scene |  |
| 8 | Todo | Native cache | Raw RGBA disk post-effect cache | Versioned cache read/write works and stale revisions miss |  |
| 9 | Todo | Native effect | Real fast/gaussian blur effect | Blur works on raster/media layers and stores `PostEffectLayer` cache |  |
| 10 | Todo | Native keyframes | Effect parameter keyframe evaluation | Animated blur params change cache key per frame and hit when revisiting |  |
| 11 | Todo | Bridge | Typed import/media/effect operations | Bad args fail clearly; success returns IDs/snapshots |  |
| 12 | Todo | Flutter media | Import file/folder UX and media panel rows | Widget tests cover import actions, media rows, and errors |  |
| 13 | Todo | Flutter timeline | Media rows, source-type trim behavior, and Effects block before Transform | Static images extend as holds; sequence/video trims cut source in/out; graph editor can keyframe blur params |  |
| 14 | Todo | Flutter FX | AE-style FX panel with watch/keyframe controls | Effect rows edit/keyframe blur params without broad panel rebuild churn |  |
| 15 | Todo | Sampling | Source tools sample media through composition prefix | Smudge/blur/source sampling sees media below active paint layer |  |
| 16 | Todo | E2E | Manual import/playback/scrub/save-load hardening | Mismatched-FPS video/sequence imports, scrubs, composites, keyframed blur animates, cache stays bounded |  |

## Phase Notes

### Phase 0

Pending.

### Phase 1

Pending.

### Phase 2

Pending.

### Phase 3

Pending.

### Phase 4

Pending.

### Phase 5

Pending.

### Phase 6

Pending.

### Phase 7

Pending.

### Phase 8

Pending.

### Phase 9

Pending.

### Phase 10

Pending.

### Phase 11

Pending.

### Phase 12

Pending.

### Phase 13

Pending.

### Phase 14

Pending.

### Phase 15

Pending.

### Phase 16

Pending.
