#include <app/common.glsl>

void app_main() {
    vec2 uv = app_uv;
    vec2 center = vec2(0.5);
    vec2 dir = uv - center;
    float dist = length(dir);
    vec2 normDir = dist > 0.001 ? dir / dist : vec2(0.0);

    vec2 offsetR, offsetB;
    if (u_mode == 0) {
        offsetR = normDir * u_strength;
        offsetB = -normDir * u_strength * 0.7;
    } else if (u_mode == 1) {
        offsetR = vec2(u_strength, 0.0);
        offsetB = vec2(-u_strength * 0.7, 0.0);
    } else {
        offsetR = vec2(0.0, u_strength);
        offsetB = vec2(0.0, -u_strength * 0.7);
    }

    float r = texture(u_source, uv + offsetR).r;
    float g = texture(u_source, uv).g;
    float b = texture(u_source, uv + offsetB).b;
    float a = texture(u_source, uv).a;

    app_outColor = vec4(r, g, b, a);
}
