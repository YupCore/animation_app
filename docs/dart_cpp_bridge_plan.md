# Dart / C++ Bridge Plan

This plan moves AnimationAPP bridge traffic away from ad hoc maps, MessagePack-wrapped JSON, renderer-owned command parsing, and protobuf ceremony. The bridge should be a boring byte pipe with explicit commands and tiny mirrored serializers.

`zpp::serializer` is allowed as a C++ field-order serialization helper. It is not the protocol identity system. Dart does not port `serializer.h`; Dart reads and writes the agreed wire fields in the agreed order.

## Current Verdict

The current bridge works, but parts of it are still scaffolding pretending to be architecture:

- Pointer input crosses as a Dart map per event through `MethodChannel`, then becomes a heap-allocated `std::function` task. Bad path for brush strokes.
- Brush settings use MessagePack, but native immediately turns payloads into `nlohmann::json`. That is binary cosplay, not a lean bridge.
- `EngineResponse` calls binary bytes `json_payload`, and `engine_post_command` takes `json_command`. Names this wrong should not survive.
- `Renderer::handleCommand` owns command serialization, preset listing, and bridge payload parsing. Renderer is doing bridge chores it has no business doing.
- Dart maps pointer positions to canvas/document pixels, then native remaps the received coordinates again. That is a coordinate contract bug.
- Save/load native failures are too vague. Dart can update state after native may have failed.

## Target Shape

Use one explicit byte command path for normal editor state, a raw input fast lane for pointer traffic, and native-owned presentation for pixels:

```text
Flutter editor controllers/services
  -> EngineService / narrow typed bridge clients
  -> Lane A: explicit slow MethodChannel calls
  -> Lane B: centralized command byte pipe
  -> Lane C: raw binary input fast lane
  -> Lane D: native-owned viewport presentation
  -> Windows host glue / future platform host glue
  -> EngineCore C ABI
  -> renderer, canvas, brush, assets
```

Rules:

- One centralized byte pipe is fine for structured editor commands.
- Command identity is a project-owned `Command` enum, not zpp polymorphism.
- Payload identity comes from the command value, not from type hashes, reflection, or registries.
- Each mirrored type has explicit serialization order and tests.
- zpp may serialize simple C++ structs in that order.
- Dart mirrors only the wire contract with a small `BinaryReader` / `BinaryWriter`.
- Keep raw C ABI structs for hot input and frame/presentation data.
- Keep pixels native-owned. Dart sees texture ids, never pixel buffers.

## What This Plan Rejects

- No protobuf toolchain for this bridge. It adds schema generation, generated files, runtime dependency, and build friction before the app has a problem that needs it.
- No full Dart port of `serializer.h`. That would be a homemade compatibility trap.
- No zpp polymorphic IDs, SHA1-derived type IDs, or type registries across the bridge.
- No generic field patch virtual machine.
- No per-field dirty bit table for every app model.
- No unconstrained C++ types on the wire.
- No relying on "same struct defs" without binary round-trip tests.
- No `Map<String, dynamic>` or `nlohmann::json` as the native command model.

## Wire Contract

The bridge wire format is deliberately small:

```text
command: u32, project-owned enum
payload: command-specific bytes
response: command-specific bytes or empty payload plus status
```

Preferred C ABI shape:

```cpp
enum class EngineCommand : std::uint32_t {
    SetBrushSettings = 1,
    GetBrushSettings = 2,
    ListBrushPresets = 3,
    LoadBrushPreset = 4,
};

EngineStatus engine_post_command(
    EngineHandle* engine,
    std::uint32_t command,
    const std::uint8_t* payload,
    std::size_t payload_size);

EngineStatus engine_take_response(
    EngineHandle* engine,
    std::uint8_t* out_payload,
    std::size_t out_capacity,
    std::size_t* out_size);
```

That exact API can change during implementation, but the shape should stay boring: command enum in, bytes in, status out, bytes out when needed. Do not smuggle a second protocol into the payload.

## Serialization Subset

Use only a bridge-safe subset:

- `u8`, `i32`, `u32`, `i64`, `u64`
- `f32`, `f64`
- UTF-8 string as length-prefixed bytes
- lists as length-prefixed repeated items
- enums as explicit fixed-width integer underlying types
- structs as fields in declared order

Avoid for bridge payloads:

- raw C++ `bool` unless the contract says it is `u8` on the wire
- pointers
- references
- polymorphic types
- `std::variant` until a command truly needs tagged alternatives
- arbitrary maps/sets
- platform-dependent structs
- raw memory dumps of structs with padding

