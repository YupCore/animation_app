#version 330

#ifndef BRUSH_SOFT_SEGMENT
#define BRUSH_SOFT_SEGMENT 0
#endif
#ifndef BRUSH_STAMP_HAS_PAINT_COLOR
#define BRUSH_STAMP_HAS_PAINT_COLOR 0
#endif
#ifndef BRUSH_STAMP_HAS_MIX_DARKEN
#define BRUSH_STAMP_HAS_MIX_DARKEN 0
#endif
#ifndef BRUSH_STAMP_HAS_BLUR_PARAMS
#define BRUSH_STAMP_HAS_BLUR_PARAMS 0
#endif
#ifndef BRUSH_STAMP_HAS_SMUDGE_PARAMS
#define BRUSH_STAMP_HAS_SMUDGE_PARAMS 0
#endif

#if BRUSH_SOFT_SEGMENT

layout(location = 0) in uint aSegmentStartPacked;
layout(location = 1) in uint aSegmentEndPacked;
layout(location = 2) in float aSegmentStartSize;
layout(location = 3) in float aSegmentEndSize;
layout(location = 4) in uint aSegmentStartOpacityFlow;
layout(location = 5) in uint aSegmentEndOpacityFlow;

uniform mat4 uProjection;
uniform vec2 uInstanceTranslation;

out vec2 vOffset;
flat out float vOpacity;
flat out float vLayerIndex;
flat out float vFlipH;
flat out float vFlipV;
flat out float vMaskLayerIndex;
out vec2 vMaskOffset;
flat out float vMaskScale;
flat out float vDabSeed;
flat out float vFlow;
flat out vec4 vPaintColor;
flat out vec2 vMixDarken;
flat out vec2 vSmudgePickupLength;
flat out vec2 vSmudgeRadiusBlend;
flat out vec2 vStrokeDirection;
flat out vec2 vPreviousDabOffset;
flat out float vInstanceSize;
flat out vec2 vInstanceCenterTargetTopLeft;
flat out float vHardness;
flat out float vSoftness;
flat out float vSharpness;
flat out vec2 vMaskOpacityFlow;
flat out vec2 vMaskMirror;

flat out vec2 vSegmentStart;
flat out vec2 vSegmentEnd;
flat out float vSegmentStartSize;
flat out float vSegmentEndSize;
flat out vec2 vSegmentStartOpacityFlow;
flat out vec2 vSegmentEndOpacityFlow;

vec2 unpackUnormPair(uint bits) {
    uint high = (bits >> 16u) & 0xFFFFu;
    uint low = bits & 0xFFFFu;
    return vec2(float(high), float(low)) / 65535.0;
}

vec2 unpackFixed13_3Pair(uint bits) {
    uint high = (bits >> 16u) & 0xFFFFu;
    uint low = bits & 0xFFFFu;
    return vec2(float(high), float(low)) * 0.125;
}

void main()
{
    vec2 aSegmentStart = unpackFixed13_3Pair(aSegmentStartPacked) - uInstanceTranslation;
    vec2 aSegmentEnd = unpackFixed13_3Pair(aSegmentEndPacked) - uInstanceTranslation;
    vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
    float maxRadius = max(aSegmentStartSize, aSegmentEndSize) * 0.5 + 2.0;
    vec2 boundsMin = min(aSegmentStart, aSegmentEnd) - vec2(maxRadius);
    vec2 boundsMax = max(aSegmentStart, aSegmentEnd) + vec2(maxRadius);
    vec2 worldPos = mix(boundsMin, boundsMax, corner);

    vOffset = vec2(0.0);
    vOpacity = 1.0;
    vLayerIndex = 0.0;
    vFlipH = 0.0;
    vFlipV = 0.0;
    vMaskLayerIndex = 0.0;
    vMaskOffset = vec2(0.0);
    vMaskScale = 1.0;
    vDabSeed = 0.0;
    vFlow = 1.0;
    vPaintColor = vec4(0.0);
    vMixDarken = vec2(0.0);
    vSmudgePickupLength = vec2(0.0);
    vSmudgeRadiusBlend = vec2(0.0);
    vStrokeDirection = vec2(1.0, 0.0);
    vPreviousDabOffset = vec2(0.0);
    vInstanceSize = max(aSegmentStartSize, aSegmentEndSize);
    vInstanceCenterTargetTopLeft = (aSegmentStart + aSegmentEnd) * 0.5;
    vHardness = 1.0;
    vSoftness = 0.0;
    vSharpness = 8.0;
    vMaskOpacityFlow = vec2(1.0);
    vMaskMirror = vec2(0.0);

    vSegmentStart = aSegmentStart;
    vSegmentEnd = aSegmentEnd;
    vSegmentStartSize = aSegmentStartSize;
    vSegmentEndSize = aSegmentEndSize;
    vSegmentStartOpacityFlow = unpackUnormPair(aSegmentStartOpacityFlow);
    vSegmentEndOpacityFlow = unpackUnormPair(aSegmentEndOpacityFlow);

    gl_Position = uProjection * vec4(worldPos, 0.0, 1.0);
}

