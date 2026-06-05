#version 330 core

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uYTexture;
uniform sampler2D uUvTexture;
uniform sampler2D uVTexture;
uniform int uPlanarChroma; // 0 = interleaved UV, 1 = separate U/V textures
uniform int uColorRange; // 0 = limited (16..235 / 16..240), 1 = full (0..255)
uniform int uColorMatrix; // 0 = BT.601, 1 = BT.709
uniform int uUvSwapped; // 0 = UV/NV12, 1 = VU/NV21
uniform int uBitsPerSample; // 8 for NV12/YUV420P, 10 for P010
uniform int uColorTransfer; // 0 = Unknown (sRGB fallback), 1 = Linear, 2 = sRGB, 3 = BT.709

#include "color_space.glsl"

// NV12 (8-bit YUV 4:2:0 semi-planar) -> RGBA conversion done in the fragment
// shader. The caller is responsible for uploading the Y plane and the
// interleaved UV plane as two separate GL textures, with the Y texture sized
// to the full frame and the UV texture sized to (width/2, height/2).
//
// fragmentUv has v=0 at the bottom of the destination framebuffer, so we flip
// v when sampling both planes. This keeps the picture right-side-up in the
// final texture and matches the rest of the renderer's "top-down image into
// bottom-up texture" convention without an extra copy.
//
// uColorTransfer selects the inverse OETF applied after the YUV->RGB matrix,
// so the stored value matches the linear-RGB-throughout contract used by the
// rest of the renderer's composition pipeline:
//   0 = Unknown: treated as sRGB. Safest default for tagged consumer content.
//   1 = Linear:  no inverse. Use when the source is scene-referred.
//   2 = sRGB:    IEC 61966-2-1 inverse (srgbToLinear).
//   3 = BT.709:  broadcast-standard OETF inverse (bt709ToLinear).
// PQ / HLG / BT.2020 10/12 are out of scope; tagged sources currently fall
// through to the sRGB inverse.
float normalizeYuvSample(float sampleValue) {
    if (uBitsPerSample == 10) {
        return clamp(sampleValue * (65535.0 / 65472.0), 0.0, 1.0);
    }
    return sampleValue;
}

void main() {
    float y_uv_y = 1.0 - fragmentUv.y;
    vec2 y_sample = vec2(fragmentUv.x, y_uv_y);
    vec2 uv_sample = vec2(fragmentUv.x, y_uv_y);

    float y_sample_value = normalizeYuvSample(texture(uYTexture, y_sample).r);
    vec2 uv_sample_value;
    if (uPlanarChroma != 0) {
        uv_sample_value = vec2(
            normalizeYuvSample(texture(uUvTexture, uv_sample).r),
            normalizeYuvSample(texture(uVTexture, uv_sample).r));
    } else {
        uv_sample_value = vec2(
            normalizeYuvSample(texture(uUvTexture, uv_sample).r),
            normalizeYuvSample(texture(uUvTexture, uv_sample).g));
    }
    if (uUvSwapped != 0) {
        uv_sample_value = uv_sample_value.gr;
    }

    float y_scaled;
    vec2 c_scaled;
    float max_code = uBitsPerSample == 10 ? 1023.0 : 255.0;
    float limited_y_min = uBitsPerSample == 10 ? 64.0 : 16.0;
    float limited_y_range = uBitsPerSample == 10 ? 876.0 : 219.0;
    float chroma_center = uBitsPerSample == 10 ? 512.0 : 128.0;
    float limited_chroma_range = uBitsPerSample == 10 ? 896.0 : 224.0;
    if (uColorRange == 0) {
        // Limited range: 8-bit Y [16,235] C [16,240], 10-bit Y [64,940] C [64,960].
        y_scaled = (y_sample_value - limited_y_min / max_code) *
            (max_code / limited_y_range);
        c_scaled = (uv_sample_value - vec2(chroma_center / max_code)) *
            (max_code / limited_chroma_range);
    } else {
        // Full range: Y in [0,max], C centered at the midpoint code.
        y_scaled = y_sample_value;
        c_scaled = uv_sample_value - vec2(chroma_center / max_code);
    }

    vec3 rgb;
    if (uColorMatrix == 0) {
        // BT.601 coefficients. NV12 stores Cb in U and Cr in V.
        rgb = vec3(
            y_scaled + 1.402 * c_scaled.y,
            y_scaled - 0.344136 * c_scaled.x - 0.714136 * c_scaled.y,
            y_scaled + 1.772 * c_scaled.x);
    } else {
        // BT.709 limited/full coefficients.
        rgb = vec3(
            y_scaled + 1.5748 * c_scaled.y,
            y_scaled - 0.1873 * c_scaled.x - 0.4681 * c_scaled.y,
            y_scaled + 1.8556 * c_scaled.x);
    }

    // YUV sources never carry alpha. The caller decides whether the
    // destination semantics expect a forced opaque alpha (e.g. MediaAlphaMode
    // ::Opaque) by writing to the alpha channel after this pass, so we leave
    // the alpha at the shader's default of 1.0 here.
    rgb = clamp(rgb, 0.0, 1.0);
    if (uColorTransfer == 1) {
        // Linear: matrix output is already scene-referred, no inverse.
    } else if (uColorTransfer == 3) {
        rgb = bt709ToLinear(rgb);
    } else {
        // 0 = Unknown, 2 = sRGB.
        rgb = srgbToLinear(rgb);
    }
    FragColor = vec4(rgb, 1.0);
}
