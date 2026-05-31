#version 330

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode;
    float bufferUniformSoftness;
    float bufferUniformSharpnessThreshold;
    float bufferUniformAntiAliasing;
    vec4 bufferUniformTipShape0; // hfade, vfade, density, randomness
    vec4 bufferUniformTipShape1; // superellipsePower, spikeCount, spikeDepth, dabShape
};

in vec2 vOffset;
flat in float vOpacity;
flat in float vFlow;
flat in float vLayerIndex;
flat in float vFlipH;
flat in float vFlipV;

flat in float vMaskLayerIndex;
in vec2 vMaskOffset;
flat in float vMaskScale;
flat in float vDabSeed;
flat in vec4 vPaintColor;
flat in vec2 vMixDarken;
flat in vec2 vSmudgePickupLength;
flat in vec2 vSmudgeRadiusBlend;
flat in vec2 vStrokeDirection;
flat in vec2 vPreviousDabOffset;
flat in float vInstanceSize;
flat in vec2 vInstanceCenterTargetTopLeft;
flat in float vHardness;
flat in float vSoftness;
flat in float vSharpness;
flat in vec2 vMaskOpacityFlow;
flat in vec2 vMaskMirror;

flat in vec2 vSegmentStart;
flat in vec2 vSegmentEnd;
flat in float vSegmentStartSize;
flat in float vSegmentEndSize;
flat in vec2 vSegmentStartOpacityFlow;
flat in vec2 vSegmentEndOpacityFlow;

#ifndef BRUSH_OUTPUT_FILTER
#define BRUSH_OUTPUT_FILTER 0
#endif

#if BRUSH_OUTPUT_FILTER
layout(location = 0) out vec4 FilterResult;
layout(location = 1) out float FilterMask;
#else
out vec4 FragColor;
#endif

uniform sampler2D uBrushTip;
uniform sampler2DArray uBrushTipArray;
uniform bool uUseTexture;
uniform bool uUseTextureArray;
uniform int uLayerCount;
uniform int uTipColorMode;
uniform int uBrushTipChannels;

uniform bool uMaskingEnabled;
uniform sampler2D uMaskBrushTip;
uniform sampler2DArray uMaskBrushTipArray;
uniform bool uMaskUseTexture;
uniform bool uMaskUseTextureArray;
uniform int uMaskLayerCount;
uniform int uMaskCompositeOp;
uniform sampler2D uCanvasState;
uniform vec2 uCanvasTexelSize;
uniform float uRealtimePreviewFast;
uniform int uCanvasStatePremulLinear;

#ifndef BRUSH_OUTPUT_COLOR
#define BRUSH_OUTPUT_COLOR 1
#endif
#ifndef BRUSH_SAMPLES_CANVAS
#define BRUSH_SAMPLES_CANVAS 1
#endif
#ifndef BRUSH_TOOL
#define BRUSH_TOOL 0
#endif
#ifndef BRUSH_SMUDGE_MODE
#define BRUSH_SMUDGE_MODE 0
#endif
#ifndef BRUSH_CANVAS_LINEAR
#define BRUSH_CANVAS_LINEAR 0
#endif
#ifndef BRUSH_SOFT_SEGMENT
#define BRUSH_SOFT_SEGMENT 0
#endif

float activeHardness() {
#if BRUSH_SOFT_SEGMENT
    return clamp(bufferUniformHardness, 0.0, 1.0);
#else
    return clamp(vHardness, 0.0, 1.0);
#endif
}

float activeSoftness() {
#if BRUSH_SOFT_SEGMENT
    return clamp(bufferUniformSoftness, 0.0, 1.0);
#else
    return clamp(vSoftness, 0.0, 1.0);
#endif
}

