# AnimationAPP Effect Package System — V1 Agent Spec

## 1. Purpose

Implement a JSON-based GPU effect package system for AnimationAPP.

The system should let the app load effects from package directories, expose their parameters in the Flutter UI, compile their GLSL shaders, execute their declared GPU operations, and serialize effect instances in project files by logical effect ID.

The system is intended for power users. A user should be able to open an effects folder, copy an existing effect package, edit `effect.json` and shader files, restart or reload the app, and see the new effect appear.

## 2. Non-Goals for V1

Do not implement:

* parameter templates;
* JavaScript/Lua/Python scripting;
* packed `.zip`/`.tar` loading;
* public node-graph editor;
* full shader authoring UI;

V1 should load unpacked package directories only.

## 3. Package Layout

Each effect is one package directory.

Example:

```text
assets/effects/grunge/
  effect.json
  shaders/
    main.vert.glsl
    main.frag.glsl
  include/
    grunge_helpers.glsl
  assets/
    thumb.webp
    grunge_a.webp
    grunge_b.webp
```

### Runtime Meaning

* `effect.json` is the effect contract.
* `shaders/` contains GLSL shader files.
* `include/` contains package-local GLSL include files.
* `assets/` contains optional textures and thumbnails.

The engine should treat the package directory as a restricted virtual filesystem. Effect files must not be able to reference paths outside the package root.

## 4. Discovery Model

The engine should scan multiple effect roots.

Recommended roots:

```text
assets/effects/       bundled read-only effects shipped with the app
assets/effects/user    user-added or user-overridden effects
```

Discovery order:

```text
1. Load bundled effects.
2. Load user effects.
3. If a user effect has the same ID as a bundled effect and validates successfully, the user effect shadows the bundled effect.
4. If a user effect fails validation, skip it and keep the bundled effect active.
5. Report invalid packages in diagnostics.
```

Bundled effects should not be modified in-place by normal app workflows. Users can copy bundled effects into the user effect root and edit the copy.

## 5. Effect Application Model

An effect is an image processor placed in a layer’s effect stack.

Effects must work in two major contexts:

### 5.1 Regular Layer Context

For a normal renderable layer:

```text
input     current image entering this effect
output    image produced by this effect and passed to the next effect
backdrop  already-composited image below this layer
mask      current layer/effect mask texture, if available
previous  previous frame output of the same effect instance, if available
```

### 5.2 Adjustment Layer Context

For an adjustment layer:

```text
input     captured composition below the adjustment layer
output    processed image that replaces/updates that captured composition
backdrop  same captured backdrop unless the renderer later exposes stricter semantics
mask      adjustment layer mask, if available
previous  previous frame output of the same effect instance, if available
```

V1 does not need a separate `appliesTo` schema field. The renderer should define which layer types can host effects. The package format should assume effects are generic image processors unless the engine later needs restrictions.

## 6. Color Contract

All shader-visible color image data must use:

```text
linear RGBA, straight alpha
```

This affects:

* `input`
* `output`
* `backdrop`
* `previous`
* scratch buffers
* package textures declared as `colorSpace: "linear"`

Shader helpers should assume straight alpha unless explicitly documented otherwise.

If an asset is declared as `colorSpace: "srgb"`, the asset loader should convert/sample it so shader-visible values obey the linear color contract.

## 7. Top-Level `effect.json`

Example:

```json
{
  "schemaVersion": 1,
  "id": "app.effects.grunge",
  "version": "1.0.0",

  "name": "Grunge",
  "description": "Procedural grunge texture overlay.",
  "category": "procedural",
  "tags": ["texture", "lighting", "raster"],
  "thumbnail": "assets/thumb.webp",

  "shaderApi": "glsl-effect-v1",

  "boundsExpansionPx": 32,
  "timeDependent": false,

  "parameterGroups": [],
  "assets": [],
  "scratch": [],
  "programs": {},
  "implementation": {
    "operations": []
  }
}
```

## 8. Top-Level Field Semantics

### `schemaVersion`

Required integer.

Defines the JSON schema version. V1 must use:

```json
"schemaVersion": 1
```

The loader must reject unsupported schema versions.

Purpose:

* enables future schema migrations;
* prevents silently misreading newer package formats.

