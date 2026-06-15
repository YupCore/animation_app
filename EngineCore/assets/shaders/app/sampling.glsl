#ifndef APP_SAMPLING_GLSL
#define APP_SAMPLING_GLSL

// Canvas-state sampling and target/top-left coordinate conversion helpers
// shared by brush.frag (and any future canvas-sampling brush shader).
// The brush stamps live in target/top-left pixel space, while the canvas
// texture is sampled in flipped UV space. These helpers encapsulate that
// conversion together with the premul/linear-aware texture fetch.

uniform sampler2D uCanvasState;
uniform vec2 uCanvasTexelSize;
uniform int uCanvasStatePremulLinear;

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

vec4 sampleCanvasPremul(vec2 uv) {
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

vec4 sampleCanvasAtLayerPointPremul(vec2 point) {
    return sampleCanvasPremul(targetUvFromTopLeftPoint(point));
}

float localBlurDelta(vec2 texelSize, vec3 canvasColor, float canvasAlpha) {
    vec2 fragUv = gl_FragCoord.xy * texelSize;
    vec4 center = vec4(canvasColor * canvasAlpha, canvasAlpha);
    vec4 left = sampleCanvasPremul(fragUv + vec2(-texelSize.x, 0.0));
    vec4 right = sampleCanvasPremul(fragUv + vec2(texelSize.x, 0.0));
    vec4 up = sampleCanvasPremul(fragUv + vec2(0.0, texelSize.y));
    vec4 down = sampleCanvasPremul(fragUv + vec2(0.0, -texelSize.y));
    vec4 localMin = min(min(left, right), min(up, down));
    vec4 localMax = max(max(left, right), max(up, down));
    vec4 localSpan = max(abs(center - localMin), abs(localMax - center));
    return max(max(localSpan.r, localSpan.g), max(localSpan.b, localSpan.a));
}

#endif
