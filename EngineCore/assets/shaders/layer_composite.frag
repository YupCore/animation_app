#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uLayerTexture;
uniform sampler2D uDestinationTexture;
uniform mat3 uCompositionToLayer;
uniform mat3 uTargetToComposition;
uniform vec2 uTargetSize;
uniform vec2 uLayerSize;
uniform vec2 uSourceOrigin;
uniform vec2 uSourceTextureSize;
uniform float uOpacity;
uniform bool uUseDestination;
uniform vec4 uDestinationColor;
uniform int uBlendMode;
uniform int uTintMode;
uniform vec4 uTint;

#include "color_space.glsl"
#include "alpha_common.glsl"
#include "blend_modes.glsl"

const int TINT_MODE_LINEAR_COLOR = -1;
const int TINT_MODE_PRESERVE_SOURCE_COLOR = 0;
const int TINT_MODE_HALF_COLOR = 1;
const int TINT_MODE_MONOCHROME = 2;

float dissolveNoise(vec2 frag_coord) {
    return fract(sin(dot(frag_coord, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec4 destination = uUseDestination
        ? texture(uDestinationTexture, fragmentUv)
        : straightToPremul(uDestinationColor);
    vec2 target_pixel = vec2(
        gl_FragCoord.x - 0.5,
        uTargetSize.y - gl_FragCoord.y - 0.5);
    vec3 composition_pixel_h = uTargetToComposition * vec3(target_pixel, 1.0);
    vec2 composition_pixel = composition_pixel_h.xy;
    vec3 layer_pixel = uCompositionToLayer * vec3(composition_pixel, 1.0);

    if (layer_pixel.x < 0.0 ||
        layer_pixel.y < 0.0 ||
        layer_pixel.x >= uLayerSize.x ||
        layer_pixel.y >= uLayerSize.y) {
        FragColor = destination;
        return;
    }

    vec2 source_pixel = layer_pixel.xy - uSourceOrigin;
    if (source_pixel.x < 0.0 ||
        source_pixel.y < 0.0 ||
        source_pixel.x >= uSourceTextureSize.x ||
        source_pixel.y >= uSourceTextureSize.y) {
        FragColor = destination;
        return;
    }

    vec2 uv = vec2(
        (source_pixel.x + 0.5) / uSourceTextureSize.x,
        1.0 - ((source_pixel.y + 0.5) / uSourceTextureSize.y));
    vec4 source = texture(uLayerTexture, uv);
    float source_alpha = clamp(source.a * uOpacity, 0.0, 1.0);
    vec3 source_rgb = source.a <= 1e-6
        ? vec3(0.0)
        : clamp(source.rgb / source.a, 0.0, 1.0);
    if (uTintMode == TINT_MODE_HALF_COLOR) {
        source_rgb = srgbToLinear(mix(linearToSrgb(source_rgb), uTint.rgb, 0.5));
        source_alpha = clamp(source_alpha * uTint.a, 0.0, 1.0);
    } else if (uTintMode == TINT_MODE_MONOCHROME) {
        source_rgb = srgbToLinear(uTint.rgb);
        source_alpha = clamp(source_alpha * uTint.a, 0.0, 1.0);
    }

    if (uBlendMode == BLEND_DISSOLVE) {
        source_alpha = dissolveNoise(gl_FragCoord.xy) >= source_alpha && source_alpha < 1.0
            ? 0.0
            : 1.0;
    }

    FragColor = blendCompositePremulLinear(
        uBlendMode,
        source_rgb,
        source_alpha,
        destination);
}