### `id`

Required string.

Globally stable logical effect ID.

Example:

```json
"id": "app.effects.grunge"
```

Use reverse-domain-like naming or another stable namespaced format.

Purpose:

* project files reference effects by this ID;
* user effects can shadow bundled effects by matching this ID;
* effect stacks remain stable when files move.

Validation:

* must be non-empty;
* should contain only safe identifier characters;
* recommended pattern: lowercase letters, digits, dot, dash, underscore;
* must be unique after discovery/shadowing.

### `version`

Required string.

Semantic version for the effect package.

Example:

```json
"version": "1.0.0"
```

Purpose:

* helps detect changed effect definitions;
* helps diagnostics when a project was authored with a different effect version;
* may later drive migrations.

V1 does not need automatic migration logic. It should preserve unknown project parameter data.

### `name`

Required string.

User-facing display name.

Example:

```json
"name": "Grunge"
```

Purpose:

* shown in effect browser;
* shown in layer effect stack;
* shown in diagnostics.

### `description`

Optional string.

Short user-facing description.

Purpose:

* useful in effect browser/tooltips;
* not needed for execution.

### `category`

Optional string.

Effect browser category.

Examples:

```text
blur
color
distortion
stylize
procedural
composite
utility
```

Purpose:

* groups effects in the UI;
* has no rendering effect.

### `tags`

Optional string array.

Search/filter tags.

Example:

```json
"tags": ["texture", "lighting", "raster"]
```

Purpose:

* effect browser search;
* not used by renderer.

### `thumbnail`

Optional package-relative file path.

Example:

```json
"thumbnail": "assets/thumb.webp"
```

Purpose:

* preview image in effect browser.

Validation:

* must stay inside package root;
* missing thumbnail should not reject the whole package unless strict mode is enabled;
* diagnostics should warn.

### `shaderApi`

Required string.

Example:

```json
"shaderApi": "glsl-effect-v1"
```

Purpose:

* declares which shader ABI the effect expects;
* lets the engine reject incompatible effects;
* keeps future shader ABI changes possible without guessing.

V1 must support:

```text
glsl-effect-v1
```

### `boundsExpansionPx`

Optional non-negative number. Default:

```json
"boundsExpansionPx": 0
```

This is a renderer hint.

It describes the maximum number of pixels this effect may visibly expand beyond the original input bounds.

Useful for:

* blur;
* glow;
* drop shadow;
* outer stroke;
* bloom;
* displacement;
* smear/trail effects.

Example:

```json
"boundsExpansionPx": 32
```

Meaning:

```text
The renderer should inflate this effect's output bounds by up to 32 pixels.
```

Renderer uses:

* avoid clipping glow/blur outside layer bounds;
* inflate dirty rectangles;
* allocate sufficiently large offscreen targets;
* request neighboring pixels for tiled rendering;
* invalidate surrounding cache regions when input changes.

Important behavior:

```text
Too low  -> visual clipping, tile seams, dirty-region artifacts.
Too high -> correct image but worse performance/memory use.
```

The engine must not crash because this value is wrong. It should clamp absurd values to a sane implementation-defined maximum or reject with a clear validation error.

Recommended validation:

```text
0 <= boundsExpansionPx <= engineMaxBoundsExpansionPx
```

### `timeDependent`

Optional boolean. Default:

```json
"timeDependent": false
```

This is a declared runtime dependency, not merely a vague hint.

It means the effect can change over time even if:

* input image is unchanged;
* parameter values are unchanged;
* mask/backdrop are unchanged.

Useful for:

* animated noise;
* flicker;
* procedural grain;
* moving scanlines;
* time-driven turbulence;
* timeline-time shader effects.

Renderer behavior:

If `timeDependent` is `false`:

* do not expose time uniforms to shaders;
* effect output can be cached when inputs and parameters are unchanged;
* static dirty-flag logic can skip re-rendering.

If `timeDependent` is `true`:

* expose time/frame uniforms to shaders;
* include frame/time in cache invalidation;
* consider the effect dirty as timeline time changes.

Important distinction:

```text
Keyframed parameters do not require timeDependent: true.
```

A static effect with animated/keyframed `strength` still has `timeDependent: false`. The animation system already knows the parameter value changes over time.

