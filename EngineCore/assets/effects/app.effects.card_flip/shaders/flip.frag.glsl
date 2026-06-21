#include <app/common.glsl>

in float v_backface;

void app_main() {
    vec4 src = texture(u_source, app_uv);

    if (v_backface > 0.5) {
        app_outColor = vec4(u_backColor.rgb, src.a * u_backColor.a);
    } else {
        app_outColor = src;
    }
}
