#version 300 es
precision highp float;

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSourceTexture;
uniform vec4 uMultiply;
uniform mat4 uUvTransform;

void main() {
    vec4 uv = uUvTransform * vec4(fragmentUv, 0.0, 1.0);
    vec4 source = texture(uSourceTexture, uv.xy);
    FragColor = source * uMultiply;
}