float activeSharpness() {
#if BRUSH_SOFT_SEGMENT
    return max(0.0, bufferUniformSharpness);
#else
    return max(0.0, vSharpness);
#endif
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float dabNoise(vec2 uv, float seed) {
    return hash12(uv * 97.0 + vec2(seed * 0.013, seed * 0.007));
}

float shapeMetric(vec2 uv) {
    vec2 p = abs(uv) * 2.0;
    float shape = bufferUniformTipShape1.w;

    if (shape < 0.5) {
        return length(p);
    } else if (shape < 1.5) {
        return max(p.x, p.y);
    } else if (shape < 2.5) {
        float n = max(0.2, bufferUniformTipShape1.x);
        return pow(pow(max(1e-5, p.x), n) + pow(max(1e-5, p.y), n), 1.0 / n);
    } else {
        float radius = length(uv) * 2.0;
        float angle = atan(uv.y, uv.x);
        float spikeCount = max(2.0, bufferUniformTipShape1.y);
        float spikeDepth = clamp(bufferUniformTipShape1.z, 0.0, 1.0);
        float wave = 0.5 + 0.5 * cos(angle * spikeCount);
        float spikeRadius = max(0.05, 1.0 - spikeDepth * wave);
        return radius / spikeRadius;
    }
}

float shapeCoverage(vec2 uv) {
    float edgeMetric = shapeMetric(uv);

    if (edgeMetric > 1.2) {
        return 0.0;
    }

    float aa = max(fwidth(edgeMetric), 1e-4);
    aa *= mix(0.4, 1.8, clamp(bufferUniformAntiAliasing, 0.0, 1.0));

    float hardness = activeHardness();
    float innerRadius = mix(0.0, 0.95, hardness * hardness);
    float outerRadius = 1.0 + aa;
    float coverage = 1.0 - smoothstep(innerRadius, outerRadius, edgeMetric);

    float hfade = clamp(bufferUniformTipShape0.x, 0.0, 1.0);
    float vfade = clamp(bufferUniformTipShape0.y, 0.0, 1.0);
    float fx = mix(max(0.0, 1.0 - abs(uv.x) * 2.0), 1.0, hfade);
    float fy = mix(max(0.0, 1.0 - abs(uv.y) * 2.0), 1.0, vfade);
    return clamp(coverage * fx * fy, 0.0, 1.0);
}

float softSegmentCoverage() {
    float canvasHeight = uCanvasTexelSize.y > 0.0 ? (1.0 / uCanvasTexelSize.y) : 0.0;
    vec2 p = vec2(gl_FragCoord.x, canvasHeight - gl_FragCoord.y);
    vec2 ab = vSegmentEnd - vSegmentStart;
    float abLenSq = dot(ab, ab);
    float h = abLenSq > 1e-5
        ? clamp(dot(p - vSegmentStart, ab) / abLenSq, 0.0, 1.0)
        : 0.0;
    vec2 center = mix(vSegmentStart, vSegmentEnd, h);
    float size = max(1.0, mix(vSegmentStartSize, vSegmentEndSize, h));
    float radius = size * 0.5;
    float edgeMetric = length(p - center) / max(radius, 0.5);

    if (edgeMetric > 1.2) {
        return 0.0;
    }

    float aa = max(fwidth(edgeMetric), 1e-4);
    aa *= mix(0.4, 1.8, clamp(bufferUniformAntiAliasing, 0.0, 1.0));

    float hardness = activeHardness();
    float innerRadius = mix(0.0, 0.95, hardness * hardness);
    float outerRadius = 1.0 + aa;
    float coverage = 1.0 - smoothstep(innerRadius, outerRadius, edgeMetric);
    vec2 opacityFlow = mix(vSegmentStartOpacityFlow, vSegmentEndOpacityFlow, h);
    return clamp(coverage * opacityFlow.x * opacityFlow.y, 0.0, 1.0);
}

vec2 targetUvFromTopLeftPoint(vec2 point) {
    return vec2(point.x * uCanvasTexelSize.x, 1.0 - point.y * uCanvasTexelSize.y);
}

vec2 targetTopLeftPointFromFragCoord() {
    float canvasHeight = uCanvasTexelSize.y > 0.0 ? (1.0 / uCanvasTexelSize.y) : 0.0;
    return vec2(gl_FragCoord.x, canvasHeight - gl_FragCoord.y);
}

vec2 targetUvVectorFromTopLeftVector(vec2 vector) {
    return vec2(vector.x, -vector.y);
}

vec4 fetchCanvasPremul(ivec2 pixel) {
    ivec2 canvasSize = textureSize(uCanvasState, 0);
    ivec2 p = clamp(pixel, ivec2(0), canvasSize - ivec2(1));
    vec4 c = texelFetch(uCanvasState, p, 0);
    if (uCanvasStatePremulLinear != 0) {
        return c;
    }
    if (c.a <= 1e-6) {
        return vec4(0.0);
    }
    return vec4(c.rgb * c.a, c.a);
}

vec4 sampleCanvasPremulLinear(vec2 uv) {
    if (uCanvasStatePremulLinear != 0) {
        return texture(uCanvasState, uv);
    }
    ivec2 canvasSize = textureSize(uCanvasState, 0);
    vec2 pixel = uv * vec2(canvasSize) - vec2(0.5);
    ivec2 base = ivec2(floor(pixel));
    vec2 t = fract(pixel);
    vec4 row0 = mix(fetchCanvasPremul(base), fetchCanvasPremul(base + ivec2(1, 0)), t.x);
    vec4 row1 = mix(fetchCanvasPremul(base + ivec2(0, 1)), fetchCanvasPremul(base + ivec2(1, 1)), t.x);
    return mix(row0, row1, t.y);
}

vec4 sampleCanvasPremul(vec2 uv) {
    return sampleCanvasPremulLinear(uv);
}

vec4 sampleCanvasAtLayerPointPremul(vec2 point) {
    return sampleCanvasPremul(targetUvFromTopLeftPoint(point));
}

vec3 unpremulOr(vec4 c, vec3 fallback) {
    if (c.a <= 1e-5) {
        return fallback;
    }
    return c.rgb / c.a;
}

vec3 sampleSmudgeColor(vec2 uv, vec3 fallback) {
    return unpremulOr(sampleCanvasPremul(uv), fallback);
}

vec3 srgbToLinear(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c / 12.92;
    vec3 hi = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(lo, hi, step(vec3(0.04045), c));
}

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

vec4 sampleCanvasLinearPremul(vec2 uv) {
    return sampleCanvasPremulLinear(uv);
}

float localBlurDelta(vec2 texelSize, vec3 canvasColor, float canvasAlpha) {
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec4 center = vec4(canvasColor * canvasAlpha, canvasAlpha);
    vec4 left = sampleCanvasLinearPremul(fragUv + vec2(-texelSize.x, 0.0));
    vec4 right = sampleCanvasLinearPremul(fragUv + vec2(texelSize.x, 0.0));
    vec4 up = sampleCanvasLinearPremul(fragUv + vec2(0.0, texelSize.y));
    vec4 down = sampleCanvasLinearPremul(fragUv + vec2(0.0, -texelSize.y));
    vec4 localMin = min(min(left, right), min(up, down));
    vec4 localMax = max(max(left, right), max(up, down));
    vec4 localSpan = max(abs(center - localMin), abs(localMax - center));
    return max(max(localSpan.r, localSpan.g), max(localSpan.b, localSpan.a));
}

vec4 sampleBlurColor(vec2 texelSize, float radiusFactor, vec3 fallback) {
    float radiusPx = max(1.0, radiusFactor * vInstanceSize * 0.5);
    vec2 stepUv = radiusPx * 0.5 * texelSize;
    vec2 fragUv = gl_FragCoord.xy * texelSize;

    if (uRealtimePreviewFast > 0.5) {
        vec4 sumFast = vec4(0.0);
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, -1.0)) * 1.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(0.0, -1.0)) * 2.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(1.0, -1.0)) * 1.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, 0.0)) * 2.0;
        sumFast += sampleCanvasLinearPremul(fragUv) * 4.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(1.0, 0.0)) * 2.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, 1.0)) * 1.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(0.0, 1.0)) * 2.0;
        sumFast += sampleCanvasLinearPremul(fragUv + stepUv * vec2(1.0, 1.0)) * 1.0;
        vec4 blurredFast = sumFast * (1.0 / 16.0);
        if (blurredFast.a <= 1e-5) {
            return vec4(fallback, 0.0);
        }
        return vec4(clamp(blurredFast.rgb / blurredFast.a, 0.0, 1.0), blurredFast.a);
    }

    vec4 sum = vec4(0.0);
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-2.0, -2.0)) * 1.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, -2.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 0.0, -2.0)) * 6.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 1.0, -2.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 2.0, -2.0)) * 1.0;

    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-2.0, -1.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, -1.0)) * 16.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 0.0, -1.0)) * 24.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 1.0, -1.0)) * 16.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 2.0, -1.0)) * 4.0;

    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-2.0, 0.0)) * 6.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, 0.0)) * 24.0;
    sum += sampleCanvasLinearPremul(fragUv) * 36.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 1.0, 0.0)) * 24.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 2.0, 0.0)) * 6.0;

    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-2.0, 1.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, 1.0)) * 16.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 0.0, 1.0)) * 24.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 1.0, 1.0)) * 16.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 2.0, 1.0)) * 4.0;

    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-2.0, 2.0)) * 1.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2(-1.0, 2.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 0.0, 2.0)) * 6.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 1.0, 2.0)) * 4.0;
    sum += sampleCanvasLinearPremul(fragUv + stepUv * vec2( 2.0, 2.0)) * 1.0;

    vec4 blurred = sum * (1.0 / 256.0);
    if (blurred.a <= 1e-5) {
        return vec4(fallback, 0.0);
    }
    return vec4(clamp(blurred.rgb / blurred.a, 0.0, 1.0), blurred.a);
}

