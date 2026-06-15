#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uTargetTexture;
uniform sampler2D uMaskTexture;
uniform bool uHasMaskTexture;
uniform vec2 uTargetTextureSize;
uniform vec2 uTargetSourceOrigin;
uniform mat3 uTargetLocalToComposition;
uniform mat3 uMaskCompositionToLocal;
uniform vec2 uMaskLayerSize;
uniform vec2 uMaskSourceOrigin;
uniform vec2 uMaskTextureSize;
uniform float uMaskOpacity;
uniform bool uMaskInverted;

float maskCoverageAt(vec2 composition_pixel) {
    if (!uHasMaskTexture) {
        return 0.0;
    }

    vec3 mask_local_h = uMaskCompositionToLocal * vec3(composition_pixel, 1.0);
    vec2 mask_local = mask_local_h.xy;
    if (mask_local.x < 0.0 ||
        mask_local.y < 0.0 ||
        mask_local.x >= uMaskLayerSize.x ||
        mask_local.y >= uMaskLayerSize.y) {
        return 0.0;
    }

    vec2 source_pixel = mask_local - uMaskSourceOrigin;
    if (source_pixel.x < 0.0 ||
        source_pixel.y < 0.0 ||
        source_pixel.x >= uMaskTextureSize.x ||
        source_pixel.y >= uMaskTextureSize.y) {
        return 0.0;
    }

    vec2 uv = vec2(
        (source_pixel.x + 0.5) / uMaskTextureSize.x,
        1.0 - ((source_pixel.y + 0.5) / uMaskTextureSize.y));
    vec4 mask_sample = texture(uMaskTexture, uv);
    float luminance = dot(mask_sample.rgb, vec3(0.2126, 0.7152, 0.0722));
    return clamp(luminance * mask_sample.a, 0.0, 1.0);
}

void main() {
    vec4 target = texture(uTargetTexture, fragmentUv);
    vec2 target_local = vec2(
        gl_FragCoord.x - 0.5,
        uTargetTextureSize.y - gl_FragCoord.y - 0.5) + uTargetSourceOrigin;
    vec3 composition_pixel_h =
        uTargetLocalToComposition * vec3(target_local, 1.0);
    float coverage = maskCoverageAt(composition_pixel_h.xy);
    if (uMaskInverted) {
        coverage = 1.0 - coverage;
    }
    coverage = mix(1.0, coverage, clamp(uMaskOpacity, 0.0, 1.0));

    float out_alpha = target.a * coverage;
    vec3 out_rgb = out_alpha <= 1e-6 ? vec3(0.0) : target.rgb;
    FragColor = vec4(out_rgb, out_alpha);
}
