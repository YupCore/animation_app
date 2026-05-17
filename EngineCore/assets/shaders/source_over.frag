#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSource;
uniform sampler2D uDestination;

vec4 alphaOverStraight(vec3 srcRgb, float srcAlpha, vec4 dst) {
    float outAlpha = srcAlpha + dst.a * (1.0 - srcAlpha);
    if (outAlpha <= 1e-6) {
        return vec4(0.0);
    }
    vec3 outRgb = (
        srcRgb * srcAlpha +
        dst.rgb * dst.a * (1.0 - srcAlpha)) / outAlpha;
    return vec4(clamp(outRgb, 0.0, 1.0), outAlpha);
}

void main() {
    vec4 source = texture(uSource, fragmentUv);
    vec4 destination = texture(uDestination, fragmentUv);
    FragColor = alphaOverStraight(source.rgb, source.a, destination);
}
