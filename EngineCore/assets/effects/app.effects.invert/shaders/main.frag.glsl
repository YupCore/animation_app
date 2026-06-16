#include <app/common.glsl>

void app_main() {
    vec4 src = texture(u_source, app_uv);
    vec3 inverted = vec3(1.0) - src.rgb;
    app_outColor = vec4(mix(src.rgb, inverted, u_amount), src.a);
}
