#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uTipTexture;
uniform sampler2DArray uTipTextureArray;
uniform sampler2D uUnderlay;
uniform vec2 uUnderlaySize;
uniform int uUseUnderlay;
uniform vec2 uCenter;
uniform float uSize;
uniform float uAspect;
uniform float uRotation;
uniform int uTipMode;
uniform float uLayerIndex;

float sampleTipAlpha(vec2 uv) {
    if (uTipMode == 1) {
        vec4 texColor = texture(uTipTexture, uv);
        return texColor.r * texColor.a;
    }
    if (uTipMode == 2) {
        vec4 texColor = texture(uTipTextureArray, vec3(uv, uLayerIndex));
        return texColor.r * texColor.a;
    }
    return 0.0;
}

float textureMask(vec2 uv) {
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) {
        return 0.0;
    }
    return sampleTipAlpha(uv);
}

float circleOutline(vec2 local) {
    float radius = length(local);
    float halfLine = 0.5 / max(uSize, 1.0);
    float aa = 0.75 / max(uSize, 1.0);
    return 1.0 - smoothstep(halfLine, halfLine + aa, abs(radius - 0.5));
}

vec3 cursorColorForUnderlay() {
    if (uUseUnderlay == 0 || uUnderlaySize.x <= 0.0 || uUnderlaySize.y <= 0.0) {
        return vec3(0.0);
    }
    vec2 underlayUv = clamp(
        gl_FragCoord.xy / uUnderlaySize,
        vec2(0.0),
        vec2(1.0));
    vec3 underlay = texture(uUnderlay, underlayUv).rgb;
    float luma = dot(underlay, vec3(0.2126, 0.7152, 0.0722));
    return luma > 0.45 ? vec3(0.0) : vec3(1.0);
}

void main() {
    vec2 delta = gl_FragCoord.xy - uCenter;

    float c = cos(-uRotation);
    float s = sin(-uRotation);
    mat2 inverseRotation = mat2(c, s, -s, c);
    vec2 unrotated = inverseRotation * delta;
    vec2 local = vec2(
        unrotated.x / max(uSize, 1.0),
        unrotated.y / max(uSize * uAspect, 1.0));

    vec2 tipUv = local + vec2(0.5);
    float cursor = uTipMode == 0
        ? circleOutline(local)
        : textureMask(tipUv);
    if (cursor <= 0.001) {
        discard;
    }

    FragColor = vec4(cursorColorForUnderlay(), cursor);
}