zpp serializes fundamental values by copying their raw bytes. That means the wire format depends on integer size, enum underlying type, bool representation, float layout, endianness, field order, and container element type. Pretending that does not matter is how this bridge turns into archaeological garbage later.

For this app, use little-endian fixed-width fields and verify both sides. Windows is the wired host today, but tests should pin the bytes so future ports do not guess.

## Example Mirrored Type

C++ owns the struct and the zpp field-order helper:

```cpp
struct BrushSettings {
    float size = 10.0f;
    float opacity = 1.0f;
    std::uint32_t blendMode = 0;
    std::string name;

    template <typename Archive, typename Self>
    static void serialize(Archive& ar, Self& self) {
        ar(self.size, self.opacity, self.blendMode, self.name);
    }
};
```

Dart mirrors the bytes, not the C++ implementation:

```dart
factory BrushSettings.readFrom(BinaryReader r) {
  return BrushSettings(
    size: r.readF32(),
    opacity: r.readF32(),
    blendMode: r.readU32(),
    name: r.readStringUtf8(),
  );
}

void writeTo(BinaryWriter w) {
  w.writeF32(size);
  w.writeF32(opacity);
  w.writeU32(blendMode);
  w.writeStringUtf8(name);
}
```

The order is the contract. If it changes, the test bytes change, and that change must be intentional.

## Dart Binary IO

Add a small Dart binary package under `lib/shared/engine/binary/` or similar:

```dart
int readU8();
int readI32();
int readU32();
int readI64();
BigInt readU64();
double readF32();
double readF64();
bool readBoolU8();
String readStringUtf8();
List<T> readList<T>(T Function() readItem);
```

Matching writer methods:

```dart
void writeU8(int value);
void writeI32(int value);
void writeU32(int value);
void writeI64(int value);
void writeU64(BigInt value);
void writeF32(double value);
void writeF64(double value);
void writeBoolU8(bool value);
void writeStringUtf8(String value);
void writeList<T>(Iterable<T> values, void Function(T value) writeItem);
```

Keep this library dumb. Bounds checks, clear errors, little-endian reads/writes, and no attempt to become a Dart clone of zpp.

## Implementation Touchpoints

Dart bridge:

- `lib/shared/engine/engine_service.dart`: public bridge surface and typed MethodChannel methods.
- `lib/shared/engine/brush_settings_service.dart`: current MessagePack brush client; replace live paths with binary command payloads.
- `lib/shared/engine/engine_input.dart`: current pointer map payload; later raw binary encoder/batcher.
- `lib/shared/engine/brush_settings/*.dart`: Dart brush app model and binary read/write helpers.
- `lib/features/right_panel/application/right_panel_brush_controller.dart`: full brush settings commit point; no generic patch generator.
- `lib/features/viewport/application/viewport_input_session.dart`: coordinate normalization and input lifecycle owner.

Windows host:

- `windows/runner/engine_plugin.cpp`: MethodChannel parsing, render thread task queue, command byte forwarding, raw input batch decode, presentation buffers.
- `windows/runner/engine_plugin.h`: host state for queues, buffers, counters, and future input batch state.

EngineCore:

- `EngineCore/include/engine_api.h`: C ABI status, command enum, byte entrypoints, raw input structs, frame info.
- `EngineCore/src/engine_api.cpp`: handle validation, command dispatch, payload decode/encode boundary, status/error storage.
- `EngineCore/src/rendering/renderer.cpp`: remove bridge serialization and coordinate remap bug; keep rendering.
- `EngineCore/src/rendering/canvas.cpp`: apply brush snapshots to actual native brush/canvas state.
- `EngineCore/src/brush_engine/brush.cpp`: keep storage conversion separate from live bridge conversion.
- `EngineCore/include/brush_engine/brush_preset.h`: preset storage may keep MessagePack if useful; do not confuse storage with transport.
- `EngineCore/vendor/serializer/serializer.h`: zpp helper source. Vendor file is not hand-edited.

Tests:

- `test/shared/engine/engine_service_test.dart`: typed bridge methods and malformed binary responses.
- `test/shared/engine/brush_settings_test.dart`: app model binary encode/decode.
- `test/shared/engine/engine_input_test.dart`: raw input binary layout once fast lane starts.
- `test/features/viewport/application/viewport_input_session_test.dart`: coordinate and lifecycle ordering.
- `EngineCore/tests/*_test.cpp`: non-GL zpp encode/decode, command dispatch, raw input decode tests.

## Lane A: Explicit Slow Commands

Keep simple commands explicit. MethodChannel maps are acceptable for tiny arguments such as width, height, and file path:

- `init`
- `dispose`
- `resizeOutput`
- `saveProject`
- `loadProject`

