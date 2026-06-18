#include <app/common.glsl>

void app_main() {
    app_outColor = texture(u_source, app_uv);
}
