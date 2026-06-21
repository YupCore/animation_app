#include <app/common.glsl>

void app_main() {
    vec4 src = texture(u_source, app_uv);
    app_outColor = src;
}
