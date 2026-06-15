// Canvas-state sampling and target/top-left coordinate conversion helpers
// shared by brush.frag (and any future canvas-sampling brush shader).
// The brush stamps live in target/top-left pixel space, while the canvas
// texture is sampled in flipped UV space. These helpers encapsulate that
// conversion together with the premul/linear-aware texture fetch.

uniform sampler2D uCanvasState;
uniform vec2 uCanvasTexelSize;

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
    return texelFetch(uCanvasState, p, 0);
}

vec4 sampleCanvasPremul(vec2 uv) {
    return texture(uCanvasState, uv);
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
