#version 300 es
precision highp float;

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uLayerTexture;
uniform mat3 uCompositionToLayer;
uniform vec2 uLayerSize;
uniform float uOpacity;

void main() {
    vec2 composition_pixel = gl_FragCoord.xy - vec2(0.5);
    vec3 layer_pixel = uCompositionToLayer * vec3(composition_pixel, 1.0);

    if (layer_pixel.x < 0.0 ||
        layer_pixel.y < 0.0 ||
        layer_pixel.x >= uLayerSize.x ||
        layer_pixel.y >= uLayerSize.y) {
        discard;
    }

    vec2 uv = (layer_pixel.xy + vec2(0.5)) / uLayerSize;
    vec4 source = texture(uLayerTexture, uv);
    source.a = clamp(source.a * uOpacity, 0.0, 1.0);
    FragColor = source;
}