`timeDependent: true` is only for effects that internally use time/frame uniforms.

Validation recommendation:

* if shader references time uniforms but `timeDependent` is false, shader compilation should fail with a clear diagnostic;
* if `timeDependent` is true but shader does not use time, allow it but optionally warn.

## 9. Parameters and UI Groups

Parameters are declared inside `parameterGroups`.

Groups are mainly for the inspector UI. They do not automatically namespace parameter IDs.

Example:

```json
"parameterGroups": [
  {
    "label": "Main",
    "parameters": [
      {
        "id": "strength",
        "type": "float",
        "label": "Strength",
        "default": 0.35,
        "min": 0.0,
        "max": 2.0,
        "step": 0.01
      }
    ]
  },
  {
    "id": "texture1",
    "label": "Texture 1",
    "parameters": [
      {
        "id": "t1.active",
        "type": "bool",
        "label": "Enabled",
        "default": true
      }
    ]
  }
]
```

### `parameterGroups[].id`

Optional string.

Purpose:

* stable UI state key if the UI wants to remember collapsed/expanded groups;
* clearer diagnostics;
* future group-specific UI behavior.

If omitted, the UI may derive an internal unstable key from the group index. The project serializer must not rely on derived group IDs.

### `parameterGroups[].label`

Required string.

User-facing group title.

### `parameterGroups[].parameters`

Required array.

Contains parameter definitions shown under this group.

A group may be empty during development, but production validation may warn.

## 10. Parameter Field Semantics

Common parameter shape:

```json
{
  "id": "strength",
  "type": "float",
  "label": "Strength",
  "default": 0.35,
  "min": 0.0,
  "max": 2.0,
  "step": 0.01,
  "animatable": true,
  "uniform": "u_strength",
  "enabledWhen": {
    "param": "someToggle",
    "eq": true
  }
}
```

### `id`

Required string.

Stable parameter ID.

Purpose:

* project files store values by this ID;
* keyframes target this ID;
* shader uniforms are generated from this ID by default;
* conditions reference this ID.

IDs are global within the effect. Group nesting does not namespace them.

Recommended convention:

```text
strength
radius
t1.active
t1.scale
shadow.opacity
```

Validation:

* must be unique across all groups;
* must not be empty;
* must generate a valid uniform name or provide explicit `uniform`.

### `type`

Required string.

Supported V1 types:

```text
float
int
bool
enum
color
vec2
angle
percent
```

Each type defines:

* expected JSON value shape;
* default UI control;
* shader uniform type;
* keyframe interpolation behavior.

### `label`

Required string.

User-facing parameter name.

### `default`

Required.

Default value used when:

* adding the effect to a layer;
* project instance lacks this parameter;
* resetting parameter to default.

Validation depends on type.

### `min`, `max`, `step`

Optional, mostly for numeric types.

Used by UI controls and validation.

For `float`, `int`, `angle`, and `percent`:

* `min` and `max` define preferred UI range;
* renderer should not assume shader safety from these alone;
* UI should clamp or warn depending on editing mode;
* package loader should reject defaults outside hard min/max.

### `choices`

Required for `enum`.

Example:

```json
{
  "id": "blendMode",
  "type": "enum",
  "label": "Blend Mode",
  "default": "multiply",
  "choices": [
    { "label": "Normal", "value": "normal" },
    { "label": "Multiply", "value": "multiply" },
    { "label": "Screen", "value": "screen" }
  ],
  "animatable": false
}
```

Purpose:

* inspector dropdown/radio UI;
* maps stable stored values to display labels.

Validation:

* `default` must match one choice value;
* choice values must be unique.

### `animatable`

Optional boolean. Default:

```json
"animatable": true
```

Purpose:

* tells the UI/keyframe system whether this parameter can be keyframed;
* non-animatable parameters can still be edited statically.

Use `false` for:

* enum modes that would require shader recompilation;
* debug toggles;
* asset selection fields if added later;
* parameters where interpolation is undefined.

### `uniform`

Optional string.

If omitted, the engine generates a uniform name from the parameter ID.

Examples:

```text
strength     -> u_strength
t1.scale     -> u_t1_scale
shadow.color -> u_shadow_color
```

