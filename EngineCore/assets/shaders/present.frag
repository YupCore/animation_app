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
    float alpha = clamp(canvas.a, 0.0, 1.0);
    float checkerCell = 16.0;
    float checker = mod(
        floor(gl_FragCoord.x / checkerCell) +
        floor(gl_FragCoord.y / checkerCell),
        2.0);
    vec3 checkerColor = mix(
        vec3(0.78, 0.80, 0.86),
        vec3(0.52, 0.55, 0.62),
        checker);
    FragColor = vec4(mix(checkerColor, linearToSrgb(canvas.rgb), alpha), 1.0);
}