void emitFilterResult(vec4 resultPremul) {
    float outAlpha = clamp(resultPremul.a, 0.0, 1.0);
    vec3 outRgb = outAlpha <= 1e-6
        ? vec3(0.0)
        : clamp(resultPremul.rgb / outAlpha, 0.0, 1.0);
#if BRUSH_OUTPUT_FILTER
    FilterResult = vec4(outRgb, outAlpha);
    FilterMask = 1.0;
#else
    FragColor = vec4(outRgb, outAlpha);
#endif
}

vec4 filterMixPremul(vec4 dstPremul, vec4 filteredStraight, float mask) {
    float t = clamp(mask * bufferUniformStrokeOpacity, 0.0, 1.0);
    vec4 filteredPremul = vec4(filteredStraight.rgb * filteredStraight.a, filteredStraight.a);
    return mix(dstPremul, filteredPremul, t);
}

vec3 sampleSmearColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir, vec3 fallback) {
    vec2 dir = targetUvVectorFromTopLeftVector(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec2 trailUv = sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;
    vec2 baseUv = fragUv - dir * trailUv;
    vec2 midUv = fragUv - dir * trailUv * 0.55;

    vec4 sum = sampleCanvasPremulLinear(baseUv) * 4.0;
    sum += sampleCanvasPremulLinear(baseUv + perp * radiusUv * 0.65) * 2.0;
    sum += sampleCanvasPremulLinear(baseUv - perp * radiusUv * 0.65) * 2.0;
    sum += sampleCanvasPremulLinear(baseUv + dir * radiusUv * 0.35);
    sum += sampleCanvasPremulLinear(baseUv - dir * radiusUv * 0.35);
    sum += sampleCanvasPremulLinear(midUv) * 2.0;
    sum += sampleCanvasPremulLinear(midUv + perp * radiusUv * 0.45);
    sum += sampleCanvasPremulLinear(midUv - perp * radiusUv * 0.45);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.25);
    return unpremulOr(sum / 15.0, fallback);
}

