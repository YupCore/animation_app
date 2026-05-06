#version 300 es
precision mediump float;

out vec2 fragmentUv;

void main() {
    fragmentUv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(fragmentUv * 2.0f - 1.0f, 0.0f, 1.0f);
}