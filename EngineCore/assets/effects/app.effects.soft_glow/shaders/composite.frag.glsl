#include <app/common.glsl>

void app_main() {
    vec4 src = texture(u_source, app_uv);
    vec4 glow = texture(u_glow, app_uv);
    vec3 rgb = clamp(src.rgb + glow.rgb * u_intensity, 0.0, 1.0);
    float alpha = clamp(max(src.a, glow.a * u_intensity), 0.0, 1.0);
    app_outColor = vec4(rgb, alpha);
}
