#include <app/common.glsl>

in float v_shadow;

void app_main() {
    vec4 src = texture(u_source, app_uv);
    vec3 color = src.rgb;

    color *= 1.0 - v_shadow;

    float backsideTint = v_shadow * 0.6;
    color = mix(color, color * vec3(0.85, 0.82, 0.78), backsideTint);

    app_outColor = vec4(color, src.a);
}
