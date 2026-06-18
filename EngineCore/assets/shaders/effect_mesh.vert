#version 330 core

layout(location = 0) in vec2 a_positionUv;
layout(location = 1) in vec2 a_uv0;

out vec2 fragmentUv;

vec2 app_uv_to_clip(vec2 uv) {
    return uv * 2.0 - 1.0;
}

void main() {
    fragmentUv = a_uv0;
    gl_Position = vec4(app_uv_to_clip(a_positionUv), 0.0, 1.0);
}
