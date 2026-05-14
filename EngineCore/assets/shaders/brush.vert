#version 300 es
precision highp float;
precision highp int;

#ifndef BRUSH_SOFT_SEGMENT
#define BRUSH_SOFT_SEGMENT 0
#endif

#if BRUSH_SOFT_SEGMENT

layout(location = 0) in vec2 aSegmentStart;
layout(location = 1) in vec2 aSegmentEnd;
layout(location = 2) in float aSegmentStartSize;
layout(location = 3) in float aSegmentEndSize;
layout(location = 4) in uint aSegmentStartOpacityFlow;
layout(location = 5) in uint aSegmentEndOpacityFlow;

uniform mat4 uProjection;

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
flat out vec2 vSmudgeAlphaBucket;
flat out float vInstanceSize;
flat out vec2 vInstanceCenter;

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

void main()
{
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
    vSmudgeAlphaBucket = vec2(0.0);
    vInstanceSize = max(aSegmentStartSize, aSegmentEndSize);
    vInstanceCenter = (aSegmentStart + aSegmentEnd) * 0.5;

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
// PACKED INSTANCE BUFFER (56 bytes per instance)
// ============================================================================
// Layout:
//   [0-1]  Position.xy
//   [2]    Size
//   [3]    RotationPacked
//   [4]    OpacityFlow
//   [5]    AspectMaskScale
//   [6]    PackedFlags
//   [7]    PaintColor
//   [8]    MixDarken
//   [9]    SmudgePickupLength
//   [10]   SmudgeRadiusBlend
//   [11]   StrokeDirection
//   [12]   PreviousDabOffset
//   [13]   SmudgeAlphaBucket
// ============================================================================

layout(location = 0) in vec2 aInstancePos;
layout(location = 1) in float aInstanceSize;
layout(location = 2) in uint aRotationPacked;    // Packed: [mainRot:16][maskRot:16] as snorm16
layout(location = 3) in uint aOpacityFlow;       // Packed: [opacity:16][flow:16] as unorm16
layout(location = 4) in uint aAspectMaskScale;   // Packed: [aspect:16][maskScale:16] as fixed4.12
layout(location = 5) in uint aPackedFlags;       // Packed: [layerIdx:8][maskLayerIdx:8][seed:14][flipH:1][flipV:1]
layout(location = 6) in uint aPaintColor;        // Packed RGBA8
layout(location = 7) in uint aMixDarken;         // Packed: [mix:16][darken:16] as unorm16
layout(location = 8) in uint aSmudgePickupLength;// Packed: [pickup:16][length:16] as unorm16
layout(location = 9) in uint aSmudgeRadiusBlend; // Packed: [radius:16][blend:16] as unorm16
layout(location = 10) in uint aStrokeDirection;  // Packed snorm16 x/y
layout(location = 11) in uint aPreviousDabOffset;// Packed snorm16 x/y, normalized by stamp size
layout(location = 12) in uint aSmudgeAlphaBucket;// Packed: [transparency:16][-1..1][bucket:16] as unorm16

uniform mat4 uProjection;
uniform bool uScratchStoresColor;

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
flat out vec2 vSmudgeAlphaBucket;
flat out float vInstanceSize;
flat out vec2 vInstanceCenter;

void main()
{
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

    vec4 paintColor = vec4(0.0);
    vec2 mixDarken = vec2(0.0);
    vec2 smudgePickupLength = vec2(0.0);
    vec2 smudgeRadiusBlend = vec2(0.0);
    vec2 unpackedStrokeDirection = vec2(1.0, 0.0);
    vec2 previousDabOffset = vec2(0.0);
    vec2 smudgeAlphaBucket = vec2(0.0);

    if (uScratchStoresColor) {
        float paintR = float((aPaintColor >> 24u) & 0xFFu) / 255.0;
        float paintG = float((aPaintColor >> 16u) & 0xFFu) / 255.0;
        float paintB = float((aPaintColor >> 8u) & 0xFFu) / 255.0;
        float paintA = float(aPaintColor & 0xFFu) / 255.0;
        paintColor = vec4(paintR, paintG, paintB, paintA);

        float mixAmount = float((aMixDarken >> 16u) & 0xFFFFu) / 65535.0;
        float darkenAmount = float(aMixDarken & 0xFFFFu) / 65535.0;
        float smudgePickup = float((aSmudgePickupLength >> 16u) & 0xFFFFu) / 65535.0;
        float smudgeLength = float(aSmudgePickupLength & 0xFFFFu) / 65535.0;
        float smudgeRadius = float((aSmudgeRadiusBlend >> 16u) & 0xFFFFu) / 65535.0;
        float smudgeBlend = float(aSmudgeRadiusBlend & 0xFFFFu) / 65535.0;
        mixDarken = vec2(mixAmount, darkenAmount);
        smudgePickupLength = vec2(smudgePickup, smudgeLength);
        smudgeRadiusBlend = vec2(smudgeRadius, smudgeBlend);

        int strokeDirX = int((aStrokeDirection >> 16u) & 0xFFFFu);
        if (strokeDirX > 32767) strokeDirX -= 65536;
        int strokeDirY = int(aStrokeDirection & 0xFFFFu);
        if (strokeDirY > 32767) strokeDirY -= 65536;
        unpackedStrokeDirection = vec2(float(strokeDirX), float(strokeDirY)) / 32767.0;

        int prevOffsetX = int((aPreviousDabOffset >> 16u) & 0xFFFFu);
        if (prevOffsetX > 32767) prevOffsetX -= 65536;
        int prevOffsetY = int(aPreviousDabOffset & 0xFFFFu);
        if (prevOffsetY > 32767) prevOffsetY -= 65536;
        previousDabOffset = vec2(float(prevOffsetX), float(prevOffsetY)) / 32767.0 * aInstanceSize;

        float smudgeTransparency = float((aSmudgeAlphaBucket >> 16u) & 0xFFFFu) / 65535.0 * 2.0 - 1.0;
        float smudgeBucket = float(aSmudgeAlphaBucket & 0xFFFFu) / 65535.0 * 255.0;
        smudgeAlphaBucket = vec2(smudgeTransparency, smudgeBucket);
    }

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
    float maskC = cos(aMaskRotation);
    float maskS = sin(aMaskRotation);
    mat2 maskRot = mat2(maskC, maskS, -maskS, maskC);
    vMaskOffset = maskRot * (offset * aMaskScale);
    vMaskLayerIndex = aMaskLayerIndex;
    vMaskScale = aMaskScale;
    vDabSeed = aDabSeed;
    vPaintColor = paintColor;
    vMixDarken = mixDarken;
    vSmudgePickupLength = smudgePickupLength;
    vSmudgeRadiusBlend = smudgeRadiusBlend;
    vStrokeDirection = unpackedStrokeDirection;
    vPreviousDabOffset = previousDabOffset;
    vSmudgeAlphaBucket = smudgeAlphaBucket;
    vInstanceSize = aInstanceSize;
    vInstanceCenter = aInstancePos;

    gl_Position = uProjection * vec4(worldPos, 0.0, 1.0);
}

#endif