#else

// ============================================================================
// PACKED INSTANCE BUFFERS
// ============================================================================
// Base layout:
//   [0] Position.xy packed fixed13.3
//   [1] Size
//   [2] RotationPacked
//   [3] OpacityFlow
//   [4] AspectMaskScale
//   [5] PackedFlags
//   [6] MaterialHardnessSoftness
//   [7] MaterialSharpnessMaskRatio
//   [8] MaskOpacityFlow
//   [9] MaskScatter
//   [10] MaskMirrorFlags
// Optional words by shader variant:
//   Color:    [11] PaintColor
//   Blur:     [11] BlurStrengthRadius
//   ColorMix: [11] PaintColor, [12] MixDarken
//   Smudge:   [11] PaintColor, [12] SmudgePickupLength, [13] SmudgeRadiusBlend,
//             [14] StrokeDirection, [15] PreviousDabOffset
//   Liquify:  Smudge layout reused; [12].y stores mode / 4.
// ============================================================================

layout(location = 0) in uint aInstancePosPacked;
layout(location = 1) in float aInstanceSize;
layout(location = 2) in uint aRotationPacked;    // Packed: [mainRot:16][maskRot:16] as snorm16
layout(location = 3) in uint aOpacityFlow;       // Packed: [opacity:16][flow:16] as unorm16
layout(location = 4) in uint aAspectMaskScale;   // Packed: [aspect:16][maskScale:16] as fixed4.12
layout(location = 5) in uint aPackedFlags;       // Packed: [layerIdx:8][maskLayerIdx:8][seed:14][flipH:1][flipV:1]
layout(location = 6) in uint aMaterialHardnessSoftness;
layout(location = 7) in uint aMaterialSharpnessMaskRatio;
layout(location = 8) in uint aMaskOpacityFlow;
layout(location = 9) in uint aMaskScatter;
layout(location = 10) in uint aMaskMirrorFlags;
#if BRUSH_STAMP_HAS_PAINT_COLOR
layout(location = 11) in uint aPaintColor;       // Packed RGBA8
#endif
#if BRUSH_STAMP_HAS_BLUR_PARAMS
layout(location = 11) in uint aBlurStrengthRadius;// Packed: [strength:16][radius:16] as unorm16
#endif
#if BRUSH_STAMP_HAS_MIX_DARKEN
layout(location = 12) in uint aMixDarken;        // Packed: [mix:16][darken:16] as unorm16
#endif
#if BRUSH_STAMP_HAS_SMUDGE_PARAMS
layout(location = 12) in uint aSmudgePickupLength;// Packed: [pickup:16][length:16] as unorm16
layout(location = 13) in uint aSmudgeRadiusBlend; // Packed: [radius:16][blend:16] as unorm16
layout(location = 14) in uint aStrokeDirection;   // Packed snorm16 x/y
layout(location = 15) in uint aPreviousDabOffset; // Packed snorm16 x/y, normalized by stamp size
#endif

uniform mat4 uProjection;
uniform vec2 uInstanceTranslation;