Purpose:

* avoids writing redundant uniform names;
* still allows manual override when needed.

Validation:

* generated and explicit uniform names must be unique;
* uniform names must be valid GLSL identifiers;
* collisions must reject the package.

### `enabledWhen`

Optional structured UI condition.

A disabled parameter remains part of the effect instance and keeps its value. It is only disabled/hidden in UI depending on how the inspector chooses to display it.

Do not use script strings.

## 11. Parameter Type Mapping

Recommended V1 mapping:

```text
float   JSON number             GLSL float
int     JSON integer            GLSL int
bool    JSON boolean            GLSL bool
enum    JSON string             GLSL int or generated constants
color   [r,g,b,a] linear RGBA   GLSL vec4
vec2    [x,y]                   GLSL vec2
angle   JSON number degrees     GLSL float degrees or radians by ABI rule
percent JSON number 0..1        GLSL float
```

Pick one angle ABI and document it. Recommended:

```text
JSON angle values are degrees.
Shader uniform values are radians.
```

Reason:

* degrees are more readable in JSON/UI;
* radians are more useful in GLSL math.

If implemented this way, parameter upload converts degrees to radians.

## 12. Conditional UI

Simple condition:

```json
"enabledWhen": {
  "param": "t1.active",
  "eq": true
}
```

Compound condition:

```json
"enabledWhen": {
  "all": [
    { "param": "t1.active", "eq": true },
    { "param": "t1.region", "in": ["edge", "glow"] }
  ]
}
```

Supported operators:

```text
eq
neq
in
notIn
gt
gte
lt
lte
all
any
```

Purpose:

* disable irrelevant controls;
* avoid shader authors needing UI scripting;
* support Alight-style dependent sections without XML-style coupling.

Validation:

* referenced parameter IDs must exist;
* operator must be compatible with referenced parameter type;
* malformed conditions reject the package or at least disable the condition with diagnostics.

## 13. Assets

Assets are package files exposed to the effect implementation.

Example:

```json
"assets": [
  {
    "id": "grungeA",
    "type": "texture2d",
    "file": "assets/grunge_a.webp",
    "colorSpace": "linear",
    "wrap": "repeat",
    "filter": "linear",
    "mipmaps": true
  }
]
```

### `assets[].id`

Required string.

Used by implementation operations as:

```text
asset.grungeA
```

Validation:

* unique within `assets`;
* valid reference identifier.

### `assets[].type`

Required string.

V1 supports:

```text
texture2d
```

### `assets[].file`

Required package-relative path.

Validation:

* no absolute paths;
* no `../`;
* must stay inside package root;
* file must exist.

### `assets[].colorSpace`

Optional. Default:

```json
"colorSpace": "linear"
```

Supported V1 values:

```text
linear
srgb
data
```

Meaning:

* `linear`: texture already represents linear color data;
* `srgb`: loader/sampler should convert to linear for shader-visible values;
* `data`: raw numeric texture data, do not color-convert.

### `assets[].wrap`

Optional. Default:

```json
"wrap": "clamp"
```

Supported V1 values:

```text
clamp
repeat
mirror
```

### `assets[].filter`

Optional. Default:

```json
"filter": "linear"
```

Supported V1 values:

```text
nearest
linear
```

### `assets[].mipmaps`

Optional boolean. Default:

```json
"mipmaps": false
```

Purpose:

* enables smoother minification for repeated/noise/grunge textures;
* costs memory and load time.

## 14. Scratch Buffers

Scratch buffers are temporary internal render targets used by the effect implementation.

They exist because many effects cannot be implemented as one shader sample:

* blur needs intermediate buffers;
* glow may threshold, blur, then composite;
* displacement may pre-process a map;
* temporal effects may need controlled intermediate outputs.

Example:

```json
"scratch": [
  {
    "id": "blur",
    "format": "rgba16f",
    "scale": 1.0,
    "clear": "transparent"
  }
]
```

### `scratch[].id`

Required string.

Referenced as:

```text
scratch.blur
```

### `scratch[].format`

Optional. Default:

```json
"format": "rgba16f"
```

Supported V1 formats should match existing engine render target formats.

Recommended V1 set:

