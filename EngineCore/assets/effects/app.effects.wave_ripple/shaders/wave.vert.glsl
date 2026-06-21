layout(location = 0) in vec2 a_positionUv;
layout(location = 1) in vec2 a_uv0;
out vec2 fragmentUv;

uniform float u_amplitude;
uniform float u_frequency;
uniform float u_speed;
uniform int u_mode;

uniform float app_timeSeconds;

void main() {
    fragmentUv = a_uv0;

    vec2 pos = a_positionUv;
    float t = app_timeSeconds * u_speed;

    if (u_mode == 0) {
        pos.x += sin(pos.y * u_frequency + t) * u_amplitude;
    } else {
        vec2 center = vec2(0.5);
        vec2 dir = pos - center;
        float dist = length(dir);
        float wave = sin(dist * u_frequency - t * 2.0) * u_amplitude * max(0.0, 1.0 - dist * 1.5);
        pos += normalize(dir + 0.001) * wave;
    }

    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
