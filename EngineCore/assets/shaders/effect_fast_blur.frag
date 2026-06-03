#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSourceTexture;
uniform sampler2D uOriginalTexture;
uniform vec2 uTexelStep;
uniform float uRadius;
uniform float uRepeatEdgePixels;
uniform float uBlendOpacity;
uniform int uApplyBlendWithOriginal;
uniform mat4 uUvTransform;

const int kMaxRadius = 24;

vec2 transform_uv() {
    vec4 uv = uUvTransform * vec4(fragmentUv, 0.0, 1.0);
    return uv.xy;
}

vec4 sample_clamped_or_zero(sampler2D source, vec2 uv) {
    if (uRepeatEdgePixels > 0.5) {
        return texture(source, clamp(uv, vec2(0.0), vec2(1.0)));
    }
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return vec4(0.0);
    }
    return texture(source, uv);
}

vec4 blur_source(vec2 base_uv) {
    float radius = clamp(uRadius, 0.0, float(kMaxRadius));
    if (radius <= 0.0) {
        return sample_clamped_or_zero(uSourceTexture, base_uv);
    }

    int radius_i = int(ceil(radius));
    float sigma = max(radius * 0.5, 0.001);
    vec4 accum = vec4(0.0);
    float weight_sum = 0.0;
    for (int tap = -kMaxRadius; tap <= kMaxRadius; ++tap) {
        if (tap < -radius_i || tap > radius_i) {
            continue;
        }
        float offset = float(tap);
        float weight = exp(-0.5 * (offset * offset) / (sigma * sigma));
        accum += sample_clamped_or_zero(
            uSourceTexture,
            base_uv + uTexelStep * offset) * weight;
        weight_sum += weight;
    }
    if (weight_sum <= 0.0) {
        return sample_clamped_or_zero(uSourceTexture, base_uv);
    }
    return accum / weight_sum;
}

void main() {
    vec2 uv = transform_uv();
    vec4 blurred = blur_source(uv);
    if (uApplyBlendWithOriginal == 0) {
        FragColor = blurred;
        return;
    }

    vec4 original = sample_clamped_or_zero(uOriginalTexture, uv);
    FragColor = mix(original, blurred, clamp(uBlendOpacity, 0.0, 1.0));
}