```text
rgba8
rgba16f
r8
r16f
```

### `scratch[].scale`

Optional number. Default:

```json
"scale": 1.0
```

Relative to the effect input size.

Examples:

```text
1.0   full resolution
0.5   half resolution
0.25  quarter resolution
```

Purpose:

* cheaper blur/glow buffers;
* lower memory for wide effects.

Validation:

* must be > 0;
* engine may clamp to supported range.

### `scratch[].clear`

Optional. Default:

```json
"clear": "transparent"
```

Supported V1 values:

```text
transparent
black
white
none
```

`none` means the operation writing to it must fully overwrite it.

## 15. Shader Programs

Programs declare shader files separately from execution.

Example:

```json
"programs": {
  "main": {
    "vertex": "shaders/main.vert.glsl",
    "fragment": "shaders/main.frag.glsl"
  }
}
```

If `vertex` is omitted, use the engine default fullscreen vertex shader:

```json
"programs": {
  "main": {
    "fragment": "shaders/main.frag.glsl"
  }
}
```

Purpose:

* lets multiple operations reuse the same program;
* keeps shader file declarations separate from operation logic;
* supports V1 custom vertex shaders without forcing every effect to provide one.

Validation:

* program IDs must be unique object keys;
* fragment shader is required;
* vertex shader is optional;
* shader paths must stay inside package root;
* shader files must not contain `#version`.

## 16. Implementation Operations

The public mental model is “effect applied to a layer,” not “render passes.”

However, internally, effects need an ordered evaluation recipe. V1 calls this:

```json
"implementation": {
  "operations": []
}
```

These operations are implementation details of the effect package. The UI does not need to expose them as passes.

Each operation:

* has a stable operation ID;
* has an operation kind via `op`;
* samples named images;
* writes exactly one output image;
* may use settings bound to constants or parameters.

## 17. Standard Image References

Operations can reference these built-in images:

```text
input       current image entering the effect
output      final output of the effect
backdrop    composition below current layer/adjustment capture
mask        current mask texture, if available
previous    previous frame output of same effect instance, if available
```

Operations can also reference package resources:

```text
asset.ID     texture declared in assets[]
scratch.ID   scratch buffer declared in scratch[]
```

Examples:

```text
asset.grungeA
scratch.blur
```

## 18. Shader Operation

Example:

```json
{
  "id": "main",
  "op": "shader",
  "program": "main",
  "samples": {
    "source": "input",
    "grungeA": "asset.grungeA",
    "mask": "mask"
  },
  "output": "output"
}
```

### `id`

Required string.

Purpose:

* diagnostics;
* operation ordering;
* debugging;
* possible future profiling.

### `op`

Required string.

For shader operations:

```json
"op": "shader"
```

### `program`

Required for shader operations.

References a key in `programs`.

### `samples`

Optional object.

Maps shader sampler names to image references.

Example:

```json
"samples": {
  "source": "input",
  "blurred": "scratch.blur",
  "grungeA": "asset.grungeA"
}
```

This generates sampler uniforms:

```text
source  -> u_source
blurred -> u_blurred
grungeA -> u_grungeA
```

Validation:

* sample keys must generate valid unique sampler uniform names;
* sample image references must exist;
* missing optional runtime images should be replaced with safe fallback textures.

Recommended fallbacks:

```text
mask missing      -> white mask
backdrop missing  -> transparent black
previous missing  -> transparent black
```

### `output`

Required image reference.

For final operation, this is usually:

```json
"output": "output"
```

For intermediate operations:

```json
"output": "scratch.blur"
```

Validation:

* shader operations may write to `output` or `scratch.ID`;
* operations must not write to `input`, `backdrop`, `mask`, `previous`, or `asset.ID`.

## 19. Operation Settings

Shader operations may declare per-operation settings. Settings are uploaded as
uniforms for that operation's program using the `u_setting_<settingId>` naming
rule. This namespace is intentionally separate from package parameter uniforms
(`u_<parameterId>`) and sample uniforms (`u_<sampleKey>`).

Example:

```json
{
  "id": "blurInput",
  "op": "shader",
  "program": "blur",
  "samples": {
    "source": "input"
  },
  "settings": {
    "direction": [1.0, 0.0],
    "radius": "$strength",
    "repeatEdgePixels": true
  },
  "output": "scratch.blur"
}
```

