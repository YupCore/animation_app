#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uCanvas;
uniform vec2 uSourceSize;

void main() {
    vec2 pixel = floor(gl_FragCoord.xy - vec2(0.5));
    vec2 uvMin = pixel / uSourceSize;
    vec2 uvMax = (pixel + vec2(1.0)) / uSourceSize;
    float alpha = texture(uCanvas, uvMin + vec2(0.5) / uSourceSize).a;
    FragColor = alpha > 0.0 ? vec4(uvMin, uvMax) : vec4(1.0, 1.0, 0.0, 0.0);
}
