#include <app/common.glsl>

void app_main() {
    vec4 source = texture(u_source, app_uv);
    app_outColor = source * vec4(
        u_multiplyR,
        u_multiplyG,
        u_multiplyB,
        u_multiplyA);
}