// Main brush outputs
out vec2 vOffset;
flat out float vOpacity;
flat out float vLayerIndex;
flat out float vFlipH;
flat out float vFlipV;

// Mask brush outputs
flat out float vMaskLayerIndex;
out vec2 vMaskOffset;
flat out float vMaskScale;
flat out float vDabSeed;

flat out float vFlow;
flat out vec4 vPaintColor;
flat out vec2 vMixDarken;
flat out vec2 vSmudgePickupLength;
flat out vec2 vSmudgeRadiusBlend;
flat out vec2 vStrokeDirection;
flat out vec2 vPreviousDabOffset;
flat out float vInstanceSize;
flat out vec2 vInstanceCenterTargetTopLeft;
flat out float vHardness;
flat out float vSoftness;
flat out float vSharpness;
flat out vec2 vMaskOpacityFlow;
flat out vec2 vMaskMirror;

vec2 unpackFixed13_3Pair(uint bits) {
    uint high = (bits >> 16u) & 0xFFFFu;
    uint low = bits & 0xFFFFu;
    return vec2(float(high), float(low)) * 0.125;
}

vec2 unpackUnormPair(uint bits) {
    uint high = (bits >> 16u) & 0xFFFFu;
    uint low = bits & 0xFFFFu;
    return vec2(float(high), float(low)) / 65535.0;
}

vec2 unpackSnormPair(uint bits) {
    int x = int((bits >> 16u) & 0xFFFFu);
    if (x > 32767) x -= 65536;
    int y = int(bits & 0xFFFFu);
    if (y > 32767) y -= 65536;
    return vec2(float(x), float(y)) / 32767.0;
}