Purpose:

* keep operation-local constants out of package-level parameter groups;
* let one shader program be reused by multiple operations with different
  constants;
* keep the executor generic instead of adding engine-specific operation
  branches for normal fullscreen shader work.

`settings` is optional.

Values can be literals:

```json
"settings": {
  "radius": 12.0,
  "direction": [0.0, 1.0]
}
```

or parameter references:

```json
"settings": {
  "radius": "$strength"
}
```

Parameter reference syntax:

```text
$parameterId
```

Validation:

* referenced parameter must exist;
* shader setting values must be uniform-compatible values: bool, int, float,
  vec2, color, or parameter reference;
* the generated setting uniform name must be a valid GLSL identifier.

## 20. Operation Ordering

Operations execute in array order.

Example:

```json
"implementation": {
  "operations": [
    {
      "id": "blurInput",
      "op": "shader",
      "program": "blur",
      "samples": {
        "source": "input"
      },
      "settings": {
        "direction": [1.0, 0.0],
        "radius": "$strength",
        "repeatEdgePixels": true
      },
      "output": "scratch.blur"
    },
    {
      "id": "main",
      "op": "shader",
      "program": "main",
      "samples": {
        "source": "input",
        "blurred": "scratch.blur"
      },
      "output": "output"
    }
  ]
}
```

V1 does not need a graph scheduler.

Rules:

* an operation can read `input`, `backdrop`, `mask`, `previous`, `asset.ID`, and scratch buffers written by earlier operations;
* reading a scratch buffer before any operation writes it is invalid unless its `clear` mode makes that intended;
* the final evaluated result must write to `output`;
* multiple writes to the same scratch buffer are allowed in order;
* multiple writes to `output` are allowed only if the last write is the intended final result, but diagnostics should warn.

## 21. Shader ABI

Shader source files must not include `#version`.

The engine injects the shader prelude based on:

* graphics backend;
* shader API version;
* operation sample bindings;
* parameter uniforms;
* time dependency;
* output declaration;
* common helper declarations.

Fragment shader shape:

```glsl
#include <app/common.glsl>
#include <app/blend_modes.glsl>
#include "include/grunge_helpers.glsl"

void app_main() {
    vec4 src = texture(u_source, app_uv);
    app_outColor = src;
}
```

Required fragment entry point:

```glsl
void app_main()
```

Required output variable:

```glsl
app_outColor
```

The engine-generated wrapper calls `app_main()` from real GLSL `main()`.

## 22. Built-In Shader Includes

V1 should provide a small engine include library.

Recommended:

```text
<app/common.glsl>
<app/color.glsl>
<app/blend_modes.glsl>
<app/noise.glsl>
<app/sampling.glsl>
<app/alpha.glsl>
<app/masks.glsl>
<app/geometry.glsl>
<app/blur_pass.glsl>
```

Purpose:

* make power-user effects easier to write;
* avoid copy-pasted blend/noise/sampling code;
* stabilize common math/color behavior.

`<app/blur_pass.glsl>` is a reusable fullscreen separable-blur pass body. A
package still declares normal `shader` operations, samples, scratch buffers, and
settings; the include only shares GLSL implementation code.

Engine includes use angle brackets:

```glsl
#include <app/blend_modes.glsl>
```

Package-local includes use quotes:

```glsl
#include "include/grunge_helpers.glsl"
```

Include validation:

```text
No absolute paths
No ../
No package escape
Detect include cycles
Limit include depth
Missing include rejects package
```

## 23. Time Uniforms

Only inject time uniforms when:

```json
"timeDependent": true
```

Recommended ABI names:

```text
app_timeSeconds
app_frameIndex
app_frameRate
```

Behavior:

* `app_timeSeconds`: composition/timeline time in seconds at the current evaluated frame;
* `app_frameIndex`: integer frame index in the active composition timeline;
* `app_frameRate`: active composition frame rate.

If `timeDependent` is false and shader source references time uniforms, fail compilation with a clear diagnostic.

Reason:

* prevents silent cache bugs;
* forces shader authors to declare temporal behavior;
* lets renderer cache static effects safely.

