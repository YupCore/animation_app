#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uTargetTexture;
uniform sampler2D uMaskTexture;
uniform int uPassKind;
uniform int uMaskMode;
uniform bool uHasMaskTexture;
uniform vec2 uTargetTextureSize;
uniform vec2 uTargetSourceOrigin;
uniform mat3 uTargetLocalToComposition;
uniform mat3 uMaskCompositionToLocal;
uniform vec2 uMaskLayerSize;
uniform vec2 uMaskSourceOrigin;
uniform vec2 uMaskTextureSize;
uniform float uMaskOpacity;
uniform float uMaskFeatherRadius;
uniform bool uMaskInverted;

const int PASS_APPLY_SINGLE_MASK = 0;
const int PASS_COMBINE_COVERAGE = 1;
const int PASS_APPLY_COVERAGE = 2;

const int MASK_MODE_NONE = 0;
const int MASK_MODE_ADD = 1;
const int MASK_MODE_SUBTRACT = 2;
const int MASK_MODE_INTERSECT = 3;
const int MASK_MODE_LIGHTEN = 4;
const int MASK_MODE_DARKEN = 5;
const int MASK_MODE_DIFFERENCE = 6;

bool resolveMaskSourcePixel(vec2 composition_pixel, out vec2 source_pixel) {
    source_pixel = vec2(0.0);
    if (!uHasMaskTexture) {
        return false;
    }

    vec3 mask_local_h = uMaskCompositionToLocal * vec3(composition_pixel, 1.0);
    vec2 mask_local = mask_local_h.xy;
    if (mask_local.x < 0.0 ||
        mask_local.y < 0.0 ||
        mask_local.x >= uMaskLayerSize.x ||
        mask_local.y >= uMaskLayerSize.y) {
        return false;
    }

    source_pixel = mask_local - uMaskSourceOrigin;
    if (source_pixel.x < 0.0 ||
        source_pixel.y < 0.0 ||
        source_pixel.x >= uMaskTextureSize.x ||
        source_pixel.y >= uMaskTextureSize.y) {
        return false;
    }
    return true;
}

float sampleMaskCoverageAtSourcePixel(vec2 source_pixel) {
    if (!uHasMaskTexture ||
        source_pixel.x < 0.0 ||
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

float featherMaskCoverage(vec2 source_pixel, float feather_radius) {
    if (feather_radius <= 0.001) {
        return sampleMaskCoverageAtSourcePixel(source_pixel);
    }

    float clamped_radius = clamp(feather_radius, 0.0, 16.0);
    float half_radius = max(clamped_radius * 0.5, 0.5);
    vec2 half_x = vec2(half_radius, 0.0);
    vec2 half_y = vec2(0.0, half_radius);
    vec2 full_x = vec2(clamped_radius, 0.0);
    vec2 full_y = vec2(0.0, clamped_radius);
    vec2 full_diag = vec2(clamped_radius * 0.70710678);

    float accum = sampleMaskCoverageAtSourcePixel(source_pixel) * 4.0;
    float total = 4.0;

    accum += sampleMaskCoverageAtSourcePixel(source_pixel + half_x) * 2.0;
    accum += sampleMaskCoverageAtSourcePixel(source_pixel - half_x) * 2.0;
    accum += sampleMaskCoverageAtSourcePixel(source_pixel + half_y) * 2.0;
    accum += sampleMaskCoverageAtSourcePixel(source_pixel - half_y) * 2.0;
    total += 8.0;

    accum += sampleMaskCoverageAtSourcePixel(source_pixel + full_x);
    accum += sampleMaskCoverageAtSourcePixel(source_pixel - full_x);
    accum += sampleMaskCoverageAtSourcePixel(source_pixel + full_y);
    accum += sampleMaskCoverageAtSourcePixel(source_pixel - full_y);
    total += 4.0;

    accum += sampleMaskCoverageAtSourcePixel(source_pixel + full_diag);
    accum += sampleMaskCoverageAtSourcePixel(source_pixel - full_diag);
    accum += sampleMaskCoverageAtSourcePixel(
        source_pixel + vec2(full_diag.x, -full_diag.y));
    accum += sampleMaskCoverageAtSourcePixel(
        source_pixel + vec2(-full_diag.x, full_diag.y));
    total += 4.0;

    return clamp(accum / total, 0.0, 1.0);
}

float maskCoverageAt(vec2 composition_pixel) {
    vec2 source_pixel;
    if (!resolveMaskSourcePixel(composition_pixel, source_pixel)) {
        return 0.0;
    }
    return featherMaskCoverage(source_pixel, uMaskFeatherRadius);
}

float maskSourceCoverageAt(vec2 composition_pixel) {
    float coverage = maskCoverageAt(composition_pixel);
    if (uMaskInverted) {
        coverage = 1.0 - coverage;
    }
    return clamp(coverage * clamp(uMaskOpacity, 0.0, 1.0), 0.0, 1.0);
}

float combineMaskCoverage(int mode, float dst, float src) {
    if (mode == MASK_MODE_NONE) {
        return dst;
    }
    if (mode == MASK_MODE_SUBTRACT) {
        return max(dst - src, 0.0);
    }
    if (mode == MASK_MODE_INTERSECT || mode == MASK_MODE_DARKEN) {
        return min(dst, src);
    }
    if (mode == MASK_MODE_DIFFERENCE) {
        return abs(dst - src);
    }
    return max(dst, src);
}

void main() {
    vec4 target = texture(uTargetTexture, fragmentUv);
    if (uPassKind == PASS_APPLY_COVERAGE) {
        float coverage = clamp(texture(uMaskTexture, fragmentUv).a, 0.0, 1.0);
        float out_alpha = target.a * coverage;
        vec3 out_rgb = out_alpha <= 1e-6 ? vec3(0.0) : target.rgb;
        FragColor = vec4(out_rgb, out_alpha);
        return;
    }

    vec2 target_local = vec2(
        gl_FragCoord.x - 0.5,
        uTargetTextureSize.y - gl_FragCoord.y - 0.5) + uTargetSourceOrigin;
    vec3 composition_pixel_h =
        uTargetLocalToComposition * vec3(target_local, 1.0);
    float coverage = maskSourceCoverageAt(composition_pixel_h.xy);

    if (uPassKind == PASS_COMBINE_COVERAGE) {
        float existing = clamp(target.a, 0.0, 1.0);
        float combined = combineMaskCoverage(uMaskMode, existing, coverage);
        FragColor = vec4(vec3(combined), combined);
        return;
    }

    float out_alpha = target.a * coverage;
    vec3 out_rgb = out_alpha <= 1e-6 ? vec3(0.0) : target.rgb;
    FragColor = vec4(out_rgb, out_alpha);
}
