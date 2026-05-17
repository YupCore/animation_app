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
    float bufferUniformDarken;
    float bufferUniformMix;
    float bufferUniformAntiAliasing;
    vec3 bufferUniformHSVShift;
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
flat in vec2 vSmudgeAlphaBucket;
flat in float vInstanceSize;
flat in vec2 vInstanceCenter;

flat in vec2 vSegmentStart;
flat in vec2 vSegmentEnd;
flat in float vSegmentStartSize;
flat in float vSegmentEndSize;
flat in vec2 vSegmentStartOpacityFlow;
flat in vec2 vSegmentEndOpacityFlow;

out vec4 FragColor;

uniform sampler2D uBrushTip;
uniform sampler2DArray uBrushTipArray;
uniform bool uUseTexture;
uniform bool uUseTextureArray;
uniform int uLayerCount;

uniform bool uMaskingEnabled;
uniform sampler2D uMaskBrushTip;
uniform sampler2DArray uMaskBrushTipArray;
uniform bool uMaskUseTexture;
uniform bool uMaskUseTextureArray;
uniform int uMaskLayerCount;
uniform int uMaskCompositeOp;
uniform sampler2D uCanvasState;
uniform sampler2D uSmudgeState;
uniform int uBrushType;
uniform int uSmudgeMode;
uniform bool uScratchStoresColor;
uniform bool uSamplesCanvasColor;
uniform vec2 uCanvasTexelSize;

#ifndef BRUSH_STATIC
#define BRUSH_STATIC 0
#endif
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

    float hardness = clamp(bufferUniformHardness, 0.0, 1.0);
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

    float hardness = clamp(bufferUniformHardness, 0.0, 1.0);
    float innerRadius = mix(0.0, 0.95, hardness * hardness);
    float outerRadius = 1.0 + aa;
    float coverage = 1.0 - smoothstep(innerRadius, outerRadius, edgeMetric);
    vec2 opacityFlow = mix(vSegmentStartOpacityFlow, vSegmentEndOpacityFlow, h);
    return clamp(coverage * opacityFlow.x * opacityFlow.y, 0.0, 1.0);
}

vec2 canvasUvFromPoint(vec2 point) {
    return vec2(point.x * uCanvasTexelSize.x, 1.0 - point.y * uCanvasTexelSize.y);
}

vec2 canvasVectorFromStroke(vec2 vector) {
    return vec2(vector.x, -vector.y);
}

vec4 fetchCanvasPremul(ivec2 pixel) {
    ivec2 canvasSize = textureSize(uCanvasState, 0);
    ivec2 p = clamp(pixel, ivec2(0), canvasSize - ivec2(1));
    vec4 c = texelFetch(uCanvasState, p, 0);
    if (c.a <= 1e-6) {
        return vec4(0.0);
    }
    return vec4(c.rgb * c.a, c.a);
}

vec4 sampleCanvasPremulLinear(vec2 uv) {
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
    return pow(clamp(c, 0.0, 1.0), vec3(2.2));
}

