#include <app/common.glsl>
#include <app/noise.glsl>
#include <app/edge_detect.glsl>

void app_main() {
    vec2 uv = app_uv;
    vec2 texel = app_sourceTextureTexelSize;

    vec2 ga = sobelAlpha(u_source, uv, texel);
    vec2 gl = sobelLuminance(u_source, uv, texel);

    vec2 g;
    if (u_edgeMode == 0) {
        g = ga;
    } else if (u_edgeMode == 1) {
        g = gl;
    } else {
        g = (length(ga) >= length(gl)) ? ga : gl;
    }

    float safeSensitivity = max(u_sensitivity, 1e-4);
    float edgeWeight = smoothstep(safeSensitivity * 0.5,
                                  safeSensitivity * 2.0, length(g));

    vec2 nuv = uv * u_scale + app_timeSeconds * u_speed * vec2(0.07, 0.13);
    vec2 noise = fbm2(nuv) * 2.0 - 1.0;

    vec2 offset = noise * edgeWeight * u_amount * 16.0 * texel;
    app_outColor = texture(u_source, clamp(uv + offset, 0.0, 1.0));
}
