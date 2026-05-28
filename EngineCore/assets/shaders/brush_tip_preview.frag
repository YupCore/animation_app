#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uTipTexture;
uniform sampler2DArray uTipTextureArray;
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

float circleHalo(vec2 local) {
    float radius = length(local);
    float halfLine = 2.4 / max(uSize, 1.0);
    float aa = 1.0 / max(uSize, 1.0);
    return 1.0 - smoothstep(halfLine, halfLine + aa, abs(radius - 0.5));
}

float textureHalo(vec2 uv, vec2 localPixel) {
    float halo = textureMask(uv);
    halo = max(halo, textureMask(uv + vec2(localPixel.x, 0.0)));
    halo = max(halo, textureMask(uv - vec2(localPixel.x, 0.0)));
    halo = max(halo, textureMask(uv + vec2(0.0, localPixel.y)));
    halo = max(halo, textureMask(uv - vec2(0.0, localPixel.y)));
    halo = max(halo, textureMask(uv + localPixel));
    halo = max(halo, textureMask(uv - localPixel));
    halo = max(halo, textureMask(uv + vec2(localPixel.x, -localPixel.y)));
    halo = max(halo, textureMask(uv + vec2(-localPixel.x, localPixel.y)));
    return halo;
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
    vec2 localPixel = vec2(
        1.5 / max(uSize, 1.0),
        1.5 / max(uSize * uAspect, 1.0));
    float cursor = uTipMode == 0
        ? circleOutline(local)
        : textureMask(tipUv);
    float halo = uTipMode == 0
        ? circleHalo(local)
        : textureHalo(tipUv, localPixel);
    float haloOnly = max(halo - cursor, 0.0);
    if (cursor <= 0.001 && haloOnly <= 0.001) {
        discard;
    }

    vec3 cursorColor = cursor > 0.001 ? vec3(1.0) : vec3(0.0);
    float alpha = cursor > 0.001 ? cursor : haloOnly * 0.85;
    FragColor = vec4(cursorColor, alpha);
}
