#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uCanvas;
uniform sampler2D uFilterResult;
uniform sampler2D uFilterMask;

#include "alpha_common.glsl"

void main() {
    vec4 dst = texture(uCanvas, fragmentUv);
    float mask = texture(uFilterMask, fragmentUv).r;
    if (mask <= 0.0) {
        FragColor = dst;
        return;
    }
    vec4 result = texture(uFilterResult, fragmentUv);
    FragColor = straightToPremul(
        vec4(clamp(result.rgb, 0.0, 1.0), clamp(result.a, 0.0, 1.0)));
}