void main()
{
    vec2 aInstancePos = unpackFixed13_3Pair(aInstancePosPacked) - uInstanceTranslation;

    // === Unpack rotation values ===
    // High 16 bits: main rotation, Low 16 bits: mask rotation
    uint mainRotRaw = (aRotationPacked >> 16u) & 0xFFFFu;
    uint maskRotRaw = aRotationPacked & 0xFFFFu;
    
    // Convert from unsigned to signed representation (snorm16 -> float)
    int mainRotSigned = int(mainRotRaw);
    if (mainRotSigned > 32767) mainRotSigned = mainRotSigned - 65536;
    int maskRotSigned = int(maskRotRaw);
    if (maskRotSigned > 32767) maskRotSigned = maskRotSigned - 65536;
    
    float aRotation = float(mainRotSigned) * 3.14159265 / 32767.0;
    float aMaskRotation = float(maskRotSigned) * 3.14159265 / 32767.0;
    
    // === Unpack opacity and flow (unorm16) ===
    uint opacityRaw = (aOpacityFlow >> 16u) & 0xFFFFu;
    uint flowRaw = aOpacityFlow & 0xFFFFu;
    float aInstanceOpacity = float(opacityRaw) / 65535.0;
    float aInstanceFlow = float(flowRaw) / 65535.0;
    
    // === Unpack aspect ratio and mask scale (fixed 4.12) ===
    uint aspectRaw = (aAspectMaskScale >> 16u) & 0xFFFFu;
    uint maskScaleRaw = aAspectMaskScale & 0xFFFFu;
    float aAspectRatio = float(aspectRaw) / 4096.0;
    float aMaskScale = float(maskScaleRaw) / 4096.0;
    
    // === Unpack flags ===
    float aLayerIndex = float((aPackedFlags >> 24u) & 0xFFu);
    float aMaskLayerIndex = float((aPackedFlags >> 16u) & 0xFFu);
    float aDabSeed = float((aPackedFlags >> 2u) & 0x3FFFu);
    float aFlipH = float((aPackedFlags >> 1u) & 0x1u);
    float aFlipV = float(aPackedFlags & 0x1u);
    vec2 materialHardnessSoftness = unpackUnormPair(aMaterialHardnessSoftness);
    vec2 materialSharpnessMaskRatio = unpackUnormPair(aMaterialSharpnessMaskRatio);
    vec2 maskOpacityFlow = unpackUnormPair(aMaskOpacityFlow);
    vec2 maskScatter = unpackSnormPair(aMaskScatter) * 4.0;
    vec2 maskMirror = unpackUnormPair(aMaskMirrorFlags);

    vec4 paintColor = vec4(0.0);
    vec2 mixDarken = vec2(0.0);
    vec2 smudgePickupLength = vec2(0.0);
    vec2 smudgeRadiusBlend = vec2(0.0);
    vec2 unpackedStrokeDirection = vec2(1.0, 0.0);
    vec2 previousDabOffset = vec2(0.0);

#if BRUSH_STAMP_HAS_PAINT_COLOR
        float paintR = float((aPaintColor >> 24u) & 0xFFu) / 255.0;
        float paintG = float((aPaintColor >> 16u) & 0xFFu) / 255.0;
        float paintB = float((aPaintColor >> 8u) & 0xFFu) / 255.0;
        float paintA = float(aPaintColor & 0xFFu) / 255.0;
        paintColor = vec4(paintR, paintG, paintB, paintA);
#endif
#if BRUSH_STAMP_HAS_MIX_DARKEN
    mixDarken = unpackUnormPair(aMixDarken);
#endif
#if BRUSH_STAMP_HAS_BLUR_PARAMS
    vec2 blurStrengthRadius = unpackUnormPair(aBlurStrengthRadius);
    smudgePickupLength = vec2(blurStrengthRadius.x, 0.0);
    smudgeRadiusBlend = vec2(blurStrengthRadius.y, 0.0);
#endif
#if BRUSH_STAMP_HAS_SMUDGE_PARAMS
    smudgePickupLength = unpackUnormPair(aSmudgePickupLength);
    smudgeRadiusBlend = unpackUnormPair(aSmudgeRadiusBlend);
    unpackedStrokeDirection = unpackSnormPair(aStrokeDirection);
    previousDabOffset = unpackSnormPair(aPreviousDabOffset) * aInstanceSize;
#endif

    // === Standard vertex processing ===
    vec2 uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    vec2 offset = uv - 0.5;

    vec2 transformedOffset = offset;
    transformedOffset.y *= aAspectRatio;

    // Apply main brush rotation
    float c = cos(aRotation);
    float s = sin(aRotation);
    mat2 rot = mat2(c, s, -s, c);
    transformedOffset = rot * transformedOffset;

    // Scale and Position
    vec2 worldPos = aInstancePos + transformedOffset * aInstanceSize;
    
    // Main brush UV (before flip - flip applied in frag shader)
    vOffset = offset;
    vOpacity = aInstanceOpacity;
    vFlow = aInstanceFlow;
    vLayerIndex = aLayerIndex;
    vFlipH = aFlipH;
    vFlipV = aFlipV;

    // Mask brush UV with independent transform
    vec2 maskOffset = offset;
    maskOffset.y *= max(0.01, materialSharpnessMaskRatio.y * 16.0);
    float maskC = cos(aMaskRotation);
    float maskS = sin(aMaskRotation);
    mat2 maskRot = mat2(maskC, maskS, -maskS, maskC);
    vMaskOffset = maskRot * (maskOffset * aMaskScale) + maskScatter;
    vMaskLayerIndex = aMaskLayerIndex;
    vMaskScale = aMaskScale;
    vDabSeed = aDabSeed;
    vPaintColor = paintColor;
    vMixDarken = mixDarken;
    vSmudgePickupLength = smudgePickupLength;
    vSmudgeRadiusBlend = smudgeRadiusBlend;
    vStrokeDirection = unpackedStrokeDirection;
    vPreviousDabOffset = previousDabOffset;
    vInstanceSize = aInstanceSize;
    vInstanceCenterTargetTopLeft = aInstancePos;
    vHardness = materialHardnessSoftness.x;
    vSoftness = materialHardnessSoftness.y;
    vSharpness = materialSharpnessMaskRatio.x * 32.0;
    vMaskOpacityFlow = maskOpacityFlow;
    vMaskMirror = maskMirror;

    gl_Position = uProjection * vec4(worldPos, 0.0, 1.0);
}

#endif
