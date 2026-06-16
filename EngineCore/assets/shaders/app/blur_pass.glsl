#include <app/common.glsl>

const int kAppBlurMaxRadius = 64;

vec4 app_blur_sample_source(sampler2D source, vec2 uv) {
    if (u_setting_repeatEdgePixels) {
        return texture(source, clamp(uv, vec2(0.0), vec2(1.0)));
    }
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return vec4(0.0);
    }
    return texture(source, uv);
}

vec4 app_blur_sample(vec2 uv) {
    float radius = clamp(u_setting_radius, 0.0, float(kAppBlurMaxRadius));
    if (radius <= 0.0) {
        return app_blur_sample_source(u_source, uv);
    }

    vec2 texture_size = vec2(textureSize(u_source, 0));
    vec2 texel_step = u_setting_direction / max(texture_size, vec2(1.0));
    int radius_i = int(ceil(radius));
    float sigma = max(radius * 0.5, 0.001);
    vec4 accum = vec4(0.0);
    float weight_sum = 0.0;

    for (int tap = -kAppBlurMaxRadius; tap <= kAppBlurMaxRadius; ++tap) {
        if (tap < -radius_i || tap > radius_i) {
            continue;
        }
        float offset = float(tap);
        float weight = exp(-0.5 * (offset * offset) / (sigma * sigma));
        accum += app_blur_sample_source(u_source, uv + texel_step * offset) * weight;
        weight_sum += weight;
    }

    if (weight_sum <= 0.0) {
        return app_blur_sample_source(u_source, uv);
    }
    return accum / weight_sum;
}

void app_main() {
    vec4 blurred = app_blur_sample(app_uv);
    if (!u_setting_applyBlend) {
        app_outColor = blurred;
        return;
    }

    vec4 original = app_blur_sample_source(u_original, app_uv);
    app_outColor = mix(original, blurred, clamp(u_setting_blendOpacity, 0.0, 1.0));
}