vec3 sampleBlenderColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir, vec3 fallback) {
    vec2 dir = targetUvVectorFromTopLeftVector(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float trailPx = lengthFactor * vInstanceSize * 0.65;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.65;
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec2 trailUv = trailPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

    vec4 sum = sampleCanvasPremulLinear(fragUv) * 1.5;
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.25);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.50);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.85);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.45 + perp * radiusUv);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.45 - perp * radiusUv);
    sum += sampleCanvasPremulLinear(fragUv + perp * radiusUv * 0.5);
    sum += sampleCanvasPremulLinear(fragUv - perp * radiusUv * 0.5);

    return unpremulOr(sum / 8.5, fallback);
}

vec3 sampleKritaDullColor(vec2 texelSize, float radiusFactor, vec3 fallback) {
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 centerUv = targetUvFromTopLeftPoint(vInstanceCenterTargetTopLeft);
    vec2 radiusUv = sampleRadiusPx * texelSize;

    vec4 sum = sampleCanvasPremulLinear(centerUv) * 2.0;
    sum += sampleCanvasPremulLinear(centerUv + vec2(radiusUv.x, 0.0));
    sum += sampleCanvasPremulLinear(centerUv - vec2(radiusUv.x, 0.0));
    sum += sampleCanvasPremulLinear(centerUv + vec2(0.0, radiusUv.y));
    sum += sampleCanvasPremulLinear(centerUv - vec2(0.0, radiusUv.y));
    sum += sampleCanvasPremulLinear(centerUv + radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv - radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv + vec2(radiusUv.x, -radiusUv.y) * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv + vec2(-radiusUv.x, radiusUv.y) * 0.7071);
    return unpremulOr(sum / 10.0, fallback);
}

vec4 sampleSmearPremul(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = targetUvVectorFromTopLeftVector(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec2 trailUv = sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;
    vec2 baseUv = fragUv - dir * trailUv;
    vec2 midUv = fragUv - dir * trailUv * 0.55;

    if (uRealtimePreviewFast > 0.5) {
        vec4 sumFast = sampleCanvasPremulLinear(baseUv) * 3.0;
        sumFast += sampleCanvasPremulLinear(fragUv) * 2.0;
        sumFast += sampleCanvasPremulLinear(baseUv + perp * radiusUv * 0.5);
        sumFast += sampleCanvasPremulLinear(baseUv - perp * radiusUv * 0.5);
        return sumFast / 7.0;
    }

    vec4 sum = sampleCanvasPremulLinear(baseUv) * 4.0;
    sum += sampleCanvasPremulLinear(baseUv + perp * radiusUv * 0.65) * 2.0;
    sum += sampleCanvasPremulLinear(baseUv - perp * radiusUv * 0.65) * 2.0;
    sum += sampleCanvasPremulLinear(baseUv + dir * radiusUv * 0.35);
    sum += sampleCanvasPremulLinear(baseUv - dir * radiusUv * 0.35);
    sum += sampleCanvasPremulLinear(midUv) * 2.0;
    sum += sampleCanvasPremulLinear(midUv + perp * radiusUv * 0.45);
    sum += sampleCanvasPremulLinear(midUv - perp * radiusUv * 0.45);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.25);
    return sum / 15.0;
}

