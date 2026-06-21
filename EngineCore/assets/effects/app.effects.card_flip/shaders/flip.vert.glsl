layout(location = 0) in vec2 a_positionUv;
layout(location = 1) in vec2 a_uv0;
out vec2 fragmentUv;
out float v_backface;

uniform float u_angle;
uniform bool u_autoRotate;
uniform float u_autoSpeed;
uniform float u_perspective;
uniform float app_timeSeconds;

void main() {
    vec2 centered = a_positionUv * 2.0 - 1.0;

    float angleRad = u_angle * 3.14159265 / 180.0;
    if (u_autoRotate) {
        angleRad += app_timeSeconds * u_autoSpeed * 3.14159265 / 180.0;
    }

    float c = cos(angleRad);
    float s = sin(angleRad);

    vec3 pos3d = vec3(centered, 0.0);
    float xr = pos3d.x * c;
    float zr = -pos3d.x * s;

    float w = 1.0 + zr * u_perspective * 0.3;

    vec2 projectedPos = vec2(xr, pos3d.y) / w;

    float backface = step(0.5, abs(angleRad) / 3.14159265);

    fragmentUv = a_uv0;
    if (backface > 0.5) {
        fragmentUv.x = 1.0 - a_uv0.x;
    }

    v_backface = backface;
    gl_Position = vec4(projectedPos, 0.0, 1.0);
}
