#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uYTexture;
uniform sampler2D uUvTexture;
uniform int uColorRange; // 0 = limited (16..235 / 16..240), 1 = full (0..255)
uniform int uColorMatrix; // 0 = BT.601, 1 = BT.709

// NV12 (8-bit YUV 4:2:0 semi-planar) -> RGBA conversion done in the fragment
// shader. The caller is responsible for uploading the Y plane and the
// interleaved UV plane as two separate GL textures, with the Y texture sized
// to the full frame and the UV texture sized to (width/2, height/2).
//
// fragmentUv has v=0 at the bottom of the destination framebuffer, so we flip
// v when sampling both planes. This keeps the picture right-side-up in the
// final texture and matches the rest of the renderer's "top-down image into
// bottom-up texture" convention without an extra copy.
void main() {
    float y_uv_y = 1.0 - fragmentUv.y;
    vec2 y_sample = vec2(fragmentUv.x, y_uv_y);
    vec2 uv_sample = vec2(fragmentUv.x * 0.5, y_uv_y * 0.5);

    float y_sample_value = texture(uYTexture, y_sample).r;
    vec2 uv_sample_value = texture(uUvTexture, uv_sample).rg;

    float y_scaled;
    vec2 c_scaled;
    if (uColorRange == 0) {
        // Limited range: Y in [16, 235], C in [16, 240] centered at 128.
        y_scaled = (y_sample_value - 16.0 / 255.0) * (255.0 / 219.0);
        c_scaled = uv_sample_value - vec2(0.5);
    } else {
        // Full range: Y and C in [0, 1], C centered at 0.5.
        y_scaled = y_sample_value;
        c_scaled = uv_sample_value - vec2(0.5);
    }

    vec3 rgb;
    if (uColorMatrix == 0) {
        // BT.601 limited/full coefficients (no extra scaling needed because
        // Y/C are already normalized around 0). NV12 stores Cb in the U
        // channel and Cr in the V channel.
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
    FragColor = vec4(clamp(rgb, 0.0, 1.0), 1.0);
}