## 24. Previous Frame Semantics

If an operation samples:

```text
previous
```

the engine provides the previous rendered output of the same effect instance when available.

Fallback:

```text
first frame -> transparent black
seek/discontinuity -> transparent black
cache invalidation -> transparent black unless history is still valid
missing history -> transparent black
```

This should not crash. It may change the visual result for temporal effects, but that is expected.

The renderer can infer temporal/stateful behavior from use of `previous`. A separate top-level `usesPreviousFrame` field is not needed in V1.

## 25. Project Serialization

Project files must store logical effect instances, not embedded package files.

Example:

```json
{
  "effectId": "app.effects.grunge",
  "effectVersion": "1.0.0",
  "lastKnownPackageHash": "sha256...",
  "parameters": {
    "strength": 0.35,
    "t1.active": true,
    "t1.scale": 1.0
  }
}
```

### `effectId`

Required.

Matches package `id`.

### `effectVersion`

Stored for diagnostics and future migration.

### `lastKnownPackageHash`

Stored for diagnostics and cache invalidation.

### `parameters`

Map of parameter ID to serialized value.

Rules:

* preserve unknown parameter values;
* do not delete values just because the currently installed effect does not declare them;
* if the effect is missing, keep the raw instance data.

## 26. Missing or Changed Effects

If a project references an effect ID that is not installed:

```text
Preserve the effect instance.
Preserve raw parameter values.
Show unresolved effect in UI.
Skip rendering that effect or render pass-through input.
Do not delete or rewrite unknown data.
```

Recommended unresolved render behavior:

```text
output = input
```

If installed version differs from project version:

```text
Load if schema is compatible.
Apply known parameter values.
Use defaults for newly added parameters.
Preserve unknown stored values.
Show warning in diagnostics if package hash/version changed.
```

## 27. Caching and Invalidation

The effect system should provide enough metadata for renderer cache decisions.

Cache key should consider:

```text
effect ID
effect version
package hash
shader API
shader source hash
included file hashes
asset file hashes
parameter values at evaluated time
input texture/cache identity
mask/backdrop identities when sampled
previous-frame dependency when sampled
time/frame when timeDependent is true
GPU/backend shader variant
```

`boundsExpansionPx` affects:

```text
dirty rect inflation
tile sampling margins
offscreen target bounds
cache invalidation region
```

`timeDependent` affects:

```text
whether frame/time invalidates cached output
whether time uniforms are injected
whether unchanged params/input can skip rendering
```

## 28. Validation Requirements

The loader must validate packages before exposing them to users.

Validate:

```text
schemaVersion is supported
id format is valid
version is valid
required fields exist
shaderApi is supported
package paths do not escape package root
thumbnail path is safe
shader files exist
asset files exist
parameter IDs are globally unique
parameter defaults match parameter types
enum choices are valid
condition references point to existing parameters
condition operators match parameter types
generated uniform names do not collide
asset IDs are unique
scratch IDs are unique
program IDs are unique
operation IDs are unique
operation references exist
operation output target is writable
final operation writes output
include paths are safe
include cycles are rejected
shader files compile after prelude injection
```

Reject:

```text
absolute paths
../ path traversal
missing required fields
missing shader files
missing required assets
unsupported shaderApi
duplicate parameter IDs
duplicate operation IDs
duplicate asset IDs
duplicate scratch IDs
duplicate generated uniforms
unknown operation refs
unknown program refs
unknown scratch refs
unknown asset refs
invalid sampler names
include cycles
shader compile failure
```

Warnings, not hard failures:

```text
missing thumbnail
timeDependent true but shader appears not to use time
boundsExpansionPx very large but still within engine clamp
parameter group without id
empty parameter group
effect version differs from project version
```

## 29. Diagnostics

Diagnostics should be visible enough for power users.

For invalid packages, report:

```text
package path
effect id if readable
error category
specific field/path
human-readable message
```

Example:

```text
assets/effects/grunge/effect.json
Invalid operation "main": samples.grungeA references missing asset.grungeA
```

For shader errors, report:

```text
effect id
program id
shader file path
line number after include/prelude mapping if possible
compiler message
```

Do not fail the entire app because one user effect is broken.

