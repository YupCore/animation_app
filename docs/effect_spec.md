# AnimationAPP Effect Package System — Refined V1 Schema

## Goal

Implement a power-user editable JSON-based effect system.

Each effect is one package directory:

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

## Effect Application Model

An effect is an image processor placed in a layer’s effect stack.

For a regular content layer:

* `input` means the current layer image entering this effect.
* `output` becomes the image passed to the next effect or to layer compositing.
* `backdrop` means the already-composited image below the current layer.
* `mask` means the current layer/effect mask texture, if available.
* `previous` means the previous frame output of this same effect instance, if available.

For an adjustment layer:

* `input` means the captured composition below the adjustment layer.
* `output` replaces that captured composition for subsequent compositing.
* `backdrop` may be the same captured image unless the renderer later exposes a stricter distinction.

All shader-visible color data uses:

```text
linear RGBA, premultiplied alpha
```

## Top-Level Schema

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
  
  "boundsExpansionPx": 32,
  "usesTime": false,

  "parameterGroups": [],
  "assets": [],
  "scratch": [],
  "programs": {},
  "implementation": {
    "operations": []
  }
}
```

## Required Top-Level Fields

Required:

```text
schemaVersion
id
version
name
requires.shaderApi
parameterGroups
programs
implementation.operations
```

Optional:

```text
description
category
tags
thumbnail
boundsExpansionPx
usesTime
assets
scratch
```

Defaults:

```text
boundsExpansionPx: 0
usesTime: false
assets: []
scratch: []
```

## Parameters

Parameters are grouped directly in JSON. Groups are UI groups only; they do not automatically namespace parameter IDs.

```json
"parameterGroups": [
  {
    "id": "main",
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
      },
      {
        "id": "t1.region",
        "type": "enum",
        "label": "Region",
        "default": "edge",
        "choices": [
          { "label": "Edge", "value": "edge" },
          { "label": "Center", "value": "center" },
          { "label": "Fill", "value": "fill" },
          { "label": "Glow", "value": "glow" }
        ],
        "enabledWhen": {
          "param": "t1.active",
          "eq": true
        }
      },
      {
        "id": "t1.scale",
        "type": "float",
        "label": "Scale",
        "default": 1.0,
        "min": 0.01,
        "max": 50.0,
        "step": 0.01,
        "enabledWhen": {
          "param": "t1.active",
          "eq": true
        }
      }
    ]
  }
]
```

Supported V1 parameter types:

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

Default parameter behavior:

```text
animatable: true
```

Only write this when needed:

```json
"animatable": false
```

Default GLSL uniform name is generated from the parameter ID:

```text
strength  -> u_strength
t1.scale  -> u_t1_scale
t1.active -> u_t1_active
```

Reject generated uniform name collisions. Allow optional explicit override:

```json
"uniform": "u_customName"
```

## Conditional UI

Use structured conditions only. No expression strings.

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

## Assets

Package asset declarations.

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

V1 only needs `texture2d`.

Default texture asset behavior:

```text
colorSpace: linear
wrap: clamp
filter: linear
mipmaps: false
```

## Scratch Buffers

Scratch buffers are temporary internal images used by the effect implementation.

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

References use:

```text
scratch.blur
```

Default scratch behavior:

```text
format: rgba16f
scale: 1.0
clear: transparent
```

## Shader Programs

Shader files are declared separately from execution.

```json
"programs": {
  "main": {
    "vertex": "shaders/main.vert.glsl",
    "fragment": "shaders/main.frag.glsl"
  }
}
```

If `vertex` is omitted, the engine uses the default fullscreen vertex shader.

```json
"programs": {
  "main": {
    "fragment": "shaders/main.frag.glsl"
  }
}
```

Custom vertex shaders are supported in V1.

## Implementation Operations

Do not expose “render passes” in the public model.

Use `implementation.operations` as an internal ordered recipe for evaluating the effect.

Each operation reads named images, writes one image, and may use either a shader program or a built-in engine operation.

Standard image references:

```text
input        current image entering the effect
output       final effect output
backdrop     composition below current layer/adjustment layer
mask         current mask texture, if available
previous     previous frame output of same effect instance, if available
asset.ID     package asset
scratch.ID   scratch buffer
```

Simple shader operation:

```json
"implementation": {
  "operations": [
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
  ]
}
```

This exposes sampler uniforms:

```text
source  -> u_source
grungeA -> u_grungeA
mask    -> u_mask
```

Built-in operation:

```json
{
  "id": "blurInput",
  "op": "builtin.gaussianBlur",
  "samples": {
    "source": "input"
  },
  "settings": {
    "radius": "$strength"
  },
  "output": "scratch.blur"
}
```

Full multi-operation example:

```json
"implementation": {
  "operations": [
    {
      "id": "blurInput",
      "op": "builtin.gaussianBlur",
      "samples": {
        "source": "input"
      },
      "settings": {
        "radius": "$strength"
      },
      "output": "scratch.blur"
    },
    {
      "id": "main",
      "op": "shader",
      "program": "main",
      "samples": {
        "source": "input",
        "blurred": "scratch.blur",
        "backdrop": "backdrop",
        "previous": "previous",
        "grungeA": "asset.grungeA"
      },
      "output": "output"
    }
  ]
}
```

## Shader ABI

Shader files must not contain `#version`.

