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

#include "alpha_common.glsl"
#include "blend_modes.glsl"
#include "color_space.glsl"

const int TINT_MODE_LINEAR_COLOR = -1;
const int TINT_MODE_COLOR = 0;
const int TINT_MODE_HALF_COLOR = 1;
const int TINT_MODE_MONOCHROME = 2;

float dissolveNoise(vec2 frag_coord) {
    return fract(sin(dot(frag_coord, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec4 destination = uUseDestination
        ? texture(uDestinationTexture, fragmentUv)
        : uDestinationColor;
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
    source.a = clamp(source.a * uOpacity, 0.0, 1.0);
    vec3 destination_rgb = destination.rgb;
    vec3 source_rgb = source.rgb;
    bool srgb_working_space = false;
    if (uTintMode == TINT_MODE_HALF_COLOR) {
        srgb_working_space = true;
        destination_rgb = linearToSrgb(destination.rgb);
        source_rgb = linearToSrgb(source.rgb);
        source_rgb = mix(source_rgb, uTint.rgb, 0.5);
        source.a = clamp(source.a * uTint.a, 0.0, 1.0);
    } else if (uTintMode == TINT_MODE_MONOCHROME) {
        srgb_working_space = true;
        destination_rgb = linearToSrgb(destination.rgb);
        source_rgb = uTint.rgb;
        source.a = clamp(source.a * uTint.a, 0.0, 1.0);
    } else if (uTintMode == TINT_MODE_COLOR) {
        srgb_working_space = true;
        destination_rgb = linearToSrgb(destination.rgb);
        source_rgb = linearToSrgb(source.rgb);
    }

    if (uBlendMode == 1) {
        source.a = dissolveNoise(gl_FragCoord.xy) >= source.a && source.a < 1.0
            ? 0.0
            : 1.0;
    }

    vec3 destination_blend_rgb = destination.a <= 1.0e-6
        ? vec3(0.0)
        : destination_rgb;
    vec3 composited_source_rgb = uBlendMode <= 1
        ? source_rgb
        : applyBlendModeCore(uBlendMode, source_rgb, destination_blend_rgb);
    vec4 result = alphaOverStraight(
        composited_source_rgb,
        source.a,
        vec4(destination_rgb, destination.a));
    FragColor = srgb_working_space
        ? vec4(srgbToLinear(result.rgb), result.a)
        : result;
}
