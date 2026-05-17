#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSource;

void main() {
    FragColor = texture(uSource, fragmentUv);
}