vec4 sampleBlenderPremul(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = targetUvVectorFromTopLeftVector(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float trailPx = lengthFactor * vInstanceSize * 0.65;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.65;
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec2 trailUv = trailPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

    if (uRealtimePreviewFast > 0.5) {
        vec4 sumFast = sampleCanvasPremulLinear(fragUv) * 2.0;
        sumFast += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.50) * 2.0;
        sumFast += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.35 + perp * radiusUv * 0.5);
        sumFast += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.35 - perp * radiusUv * 0.5);
        return sumFast / 6.0;
    }

    vec4 sum = sampleCanvasPremulLinear(fragUv) * 1.5;
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.25);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.50);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.85);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.45 + perp * radiusUv);
    sum += sampleCanvasPremulLinear(fragUv - dir * trailUv * 0.45 - perp * radiusUv);
    sum += sampleCanvasPremulLinear(fragUv + perp * radiusUv * 0.5);
    sum += sampleCanvasPremulLinear(fragUv - perp * radiusUv * 0.5);

    return sum / 8.5;
}

vec4 sampleKritaDullPremul(vec2 texelSize, float radiusFactor) {
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 centerUv = targetUvFromTopLeftPoint(vInstanceCenterTargetTopLeft);
    vec2 radiusUv = sampleRadiusPx * texelSize;

    vec4 sum = sampleCanvasPremulLinear(centerUv) * 2.0;
    sum += sampleCanvasPremulLinear(centerUv + vec2(radiusUv.x, 0.0));
    sum += sampleCanvasPremulLinear(centerUv - vec2(radiusUv.x, 0.0));
    sum += sampleCanvasPremulLinear(centerUv + vec2(0.0, radiusUv.y));
    sum += sampleCanvasPremulLinear(centerUv - vec2(0.0, radiusUv.y));
    sum += sampleCanvasPremulLinear(centerUv + radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv - radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv + vec2(radiusUv.x, -radiusUv.y) * 0.7071);
    sum += sampleCanvasPremulLinear(centerUv + vec2(-radiusUv.x, radiusUv.y) * 0.7071);
    return sum / 10.0;
}