## 30. Runtime Data Structures

Agents should naturally split the implementation into data structures similar to:

```text
EffectPackage
EffectManifest
EffectParameterGroup
EffectParameter
EffectAsset
EffectScratchBuffer
EffectProgram
EffectOperation
EffectDiagnostic
CompiledEffectProgram
LoadedEffectInstance
```

The manifest parser should stay separate from GPU execution.

The GPU executor should consume a validated/resolved representation, not raw JSON.

## 31. Minimal Valid Effect Example

```json
{
  "schemaVersion": 1,
  "id": "app.effects.invert",
  "version": "1.0.0",
  "name": "Invert",
  "shaderApi": "glsl-effect-v1",

  "parameterGroups": [
    {
      "label": "Main",
      "parameters": [
        {
          "id": "amount",
          "type": "percent",
          "label": "Amount",
          "default": 1.0,
          "min": 0.0,
          "max": 1.0,
          "step": 0.01
        }
      ]
    }
  ],

  "programs": {
    "main": {
      "fragment": "shaders/main.frag.glsl"
    }
  },

  "implementation": {
    "operations": [
      {
        "id": "main",
        "op": "shader",
        "program": "main",
        "samples": {
          "source": "input"
        },
        "output": "output"
      }
    ]
  }
}
```

Example fragment shader:

```glsl
#include <app/common.glsl>

void app_main() {
    vec4 src = texture(u_source, app_uv);
    vec3 inverted = vec3(1.0) - src.rgb;
    vec3 mixedRgb = mix(src.rgb, inverted, u_amount);
    app_outColor = vec4(mixedRgb, src.a);
}
```

Because the color contract is straight alpha, full invert should invert relative to `1.0` and preserve `src.a`. Effects should still avoid depending on hidden RGB in fully transparent pixels.

## 32. Example Multi-Operation Effect

```json
{
  "schemaVersion": 1,
  "id": "app.effects.soft_glow",
  "version": "1.0.0",
  "name": "Soft Glow",
  "shaderApi": "glsl-effect-v1",

  "boundsExpansionPx": 64,

  "parameterGroups": [
    {
      "label": "Glow",
      "parameters": [
        {
          "id": "radius",
          "type": "float",
          "label": "Radius",
          "default": 24.0,
          "min": 0.0,
          "max": 64.0,
          "step": 0.5
        },
        {
          "id": "intensity",
          "type": "float",
          "label": "Intensity",
          "default": 0.75,
          "min": 0.0,
          "max": 4.0,
          "step": 0.01
        }
      ]
    }
  ],

  "scratch": [
    {
      "id": "blurX",
      "format": "rgba16f",
      "scale": 0.5,
      "clear": "transparent"
    },
    {
      "id": "blur",
      "format": "rgba16f",
      "scale": 0.5,
      "clear": "transparent"
    }
  ],

  "programs": {
    "blur": {
      "fragment": "shaders/blur.frag.glsl"
    },
    "composite": {
      "fragment": "shaders/composite.frag.glsl"
    }
  },

  "implementation": {
    "operations": [
      {
        "id": "blurX",
        "op": "shader",
        "program": "blur",
        "samples": {
          "source": "input",
          "original": "input"
        },
        "settings": {
          "direction": [1.0, 0.0],
          "radius": "$radius",
          "repeatEdgePixels": true,
          "blendOpacity": 1.0,
          "applyBlend": false
        },
        "output": "scratch.blurX"
      },
      {
        "id": "blurY",
        "op": "shader",
        "program": "blur",
        "samples": {
          "source": "scratch.blurX",
          "original": "input"
        },
        "settings": {
          "direction": [0.0, 1.0],
          "radius": "$radius",
          "repeatEdgePixels": true,
          "blendOpacity": 1.0,
          "applyBlend": false
        },
        "output": "scratch.blur"
      },
      {
        "id": "composite",
        "op": "shader",
        "program": "composite",
        "samples": {
          "source": "input",
          "glow": "scratch.blur"
        },
        "output": "output"
      }
    ]
  }
}
```

This example demonstrates why the system needs `implementation.operations`: the user-facing effect is still one AE-like “Soft Glow” effect, but internally it needs more than one GPU step.