Do not route these through a byte protocol just to look consistent. Consistency that adds indirection is not engineering; it is tidying a drawer while the house leaks.

## Lane B: Binary Command Payloads

Use the command byte pipe for structured, low-to-medium rate editor state:

- Full brush settings snapshot.
- Brush preset list/load request/response.
- Future layer scalar state.
- Future timeline/keyframe payloads.
- Future effect parameter payloads.
- Project/document metadata commands when they stop being tiny.

Apply model:

```text
Dart app model
  -> BinaryWriter writes command-specific fields
  -> MethodChannel Uint8List
  -> Windows host passes command + bytes to C ABI
  -> EngineCore dispatches by EngineCommand
  -> command handler decodes payload into a plain native struct
  -> engine owner applies state
```

C++ response model:

```text
engine owner fills plain response struct
  -> zpp writes fields into engine-owned response buffer
  -> C ABI exposes/copies response bytes
  -> host copies into Flutter Uint8List
  -> Dart BinaryReader reads command-specific fields
```

Do not put command parsing in `Renderer`. `engine_api.cpp` can dispatch commands and then call the owner that actually owns the state.

## Brush Settings Direction

Brush is first binary command domain because the current live bridge path is ugly and wasteful.

Commands:

- `GetBrushSettings`: returns full `BrushSettings`.
- `SetBrushSettings`: takes full `BrushSettings`.
- `ListBrushPresets`: returns list of preset names.
- `LoadBrushPreset`: takes preset name, returns full `BrushSettings` or status plus error.

No generic brush patch system for now. Full brush settings are small. Even large projects with plenty of keyframes and metadata are unlikely to make command payload size the urgent problem. Sending a full settings struct is easier to reason about, easier to test, and less likely to rot.

If evidence later shows a real payload problem, add targeted commands:

- `PatchBrushSettings` for a specific high-frequency brush case.
- `GetLayerSubset` for a specific large layer query.
- `PatchTimelineRange` for a specific timeline slice.

Do not build a universal patch engine in advance. That is the kind of overbuilt machinery that becomes nobody's responsibility and everybody's bug.

## Lane C: Input Fast Lane

Pointer input is not zpp and not the general command pipe.

Use raw versioned binary structs and dedicated functions:

```cpp
struct EnginePointerEventV1 {
    std::uint32_t size;
    std::uint16_t version;
    std::uint16_t phase;
    std::uint16_t kind;
    std::uint16_t coordinate_space;
    std::int64_t pointer_id;
    double timestamp_seconds;
    float x;
    float y;
    float pressure;
    float tilt_x;
    float tilt_y;
    std::uint32_t buttons;
    std::uint32_t modifiers;
};
```

Batch format can be a tiny header plus packed event records:

```text
InputBatchHeaderV1
  u32 magic
  u16 version
  u16 event_size
  u32 event_count
EnginePointerEventV1[event_count]
```

Rules:

- Down/up/cancel are reliable.
- Move events may be coalesced when backlog grows.
- Batches preserve stroke lifecycle ordering.
- Queue depth is bounded.
- Native validates `size`, `version`, and count before reading.
- No JSON, no maps, no string keys.

## Lane D: Presentation

Pixels are not command payloads.

Current baseline remains native-owned CPU presentation:

- Render FBO stays native.
- Dart receives only a texture id.
- Flutter displays `Texture`.
- Windows host owns back/presentation buffers.
- Current readback path can be optimized for fewer copies and flips.

Do not move to native child windows or GPU texture sharing until CPU path is measured and exhausted. That would buy clipping, focus, overlay, resize, and synchronization problems too early.

## Phase 0: Baseline And Terms

Already mostly implemented on this branch.

Keep:

- Coordinate-space names in `docs/cpp_flutter_bridge.md`.
- `resizeOutput` vocabulary.
- Bridge transport metrics.
- Tests for viewport-to-canvas mapping.

Remaining critical bug:

- Native must stop remapping when `coordinate_space == ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS`.

## Phase 1: Clean Existing Bridge

Goal: remove lies and hidden failure before changing payload format.

Tasks:

- Rename `EngineResponse::json_payload` to `payload`.
- Rename `engine_post_command(... json_command ...)` parameter to `payload`.
- Add `EngineStatus` and return it from resize/save/load paths.
- Add `engine_last_error` or explicit error buffers for useful native failure text.
- Make Dart save/load update `currentFilePath` only after native success.
- Add `size`/`version` to evolving C ABI structs, especially pointer events.
- Fix pointer coordinate contract in `Renderer::handlePointer`.
- Move command payload parsing out of `Renderer` only where that deletes responsibility from `Renderer`; no command-bus nonsense.

