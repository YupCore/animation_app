#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSource;
uniform sampler2D uDestination;

#include "alpha_common.glsl"

void main() {
    vec4 source = texture(uSource, fragmentUv);
    vec4 destination = texture(uDestination, fragmentUv);
    FragColor = alphaOverStraight(source.rgb, source.a, destination);
}