vec4 sampleDirectionalDullPremul(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = targetUvVectorFromTopLeftVector(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize * 0.25;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 baseUv = targetUvFromTopLeftPoint(vInstanceCenterTargetTopLeft) - dir * sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

    if (uRealtimePreviewFast > 0.5) {
        vec4 sumFast = sampleCanvasPremulLinear(baseUv);
        sumFast += sampleCanvasPremulLinear(baseUv + perp * radiusUv);
        sumFast += sampleCanvasPremulLinear(baseUv - perp * radiusUv);
        sumFast += sampleCanvasPremulLinear(baseUv + dir * radiusUv);
        sumFast += sampleCanvasPremulLinear(baseUv - dir * radiusUv);
        return sumFast / 5.0;
    }

    vec4 sum = sampleCanvasPremulLinear(baseUv);
    sum += sampleCanvasPremulLinear(baseUv + perp * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv - perp * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv + dir * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv - dir * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv + (perp + dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (perp - dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (-perp + dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (-perp - dir) * radiusUv * 0.7071);
    return sum / 9.0;
}

vec4 applySmudgeMode(vec3 paintColor, vec4 canvasPremul, float coverage, out bool hasResult) {
    hasResult = true;
    float pickup = clamp(vSmudgePickupLength.x, 0.0, 1.0);
    float lengthFactor = clamp(vSmudgePickupLength.y, 0.0, 1.0);
    float radiusFactor = clamp(vSmudgeRadiusBlend.x, 0.0, 1.0);
    float colorRate = clamp(vSmudgeRadiusBlend.y, 0.0, 1.0);
    float brushAlpha = clamp(vPaintColor.a, 0.0, 1.0);
    vec3 canvasColor = unpremulOr(canvasPremul, vec3(0.0));
    float canvasAlpha = canvasPremul.a;

    #if BRUSH_SMUDGE_MODE == 3
        vec2 srcUv = gl_FragCoord.xy * uCanvasTexelSize + targetUvVectorFromTopLeftVector(vPreviousDabOffset) * uCanvasTexelSize;
        vec4 previousPremul = sampleCanvasPremul(srcUv);
        vec4 trailPremul = sampleSmearPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
        vec4 smearedPremul = mix(previousPremul, trailPremul, 0.6);
        vec3 smeared = unpremulOr(smearedPremul, canvasColor);
        vec3 smudged = mix(canvasColor, smeared, pickup);
        float smudgedAlpha = mix(canvasAlpha, smearedPremul.a, pickup);
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    #elif BRUSH_SMUDGE_MODE == 4
        vec4 dullPremul = sampleDirectionalDullPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
        vec3 dull = unpremulOr(dullPremul, canvasColor);
        float dullStrength = clamp(pickup * 0.85, 0.0, 1.0);
        vec3 smudged = mix(canvasColor, dull, dullStrength);
        float smudgedAlpha = mix(canvasAlpha, dullPremul.a, dullStrength);
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    #else
    vec4 sampledPremul;
        #if BRUSH_SMUDGE_MODE == 2
        sampledPremul = sampleBlenderPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
        #else
        sampledPremul = sampleSmearPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
        #endif
    vec3 sampled = unpremulOr(sampledPremul, canvasColor);

    float smudgeStrength = pickup;
        #if BRUSH_SMUDGE_MODE == 2
        smudgeStrength *= 0.9;
        #endif
    bool transparentSmudge = vPaintColor.a <= 0.001;
    vec3 smudgeBase = transparentSmudge ? canvasColor : paintColor;
    float smudgeBaseAlpha = transparentSmudge ? canvasAlpha : brushAlpha;
    vec3 smudged = mix(canvasColor, sampled, smudgeStrength);
    float smudgedAlpha = mix(canvasAlpha, sampledPremul.a, smudgeStrength);
    float colorT = colorRate * brushAlpha;
    return vec4(mix(smudged, smudgeBase, colorT), mix(smudgedAlpha, smudgeBaseAlpha, colorT));
    #endif
}

vec4 applyBlurTool(vec3 canvasColor, float canvasAlpha) {
    float radiusFactor = clamp(vSmudgeRadiusBlend.x, 0.0, 1.0);
    vec4 blurred = sampleBlurColor(uCanvasTexelSize, radiusFactor, canvasColor);
    float colorDelta = max(
        max(abs(blurred.r - canvasColor.r), abs(blurred.g - canvasColor.g)),
        abs(blurred.b - canvasColor.b));
    if (max(colorDelta, abs(blurred.a - canvasAlpha)) <= 1e-5) {
        return vec4(canvasColor, canvasAlpha);
    }
    return blurred;
}

vec4 liquifySampleStraight(vec2 samplePoint) {
    vec4 sampledPremul = sampleCanvasPremulLinear(targetUvFromTopLeftPoint(samplePoint));
    return vec4(
        sampledPremul.a <= 1e-6
            ? vec3(0.0)
            : clamp(sampledPremul.rgb / sampledPremul.a, 0.0, 1.0),
        clamp(sampledPremul.a, 0.0, 1.0));
}

vec4 applyLiquify(vec4 canvasPremul, float coverage) {
    vec2 dir = vStrokeDirection;
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    float strength = clamp(vSmudgePickupLength.x, 0.0, 1.0);
    float radiusFactor = clamp(vSmudgeRadiusBlend.x, 0.0, 1.0);
    int mode = int(floor(clamp(vSmudgePickupLength.y, 0.0, 1.0) * 4.0 + 0.5));
    vec2 fragPoint = targetTopLeftPointFromFragCoord();
    vec2 samplePoint = fragPoint;

    if (mode == 1 || mode == 2) {
        vec2 delta = fragPoint - vInstanceCenterTargetTopLeft;
        float angle = coverage * strength * 3.14159265;
        if (mode == 1) {
            angle = -angle;
        }
        float c = cos(angle);
        float s = sin(angle);
        samplePoint = vInstanceCenterTargetTopLeft + mat2(c, s, -s, c) * delta;
    } else if (mode == 3) {
        float scale = 1.0 + coverage * strength * radiusFactor;
        samplePoint = vInstanceCenterTargetTopLeft + (fragPoint - vInstanceCenterTargetTopLeft) * scale;
    } else if (mode == 4) {
        float scale = max(0.15, 1.0 - coverage * strength * radiusFactor);
        samplePoint = vInstanceCenterTargetTopLeft + (fragPoint - vInstanceCenterTargetTopLeft) * scale;
    } else {
        float displacementPx = coverage * strength * vInstanceSize * radiusFactor;
        samplePoint = fragPoint - dir * displacementPx;
    }

    vec4 displacedStraight = liquifySampleStraight(samplePoint);
    float mask = coverage * strength;
    return filterMixPremul(canvasPremul, displacedStraight, mask);
}

vec3 applyDarkenMix(vec3 paintColor, vec3 canvasColor, float darkenAmount, float mixAmount, float coverage) {
    float value = max(canvasColor.r, max(canvasColor.g, canvasColor.b));
    float darken = clamp(darkenAmount * (1.0 - value) * coverage, 0.0, 1.0);
    vec3 darkened = paintColor * (1.0 - darken);
    float mixFactor = clamp(mixAmount * coverage, 0.0, 1.0);
    return mix(darkened, canvasColor, mixFactor);
}

void main()
{
#if BRUSH_SOFT_SEGMENT
    float segmentAlphaOut = softSegmentCoverage();
    if (segmentAlphaOut <= 0.0) {
        discard;
    }
    FragColor = vec4(segmentAlphaOut, 0.0, 0.0, 0.0);
    return;
#endif

    float coverage = 0.0;
    vec3 sourceTipColor = vec3(0.0);
    bool useSourceTipColor = false;

    vec2 uv = vOffset;
    uv *= mix(vec2(1.0), vec2(-1.0), vec2(vFlipH, vFlipV));

    float threshold = bufferUniformSharpnessThreshold / 100.0;
    float hardness = activeHardness();
    float softness = activeSoftness();

    if (uUseTextureArray && uLayerCount > 0) {
        vec3 uvw = vec3(uv + 0.5, vLayerIndex);
        vec4 texColor = texture(uBrushTipArray, uvw);
        bool sourceColorTip =
            uTipColorMode == 1 && uBrushTipChannels > 1;
        float rawAlpha = sourceColorTip
            ? (uBrushTipChannels >= 4 ? texColor.a : 1.0)
            : texColor.r * texColor.a;
        if (sourceColorTip) {
            sourceTipColor = texColor.rgb;
            useSourceTipColor = true;
        }
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
        }
        float gamma = 2.0 - hardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        if (softness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), softness);
        }
    } else if (uUseTexture) {
        vec4 texColor = texture(uBrushTip, uv + 0.5);
        bool sourceColorTip =
            uTipColorMode == 1 && uBrushTipChannels > 1;
        float rawAlpha = sourceColorTip
            ? (uBrushTipChannels >= 4 ? texColor.a : 1.0)
            : texColor.r * texColor.a;
        if (sourceColorTip) {
            sourceTipColor = texColor.rgb;
            useSourceTipColor = true;
        }
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            if (bufferUniformAntiAliasing > 0.01) {
                float aaWidth = bufferUniformAntiAliasing * 0.1;
                float lower = threshold - aaWidth * 0.5;
                float upper = threshold + aaWidth * 0.5;
                rawAlpha = smoothstep(lower, upper, rawAlpha);
            } else {
                rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
            }
        }
        float gamma = 2.0 - hardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        float effectiveSoftness = softness;
        if (effectiveSoftness <= 0.0 && bufferUniformAntiAliasing > 0.0) {
             effectiveSoftness = bufferUniformAntiAliasing * 0.05;
        }
        if (effectiveSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), effectiveSoftness);
        }
    } else {
        coverage = shapeCoverage(uv);
    }

    if (coverage <= 0.0) {
        discard;
    }

    float density = clamp(bufferUniformTipShape0.z, 0.0, 1.0);
    float randomness = clamp(bufferUniformTipShape0.w, 0.0, 1.0);
    if (randomness > 0.001 || density < 0.999) {
        float noiseValue = dabNoise(uv, vDabSeed);
        float grainMask = smoothstep(1.0 - density, 1.0, noiseValue);
        if (grainMask <= 0.001) {
            discard;
        }
        float dryGrain = mix(1.0, grainMask, 0.65 + randomness * 0.35);
        coverage *= mix(1.0, dryGrain, max(randomness, 1.0 - density));
    }

    if (uMaskingEnabled && coverage > 0.0) {
        float maskValue = 1.0;
        vec2 maskUV = vMaskOffset;
        maskUV *= mix(vec2(1.0), vec2(-1.0), step(vec2(0.5), vMaskMirror));

        if (uMaskUseTextureArray && uMaskLayerCount > 0) {
            vec3 maskUVW = vec3(maskUV + 0.5, vMaskLayerIndex);
            vec4 maskColor = texture(uMaskBrushTipArray, maskUVW);
            maskValue = maskColor.r * maskColor.a;
        } else if (uMaskUseTexture) {
            vec4 maskColor = texture(uMaskBrushTip, maskUV + 0.5);
            maskValue = maskColor.r * maskColor.a;
        }
        maskValue *= clamp(vMaskOpacityFlow.x * vMaskOpacityFlow.y, 0.0, 1.0);

        if (uMaskCompositeOp == 0) {
            coverage *= maskValue;
        } else if (uMaskCompositeOp == 1) {
            coverage = max(0.0, coverage - maskValue);
        } else if (uMaskCompositeOp == 2) {
            coverage = min(coverage, maskValue);
        }
    }

    coverage *= vFlow * vOpacity;

    if (coverage <= 0.0) {
        discard;
    }

    vec3 paintColor = useSourceTipColor ? sourceTipColor : vPaintColor.rgb;

    #if BRUSH_OUTPUT_COLOR
        #if BRUSH_TOOL == 2 || BRUSH_TOOL == 3
    paintColor = vec3(0.0);
        #else
    paintColor = srgbToLinear(paintColor);
        #endif
        #if BRUSH_SAMPLES_CANVAS
    vec3 canvasFallback = paintColor;
            #if BRUSH_TOOL == 2
    canvasFallback = vec3(0.0);
            #endif
    vec4 canvasPremul = sampleCanvasPremul(gl_FragCoord.xy * uCanvasTexelSize);
    vec3 canvasColor = unpremulOr(
        canvasPremul,
        canvasFallback);
            #if BRUSH_TOOL == 1
    bool smudgeHasResult = true;
    vec4 smudgeResult = applySmudgeMode(paintColor, canvasPremul, coverage, smudgeHasResult);
    float smudgeColorDelta = max(
        max(abs(smudgeResult.r - canvasColor.r), abs(smudgeResult.g - canvasColor.g)),
        abs(smudgeResult.b - canvasColor.b));
    float smudgeColorInjection = clamp(vSmudgeRadiusBlend.y, 0.0, 1.0) * clamp(vPaintColor.a, 0.0, 1.0);
    float smudgeLocalDelta =
        localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a);
    if (!smudgeHasResult ||
        (smudgeColorInjection <= 1e-5 &&
        max(smudgeColorDelta, abs(smudgeResult.a - canvasPremul.a)) <= 1e-5 &&
        smudgeLocalDelta <= 0.002)) {
        coverage = 0.0;
    } else {
        emitFilterResult(filterMixPremul(canvasPremul, smudgeResult, coverage));
        return;
    }
            #elif BRUSH_TOOL == 2
    float blurStrength = clamp(vSmudgePickupLength.x, 0.0, 1.0);
    vec4 blurResult = applyBlurTool(canvasColor, canvasPremul.a);
    float blurMask = 0.0;
    if (uRealtimePreviewFast > 0.5) {
        blurMask = coverage * blurStrength;
    } else {
        float blurGateDelta =
            localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a);
        if (uCanvasStatePremulLinear != 0) {
            blurGateDelta = max(blurGateDelta, abs(blurResult.a - canvasPremul.a));
        }
        blurMask = coverage * blurStrength * smoothstep(
            0.002,
            0.08,
            blurGateDelta);
    }
    if (blurMask <= 0.0) {
        coverage = 0.0;
    } else {
        emitFilterResult(filterMixPremul(canvasPremul, blurResult, blurMask));
        return;
    }
            #elif BRUSH_TOOL == 3
    emitFilterResult(applyLiquify(canvasPremul, coverage));
    return;
            #endif
            #if BRUSH_TOOL != 2 && BRUSH_TOOL != 3
    paintColor = applyDarkenMix(
        paintColor,
        canvasColor,
        vMixDarken.y,
        vMixDarken.x,
        coverage);
            #endif
        #endif
    #endif

    float alphaOut;
    if (bufferUniformAccumulationMode == 1) {
        alphaOut = exp(coverage * activeSharpness()) - 1.0;
    } else {
        alphaOut = coverage;
    }

#if BRUSH_OUTPUT_FILTER
    discard;
#else
    if (BRUSH_OUTPUT_COLOR != 0) {
        vec3 premul = paintColor * alphaOut;
        FragColor = vec4(premul, alphaOut);
    } else {
        FragColor = vec4(alphaOut, 0.0, 0.0, 0.0);
    }
#endif
}
