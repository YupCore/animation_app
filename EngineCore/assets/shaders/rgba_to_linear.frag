#version 330 core

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uRgbaTexture;
uniform int uColorTransfer; // 0 = Unknown (sRGB fallback), 1 = Linear, 2 = sRGB, 3 = BT.709

#include "color_space.glsl"

void main() {
    vec4 encoded = texture(uRgbaTexture, vec2(fragmentUv.x, 1.0 - fragmentUv.y));
    vec3 rgb = clamp(encoded.rgb, 0.0, 1.0);
    if (uColorTransfer == 1) {
        // Already linear.
    } else if (uColorTransfer == 3) {
        rgb = bt709ToLinear(rgb);
    } else {
        // 0 = Unknown, 2 = sRGB.
        rgb = srgbToLinear(rgb);
    }
    FragColor = vec4(rgb, clamp(encoded.a, 0.0, 1.0));
}