vec3 linearToSrgb(vec3 c) {
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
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

vec4 encodeFilterResult(vec4 resultPremul) {
    float outAlpha = clamp(resultPremul.a, 0.0, 1.0);
    vec3 outRgb = outAlpha <= 1e-6
        ? vec3(0.0)
        : clamp(resultPremul.rgb / outAlpha, 0.0, 1.0);
    return vec4(outRgb, -(outAlpha + 1e-6));
}

vec4 filterMixPremul(vec4 dstPremul, vec4 filteredStraight, float mask) {
    float t = clamp(mask * bufferUniformStrokeOpacity, 0.0, 1.0);
    vec4 filteredPremul = vec4(filteredStraight.rgb * filteredStraight.a, filteredStraight.a);
    return mix(dstPremul, filteredPremul, t);
}

vec3 sampleSmearColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir, vec3 fallback) {
    vec2 dir = canvasVectorFromStroke(strokeDir);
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

vec3 sampleDullColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir, vec3 fallback) {
    vec2 dir = canvasVectorFromStroke(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize * 0.25;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 baseUv = canvasUvFromPoint(vInstanceCenter) - dir * sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

    vec4 sum = sampleCanvasPremulLinear(baseUv);
    sum += sampleCanvasPremulLinear(baseUv + perp * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv - perp * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv + dir * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv - dir * radiusUv);
    sum += sampleCanvasPremulLinear(baseUv + (perp + dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (perp - dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (-perp + dir) * radiusUv * 0.7071);
    sum += sampleCanvasPremulLinear(baseUv + (-perp - dir) * radiusUv * 0.7071);
    return unpremulOr(sum / 9.0, fallback);
}

vec3 sampleBlenderColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir, vec3 fallback) {
    vec2 dir = canvasVectorFromStroke(strokeDir);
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
    vec2 centerUv = canvasUvFromPoint(vInstanceCenter);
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
    vec2 dir = canvasVectorFromStroke(strokeDir);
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
    return sum / 15.0;
}

vec4 sampleDullPremul(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = canvasVectorFromStroke(strokeDir);
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize * 0.25;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 baseUv = canvasUvFromPoint(vInstanceCenter) - dir * sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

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

vec4 sampleBlenderPremul(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = canvasVectorFromStroke(strokeDir);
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

    return sum / 8.5;
}

vec4 sampleKritaDullPremul(vec2 texelSize, float radiusFactor) {
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 centerUv = canvasUvFromPoint(vInstanceCenter);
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

vec4 applySmudgeMode(vec3 paintColor, vec4 canvasPremul, float coverage) {
    float pickup = clamp(vSmudgePickupLength.x, 0.0, 1.0);
    float lengthFactor = clamp(vSmudgePickupLength.y, 0.0, 1.0);
    float radiusFactor = clamp(vSmudgeRadiusBlend.x, 0.0, 1.0);
    float colorRate = clamp(vSmudgeRadiusBlend.y, 0.0, 1.0);
    float brushAlpha = clamp(vPaintColor.a, 0.0, 1.0);
    vec3 canvasColor = unpremulOr(canvasPremul, vec3(0.0));
    float canvasAlpha = canvasPremul.a;

#if BRUSH_STATIC
    #if BRUSH_SMUDGE_MODE == 3
        vec2 srcUv = gl_FragCoord.xy * uCanvasTexelSize + canvasVectorFromStroke(vPreviousDabOffset) * uCanvasTexelSize;
        vec4 smearedPremul = sampleCanvasPremul(srcUv);
        vec3 smeared = unpremulOr(smearedPremul, canvasColor);
        vec3 smudged = mix(canvasColor, smeared, pickup);
        float smudgedAlpha = mix(canvasAlpha, smearedPremul.a, pickup);
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    #elif BRUSH_SMUDGE_MODE == 4
        vec4 dullPremul = sampleKritaDullPremul(uCanvasTexelSize, radiusFactor);
        vec3 dull = unpremulOr(dullPremul, canvasColor);
        vec3 smudged = mix(canvasColor, dull, clamp(pickup * 0.8, 0.0, 1.0));
        float smudgedAlpha = mix(canvasAlpha, dullPremul.a, clamp(pickup * 0.8, 0.0, 1.0));
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    #elif BRUSH_SMUDGE_MODE == 5
        float bucketX = (clamp(round(vSmudgeAlphaBucket.y), 0.0, 255.0) + 0.5) / 256.0;
        vec4 bucket = texture(uSmudgeState, vec2(bucketX, 0.5));
        if (bucket.a < 0.0) {
            return vec4(1.0, 0.0, 0.0, 0.0);
        }
        float smudgeFactor = pickup;
        float brushFactor = (1.0 - smudgeFactor) * brushAlpha;
        float alphaScale = clamp(brushFactor + smudgeFactor * bucket.a, 0.0, 1.0);
        if (alphaScale <= 1e-5) {
            return vec4(1.0, 0.0, 0.0, 0.0);
        }
        vec3 mixed = (smudgeFactor * bucket.rgb + brushFactor * paintColor) / alphaScale;
        return vec4(clamp(mixed, 0.0, 1.0), alphaScale);
    #else
    vec4 sampledPremul;
        #if BRUSH_SMUDGE_MODE == 1
        sampledPremul = sampleDullPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
        #elif BRUSH_SMUDGE_MODE == 2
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
#else
    if (uSmudgeMode == 3) {
        vec2 srcUv = gl_FragCoord.xy * uCanvasTexelSize + canvasVectorFromStroke(vPreviousDabOffset) * uCanvasTexelSize;
        vec4 smearedPremul = sampleCanvasPremul(srcUv);
        vec3 smeared = unpremulOr(smearedPremul, canvasColor);
        vec3 smudged = mix(canvasColor, smeared, pickup);
        float smudgedAlpha = mix(canvasAlpha, smearedPremul.a, pickup);
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    }

    if (uSmudgeMode == 4) {
        vec4 dullPremul = sampleKritaDullPremul(uCanvasTexelSize, radiusFactor);
        vec3 dull = unpremulOr(dullPremul, canvasColor);
        vec3 smudged = mix(canvasColor, dull, clamp(pickup * 0.8, 0.0, 1.0));
        float smudgedAlpha = mix(canvasAlpha, dullPremul.a, clamp(pickup * 0.8, 0.0, 1.0));
        float colorT = colorRate * colorRate * brushAlpha;
        return vec4(mix(smudged, paintColor, colorT), mix(smudgedAlpha, brushAlpha, colorT));
    }

    if (uSmudgeMode == 5) {
        float bucketX = (clamp(round(vSmudgeAlphaBucket.y), 0.0, 255.0) + 0.5) / 256.0;
        vec4 bucket = texture(uSmudgeState, vec2(bucketX, 0.5));
        if (bucket.a < 0.0) {
            return vec4(1.0, 0.0, 0.0, 0.0);
        }
        float smudgeFactor = pickup;
        float brushFactor = (1.0 - smudgeFactor) * brushAlpha;
        float alphaScale = clamp(brushFactor + smudgeFactor * bucket.a, 0.0, 1.0);
        if (alphaScale <= 1e-5) {
            return vec4(1.0, 0.0, 0.0, 0.0);
        }
        vec3 mixed = (smudgeFactor * bucket.rgb + brushFactor * paintColor) / alphaScale;
        return vec4(clamp(mixed, 0.0, 1.0), alphaScale);
    }

    vec4 sampledPremul;
    if (uSmudgeMode == 1) {
        sampledPremul = sampleDullPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
    } else if (uSmudgeMode == 2) {
        sampledPremul = sampleBlenderPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
    } else {
        sampledPremul = sampleSmearPremul(
            uCanvasTexelSize,
            lengthFactor,
            radiusFactor,
            vStrokeDirection);
    }
    vec3 sampled = unpremulOr(sampledPremul, canvasColor);

    float smudgeStrength = pickup;
    if (uSmudgeMode == 2) {
        smudgeStrength *= 0.9;
    }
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

    vec2 uv = vOffset;
    uv *= mix(vec2(1.0), vec2(-1.0), vec2(vFlipH, vFlipV));

    float threshold = bufferUniformSharpnessThreshold / 100.0;

    if (uUseTextureArray && uLayerCount > 0) {
        vec3 uvw = vec3(uv + 0.5, vLayerIndex);
        vec4 texColor = texture(uBrushTipArray, uvw);
        float rawAlpha = texColor.r * texColor.a;
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
        }
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        if (bufferUniformSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), bufferUniformSoftness);
        }
    } else if (uUseTexture) {
        vec4 texColor = texture(uBrushTip, uv + 0.5);
        float rawAlpha = texColor.r * texColor.a;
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
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        float effectiveSoftness = bufferUniformSoftness;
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
        maskUV *= mix(vec2(1.0), vec2(-1.0), vec2(vFlipH, vFlipV));

        if (uMaskUseTextureArray && uMaskLayerCount > 0) {
            vec3 maskUVW = vec3(maskUV + 0.5, vMaskLayerIndex);
            vec4 maskColor = texture(uMaskBrushTipArray, maskUVW);
            maskValue = maskColor.r * maskColor.a;
        } else if (uMaskUseTexture) {
            vec4 maskColor = texture(uMaskBrushTip, maskUV + 0.5);
            maskValue = maskColor.r * maskColor.a;
        }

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

    vec3 paintColor = vPaintColor.rgb;

#if BRUSH_STATIC
    #if BRUSH_OUTPUT_COLOR
        #if BRUSH_TOOL == 2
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
    vec4 smudgeResult = applySmudgeMode(paintColor, canvasPremul, coverage);
    float smudgeColorDelta = max(
        max(abs(smudgeResult.r - canvasColor.r), abs(smudgeResult.g - canvasColor.g)),
        abs(smudgeResult.b - canvasColor.b));
    float smudgeColorInjection = clamp(vSmudgeRadiusBlend.y, 0.0, 1.0) * clamp(vPaintColor.a, 0.0, 1.0);
    float smudgeLocalDelta = localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a);
    if (smudgeColorInjection <= 1e-5 &&
        max(smudgeColorDelta, abs(smudgeResult.a - canvasPremul.a)) <= 1e-5 &&
        smudgeLocalDelta <= 0.002) {
        coverage = 0.0;
    } else {
        FragColor = encodeFilterResult(filterMixPremul(canvasPremul, smudgeResult, coverage));
        return;
    }
            #elif BRUSH_TOOL == 2
    float blurStrength = clamp(vSmudgePickupLength.x, 0.0, 1.0);
    vec4 blurResult = applyBlurTool(canvasColor, canvasPremul.a);
    float blurMask = coverage * blurStrength * smoothstep(
        0.002,
        0.08,
        localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a));
    if (blurMask <= 0.0) {
        coverage = 0.0;
    } else {
        FragColor = encodeFilterResult(filterMixPremul(canvasPremul, blurResult, blurMask));
        return;
    }
            #endif
            #if BRUSH_TOOL != 2
    paintColor = applyDarkenMix(
        paintColor,
        canvasColor,
        vMixDarken.y,
        vMixDarken.x,
        coverage);
            #endif
        #endif
    #endif
#else
    if (uSamplesCanvasColor) {
        vec4 canvasPremul = sampleCanvasPremul(gl_FragCoord.xy * uCanvasTexelSize);
        vec3 canvasColor = unpremulOr(
            canvasPremul,
            uBrushType == 3 ? vec3(0.0) : paintColor);

        if (uBrushType == 2) {
            vec4 smudgeResult = applySmudgeMode(paintColor, canvasPremul, coverage);
            float smudgeColorDelta = max(
                max(abs(smudgeResult.r - canvasColor.r), abs(smudgeResult.g - canvasColor.g)),
                abs(smudgeResult.b - canvasColor.b));
            float smudgeColorInjection = clamp(vSmudgeRadiusBlend.y, 0.0, 1.0) * clamp(vPaintColor.a, 0.0, 1.0);
            float smudgeLocalDelta = localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a);
            if (smudgeColorInjection <= 1e-5 &&
                max(smudgeColorDelta, abs(smudgeResult.a - canvasPremul.a)) <= 1e-5 &&
                smudgeLocalDelta <= 0.002) {
                coverage = 0.0;
            } else {
                FragColor = encodeFilterResult(filterMixPremul(canvasPremul, smudgeResult, coverage));
                return;
            }
        } else if (uBrushType == 3) {
            float blurStrength = clamp(vSmudgePickupLength.x, 0.0, 1.0);
            vec4 blurResult = applyBlurTool(canvasColor, canvasPremul.a);
            float blurMask = coverage * blurStrength * smoothstep(
                0.002,
                0.08,
                localBlurDelta(uCanvasTexelSize, canvasColor, canvasPremul.a));
            if (blurMask <= 0.0) {
                coverage = 0.0;
            } else {
                FragColor = encodeFilterResult(filterMixPremul(canvasPremul, blurResult, blurMask));
                return;
            }
        }

        if (uBrushType != 3) {
        paintColor = applyDarkenMix(
            paintColor,
            canvasColor,
            vMixDarken.y,
            vMixDarken.x,
            coverage);
        }
    }
#endif

    float alphaOut;
    if (bufferUniformAccumulationMode == 1) {
        alphaOut = exp(coverage * bufferUniformSharpness) - 1.0;
    } else {
        alphaOut = coverage;
    }

    if (
#if BRUSH_STATIC
        BRUSH_OUTPUT_COLOR != 0
#else
        uScratchStoresColor
#endif
    ) {
        vec3 premul = paintColor * alphaOut;
        FragColor = vec4(premul, alphaOut);
    } else {
        FragColor = vec4(alphaOut, 0.0, 0.0, 0.0);
    }
}
