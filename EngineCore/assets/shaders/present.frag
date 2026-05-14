#version 300 es
precision highp float;

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uCanvas;

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

void main() {
    vec4 canvas = texture(uCanvas, vec2(fragmentUv.x, 1.0 - fragmentUv.y));
    FragColor = vec4(linearToSrgb(canvas.rgb), clamp(canvas.a, 0.0, 1.0));
}