Validation:

```bash
flutter analyze
flutter test -r compact test/shared/engine test/features/viewport
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"
```

## Phase 2: Add Minimal Binary Infrastructure

Goal: replace MessagePack/JSON live bridge traffic with a tested project-owned byte contract.

Tasks:

- Add CMake include path for `EngineCore/vendor/serializer`.
- Add tiny C++ bridge serialization helpers around zpp for byte vectors/spans.
- Add Dart `BinaryReader` and `BinaryWriter`.
- Add golden byte tests for primitives, strings, lists, and one real struct.
- Add command enum to the C ABI.
- Add command byte pipe in `EngineService` and `engine_api.cpp`.
- Keep public Dart methods typed; any generic byte helper stays private.

Exit criteria:

- Dart and C++ agree on byte output for a sample `BrushSettings`.
- Invalid/truncated payloads fail loudly.
- Command enum dispatch is explicit and searchable.
- No generated files, no schema compiler, no protobuf runtime.

## Phase 3: Replace Brush MessagePack/JSON

Goal: delete live MessagePack/JSON bridge for brush operations.

Tasks:

- Define one bridge-safe native `BrushSettings` payload struct.
- Add zpp `serialize` in C++ with fixed field order.
- Add Dart `BrushSettings.readFrom` and `writeTo`.
- Replace `brushSettingsGet` with `GetBrushSettings` binary response.
- Replace live `brushSettingsSet` with `SetBrushSettings` full binary payload.
- Keep preset storage format separate; MessagePack can remain for brush preset files if still useful.
- Move brush command parsing out of `Renderer::handleCommand`.

Exit criteria:

- Brush settings round-trip through Dart/C++ binary tests.
- `Renderer` no longer parses MessagePack/JSON for brush commands.
- Dart `msgpack_codec` is no longer used by live bridge code.
- Full settings payload is the normal command path; no patch system exists unless a measured case needs it.

Tests:

- Dart binary conversion tests.
- Engine service tests for malformed binary response/failure.
- Native decode/apply tests without GL.
- One golden byte fixture shared by Dart and C++ where practical.

## Phase 4: Input Fast Lane

Goal: pointer traffic stops being MethodChannel map spam.

Tasks:

- Add `EnginePointerEventV1` and raw batch header to Dart and C ABI.
- Add Dart binary encoder tests for exact byte layout.
- Add native decoder tests for size/version/count validation.
- Add MethodChannel method for binary input batch or platform-specific direct call if available later.
- Add bounded native queue and move coalescing.
- Drop/coalesce only move events, never down/up/cancel.

Exit criteria:

- Brush lifecycle remains correct under fast pointer movement.
- Queue depth is bounded and logged.
- Map path is gone for pointer moves.

## Phase 5: CPU Presentation Optimization

Goal: optimize current CPU texture path before platform-specific GPU sharing.

Tasks:

- Keep host back buffer and presentation buffer model.
- Avoid per-frame row flip by rendering display-oriented output when possible.
- Resize buffers only on viewport resize.
- Keep previous presentation frame valid until resized frame is ready.

Exit criteria:

- Flutter still displays native texture.
- Readback/copy timings exist before and after.
- No routine per-frame allocation in presentation hot path.

## Phase 6: Delete Old Bridge Trash

Tasks:

- Remove `msgpack_codec` from Dart when no live bridge path imports it.
- Remove `nlohmann::json` from live bridge parsing code where binary commands replaced it.
- Keep JSON/MessagePack only for storage formats that still need them.
- Delete public generic command API if typed clients replaced it.
- Delete stale comments claiming MessagePack is the engine communication strategy.
- Rename files/classes that imply JSON when they carry binary.
- Delete any proto/protobuf leftovers if prior experiments left them behind.

Exit criteria:

- Semantic bridge is explicit binary command payloads.
- Input bridge is raw binary.
- Presentation stays native-owned.
- Slow commands are explicit.
- Renderer no longer owns transport serialization.

## Non-Negotiables

- No random widget calls platform channels.
- No `Map<String, dynamic>` as native command model.
- No protobuf for this bridge unless a future measured need beats the cost.
- No zpp polymorphic identity system.
- No full Dart clone of zpp.
- No raw C++ struct dumps with padding.
- No command payload without byte tests.
- No generic state patch machine.
- No binary payloads for pointer input through the normal command pipe.
- No binary payloads for pixels.
- No C++ JSON parsing for interactive state changes.
- No Dart ownership of viewport pixels.
- No generic command bus unless it deletes proven duplicated dispatch code.
- No silent native failures.
- No coordinate-space guessing.
- No generated-file hand edits.
