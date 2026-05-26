#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uLayerTexture;
uniform sampler2D uDestinationTexture;
uniform mat3 uCompositionToLayer;
uniform vec2 uTargetSize;
uniform vec2 uLayerSize;
uniform vec2 uSourceOrigin;
uniform vec2 uSourceTextureSize;
uniform float uOpacity;
uniform bool uUseDestination;
uniform vec4 uDestinationColor;
uniform int uTintMode;
uniform vec4 uTint;

#include "alpha_common.glsl"

const int TINT_MODE_LINEAR_COLOR = -1;
const int TINT_MODE_COLOR = 0;
const int TINT_MODE_HALF_COLOR = 1;
const int TINT_MODE_MONOCHROME = 2;

float linearToSrgbChannel(float c) {
    c = clamp(c, 0.0, 1.0);
    return c <= 0.0031308
        ? 12.92 * c
        : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

vec3 linearToSrgb(vec3 c) {
    return vec3(
        linearToSrgbChannel(c.r),
        linearToSrgbChannel(c.g),
        linearToSrgbChannel(c.b));
}

float srgbToLinearChannel(float c) {
    c = clamp(c, 0.0, 1.0);
    return c <= 0.04045
        ? c / 12.92
        : pow((c + 0.055) / 1.055, 2.4);
}

vec3 srgbToLinear(vec3 c) {
    return vec3(
        srgbToLinearChannel(c.r),
        srgbToLinearChannel(c.g),
        srgbToLinearChannel(c.b));
}

void main() {
    vec4 destination = uUseDestination
        ? texture(uDestinationTexture, fragmentUv)
        : uDestinationColor;
    vec2 composition_pixel = vec2(
        gl_FragCoord.x - 0.5,
        uTargetSize.y - gl_FragCoord.y - 0.5);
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
    if (uTintMode == TINT_MODE_LINEAR_COLOR) {
        FragColor = alphaOverStraight(source.rgb, source.a, destination);
        return;
    }

    vec3 destination_srgb = linearToSrgb(destination.rgb);
    vec3 source_rgb = linearToSrgb(source.rgb);
    if (uTintMode == TINT_MODE_HALF_COLOR) {
        source_rgb = mix(source_rgb, uTint.rgb, 0.5);
        source.a = clamp(source.a * uTint.a, 0.0, 1.0);
    } else if (uTintMode == TINT_MODE_MONOCHROME) {
        source_rgb = uTint.rgb;
        source.a = clamp(source.a * uTint.a, 0.0, 1.0);
    }
    vec4 srgb_result =
        alphaOverStraight(source_rgb, source.a, vec4(destination_srgb, destination.a));
    FragColor = vec4(srgbToLinear(srgb_result.rgb), srgb_result.a);
}
