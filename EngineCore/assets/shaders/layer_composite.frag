#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uLayerTexture;
uniform sampler2D uDestinationTexture;
uniform mat3 uCompositionToLayer;
uniform vec2 uLayerSize;
uniform float uOpacity;
uniform bool uUseDestination;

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
    vec4 destination = uUseDestination
        ? texture(uDestinationTexture, fragmentUv)
        : vec4(0.0);
    vec2 composition_pixel = gl_FragCoord.xy - vec2(0.5);
    vec3 layer_pixel = uCompositionToLayer * vec3(composition_pixel, 1.0);

    if (layer_pixel.x < 0.0 ||
        layer_pixel.y < 0.0 ||
        layer_pixel.x >= uLayerSize.x ||
        layer_pixel.y >= uLayerSize.y) {
        FragColor = destination;
        return;
    }

    vec2 uv = (layer_pixel.xy + vec2(0.5)) / uLayerSize;
    vec4 source = texture(uLayerTexture, uv);
    source.a = clamp(source.a * uOpacity, 0.0, 1.0);
    FragColor = uUseDestination
        ? alphaOverStraight(source.rgb, source.a, destination)
        : source;
}
