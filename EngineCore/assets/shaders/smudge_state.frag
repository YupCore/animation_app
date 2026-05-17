#version 330

in vec2 fragmentUv;
layout(location = 0) out vec4 SmudgeColor;
layout(location = 1) out float SmudgeValid;

uniform sampler2D uPreviousSmudgeState;
uniform sampler2D uPreviousSmudgeStateValid;
uniform sampler2D uCanvasState;
uniform vec2 uCanvasTexelSize;
uniform vec2 uStampCenter;
uniform float uStampSize;
uniform float uSmudgeLength;
uniform float uSmudgeRadius;
uniform float uSmudgeTransparency;
uniform int uBucketIndex;

vec4 fetchCanvasPremul(ivec2 pixel) {
    ivec2 canvasSize = textureSize(uCanvasState, 0);
    ivec2 p = clamp(pixel, ivec2(0), canvasSize - ivec2(1));
    vec4 c = texelFetch(uCanvasState, p, 0);
    if (c.a <= 1e-5) {
        return vec4(0.0);
    }
    return vec4(c.rgb * c.a, c.a);
}

vec4 sampleCanvasPremul(vec2 uv) {
    ivec2 canvasSize = textureSize(uCanvasState, 0);
    vec2 pixel = uv * vec2(canvasSize) - vec2(0.5);
    ivec2 base = ivec2(floor(pixel));
    vec2 t = fract(pixel);
    vec4 row0 = mix(fetchCanvasPremul(base), fetchCanvasPremul(base + ivec2(1, 0)), t.x);
    vec4 row1 = mix(fetchCanvasPremul(base + ivec2(0, 1)), fetchCanvasPremul(base + ivec2(1, 1)), t.x);
    return mix(row0, row1, t.y);
}

vec2 canvasUvFromPoint(vec2 point) {
    return vec2(point.x * uCanvasTexelSize.x, 1.0 - point.y * uCanvasTexelSize.y);
}

void main() {
    vec2 bucketUv = vec2((floor(gl_FragCoord.x) + 0.5) / 256.0, 0.5);
    vec4 previous = texture(uPreviousSmudgeState, bucketUv);
    float previousValid = texture(uPreviousSmudgeStateValid, bucketUv).r;
    float previousAlpha = previous.a;
    if (int(floor(gl_FragCoord.x)) != uBucketIndex) {
        SmudgeColor = previous;
        SmudgeValid = previousValid;
        return;
    }

    vec2 centerUv = canvasUvFromPoint(uStampCenter);
    float radiusPx = max(0.0, uSmudgeRadius) * uStampSize * 0.5;
    vec2 radiusUv = radiusPx * uCanvasTexelSize;

    vec4 sampled = sampleCanvasPremul(centerUv);
    sampled += sampleCanvasPremul(centerUv + vec2(radiusUv.x, 0.0));
    sampled += sampleCanvasPremul(centerUv - vec2(radiusUv.x, 0.0));
    sampled += sampleCanvasPremul(centerUv + vec2(0.0, radiusUv.y));
    sampled += sampleCanvasPremul(centerUv - vec2(0.0, radiusUv.y));
    sampled *= 0.2;

    if ((uSmudgeTransparency > 0.0 && sampled.a < uSmudgeTransparency) ||
        (uSmudgeTransparency < 0.0 && sampled.a > -uSmudgeTransparency)) {
        SmudgeColor = previous;
        SmudgeValid = 0.0;
        return;
    }

    float retention = clamp(uSmudgeLength, 0.0, 1.0);
    if (previousValid < 0.5 || previousAlpha <= 0.0001) {
        retention = 0.0;
    }
    SmudgeColor = vec4(mix(sampled.rgb, previous.rgb, retention),
                       clamp(mix(sampled.a, previousAlpha, retention), 0.0, 1.0));
    SmudgeValid = sampled.a > 0.0001 || previousValid >= 0.5 ? 1.0 : 0.0;
}
