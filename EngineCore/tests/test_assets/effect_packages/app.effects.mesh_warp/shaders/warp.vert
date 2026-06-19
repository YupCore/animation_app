layout(location = 0) in vec2 a_positionUv;
layout(location = 1) in vec2 a_uv0;

out vec2 fragmentUv;

vec2 app_uv_to_clip(vec2 uv) {
    return uv * 2.0 - 1.0;
}

void main() {
    fragmentUv = a_uv0;

    vec2 clip = app_uv_to_clip(a_positionUv);
    clip.x += 0.2 * sin(a_positionUv.y * 3.14159265);
    clip.y += 0.1 * sin(a_positionUv.x * 6.28318531);

    gl_Position = vec4(clip, 0.0, 1.0);
}
