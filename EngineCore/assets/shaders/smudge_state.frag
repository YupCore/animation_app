#version 300 es
precision highp float;

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uPreviousSmudgeState;
uniform sampler2D uCanvasState;
uniform vec2 uCanvasTexelSize;
uniform vec2 uStampCenter;
uniform float uStampSize;
uniform float uSmudgeLength;
uniform float uSmudgeRadius;
uniform float uSmudgeTransparency;
uniform int uBucketIndex;

vec4 sampleCanvasStraight(vec2 uv) {
    vec4 c = texture(uCanvasState, uv);
    if (c.a <= 1e-5) {
        return vec4(0.0);
    }
    return vec4(c.rgb / c.a, c.a);
}

vec2 canvasUvFromPoint(vec2 point) {
    return vec2(point.x * uCanvasTexelSize.x, 1.0 - point.y * uCanvasTexelSize.y);
}

void main() {
    vec2 bucketUv = vec2((floor(gl_FragCoord.x) + 0.5) / 256.0, 0.5);
    vec4 previous = texture(uPreviousSmudgeState, bucketUv);
    float previousAlpha = abs(previous.a);
    if (int(floor(gl_FragCoord.x)) != uBucketIndex) {
        FragColor = previous;
        return;
    }

    vec2 centerUv = canvasUvFromPoint(uStampCenter);
    float radiusPx = max(0.0, uSmudgeRadius) * uStampSize * 0.5;
    vec2 radiusUv = radiusPx * uCanvasTexelSize;

    vec4 sampled = sampleCanvasStraight(centerUv);
    sampled += sampleCanvasStraight(centerUv + vec2(radiusUv.x, 0.0));
    sampled += sampleCanvasStraight(centerUv - vec2(radiusUv.x, 0.0));
    sampled += sampleCanvasStraight(centerUv + vec2(0.0, radiusUv.y));
    sampled += sampleCanvasStraight(centerUv - vec2(0.0, radiusUv.y));
    sampled *= 0.2;

    if ((uSmudgeTransparency > 0.0 && sampled.a < uSmudgeTransparency) ||
        (uSmudgeTransparency < 0.0 && sampled.a > -uSmudgeTransparency)) {
        FragColor = vec4(previous.rgb, -max(previousAlpha, 0.0001));
        return;
    }

    float retention = clamp(uSmudgeLength, 0.0, 1.0);
    if (previousAlpha <= 0.0001) {
        retention = 0.0;
    }
    FragColor = vec4(mix(sampled.rgb, previous.rgb, retention),
                     clamp(mix(sampled.a, previousAlpha, retention), 0.0, 1.0));
}