The engine injects:

```text
GLSL version
precision declarations where needed
common uniforms
parameter uniforms
sampler uniforms from operation.samples
output declaration
common helper declarations
```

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

Built-in includes:

```text
<app/common.glsl>
<app/color.glsl>
<app/blend_modes.glsl>
<app/noise.glsl>
<app/sampling.glsl>
<app/premultiplied_alpha.glsl>
<app/masks.glsl>
<app/geometry.glsl>
```

Package includes:

```glsl
#include "include/grunge_helpers.glsl"
```

Include restrictions:

```text
No absolute paths
No ../
No package escape
Detect include cycles
Limit include depth
```

## Previous Frame Semantics

If an operation samples:

```text
previous
```

the engine provides the previous rendered output of the same effect instance when available.

On first frame, seek, cache invalidation, or timeline discontinuity:

```text
previous = transparent black
```

This keeps V1 deterministic enough to implement without a full temporal simulation system.

## Project Serialization

Projects store logical references, not embedded effect packages.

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

If missing:

```text
Preserve the effect instance
Preserve raw parameter values
Show unresolved effect in UI
Do not delete or rewrite unknown data
```

## Discovery

Effect roots:

```text
assets/effects/       bundled read-only effects
user_data/effects/    user-added or user-overridden effects
```

Discovery order:

```text
1. Load bundled effects
2. Load user effects
3. User effect shadows bundled effect only when id matches and validation succeeds
4. Invalid packages are skipped and reported in diagnostics
```

## Validation

Validate:

```text
schemaVersion is supported
id format is valid
version is valid
required fields exist
package paths do not escape package root
shader files exist
asset files exist
scratch references exist
asset references exist
program references exist
operation outputs are valid
parameter IDs are unique globally
generated uniform names do not collide
condition references point to existing parameters
shaderApi is supported
```

Reject:

```text
absolute paths
../ path traversal
missing shader files
unknown operation refs
duplicate parameter IDs
duplicate operation IDs
duplicate asset IDs
duplicate scratch IDs
include cycles
```

## V1 Implementation Order

```text
1. Package scanner
2. JSON parser
3. Schema validator
4. Parameter group loader
5. Parameter uniform generator
6. Asset loader
7. Scratch buffer allocator
8. Shader include resolver
9. Shader prelude injector
10. Single shader operation execution
11. Ordered operation execution
12. Built-in operation dispatch
13. Project serialization support
14. Missing-effect preservation
15. Diagnostics reporting
```