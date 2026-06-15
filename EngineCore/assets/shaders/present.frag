#version 330

// Output color encoding: sRGB (linearToSrgb on the canvas rgb below).
// The present framebuffer is GL_RGBA8 with sRGB encoding implied by
// linearToSrgb(). All upstream composition / paint work happens in
// linear-RGB; this shader is the sRGB encode step. Do not write linear
// RGB to FragColor here.

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uCanvas;
uniform vec2 uSourceSize;
uniform vec4 uDestRect;
uniform int uSamplingMode;
uniform int uTransparencyBackgroundMode;
uniform vec3 uTransparencyBackgroundColor;

#include "color_space.glsl"

void main() {
    vec2 destOrigin = uDestRect.xy;
    vec2 destSize = max(uDestRect.zw, vec2(1.0));
    vec2 local = gl_FragCoord.xy - destOrigin;
    if (local.x < 0.0 || local.y < 0.0 || local.x >= destSize.x || local.y >= destSize.y) {
        FragColor = vec4(0.0);
        return;
    }

    vec2 minify = uSourceSize / destSize;
    vec2 uv = local / destSize;
    vec4 canvas;
    if (uSamplingMode == 0 && max(minify.x, minify.y) <= 1.05) {
        ivec2 nearestPixel = ivec2(clamp(
            floor(uv * uSourceSize),
            vec2(0.0),
            uSourceSize - vec2(1.0)));
        canvas = texelFetch(uCanvas, nearestPixel, 0);
    } else {
        canvas = texture(uCanvas, uv);
    }
    if (max(minify.x, minify.y) > 1.05) {
        vec2 pixel = floor(local);
        float srcX0 = pixel.x / destSize.x * uSourceSize.x;
        float srcX1 = (pixel.x + 1.0) / destSize.x * uSourceSize.x;
        float srcY0 = pixel.y / destSize.y * uSourceSize.y;
        float srcY1 = (pixel.y + 1.0) / destSize.y * uSourceSize.y;

        int ix0 = int(clamp(floor(srcX0), 0.0, uSourceSize.x - 1.0));
        int ix1 = int(clamp(ceil(srcX1), 1.0, uSourceSize.x));
        int iy0 = int(clamp(floor(srcY0), 0.0, uSourceSize.y - 1.0));
        int iy1 = int(clamp(ceil(srcY1), 1.0, uSourceSize.y));

        vec3 premul = vec3(0.0);
        float alpha = 0.0;
        float weightSum = 0.0;
        for (int y = iy0; y < iy1; ++y) {
            float wy = max(0.0, min(srcY1, float(y + 1)) - max(srcY0, float(y)));
            for (int x = ix0; x < ix1; ++x) {
                float wx = max(0.0, min(srcX1, float(x + 1)) - max(srcX0, float(x)));
                float weight = wx * wy;
                vec4 sampleColor = texelFetch(uCanvas, ivec2(x, y), 0);
                premul += sampleColor.rgb * weight;
                alpha += clamp(sampleColor.a, 0.0, 1.0) * weight;
                weightSum += weight;
            }
        }

        if (weightSum > 1e-6) {
            canvas = vec4(premul / weightSum, alpha / weightSum);
        } else {
            canvas = vec4(0.0);
        }
    }
    float alpha = clamp(canvas.a, 0.0, 1.0);
    vec3 canvasStraight = alpha <= 1e-6
        ? vec3(0.0)
        : clamp(canvas.rgb / alpha, 0.0, 1.0);
    float checkerCell = 16.0;
    float checker = mod(
        floor(local.x / checkerCell) +
        floor(local.y / checkerCell),
        2.0);
    vec3 checkerColor = mix(
        vec3(0.78, 0.80, 0.86),
        vec3(0.52, 0.55, 0.62),
        checker);
    vec3 backgroundColor = uTransparencyBackgroundMode == 1
        ? uTransparencyBackgroundColor
        : checkerColor;
    FragColor = vec4(mix(backgroundColor, linearToSrgb(canvasStraight), alpha), 1.0);
}
