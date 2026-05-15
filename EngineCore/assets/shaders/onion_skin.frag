#version 300 es
precision highp float;

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSourceTexture;
uniform vec4 uTint;
uniform float uOpacity;

void main() {
    vec4 source = texture(uSourceTexture, fragmentUv);
    float alpha = clamp(source.a * uOpacity * uTint.a, 0.0, 1.0);
    vec3 tinted = uTint.rgb;
    FragColor = vec4(tinted, alpha);
}
