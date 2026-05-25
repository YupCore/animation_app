#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uCanvas;
uniform vec2 uCropMin;
uniform vec2 uCropMax;
uniform vec2 uSourceSize;

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

void main() {
    vec2 displayUv = vec2(fragmentUv.x, 1.0 - fragmentUv.y);
    vec2 cropSize = max(uCropMax - uCropMin, vec2(0.0001));
    vec2 cropPixelSize = max(cropSize * uSourceSize, vec2(1.0));
    float cropAspect = cropPixelSize.x / cropPixelSize.y;

    vec2 contentSize = cropAspect >= 1.0
        ? vec2(1.0, 1.0 / cropAspect)
        : vec2(cropAspect, 1.0);
    vec2 contentMin = (vec2(1.0) - contentSize) * 0.5;
    vec2 contentMax = contentMin + contentSize;

    float checkerCell = 8.0;
    float checker = mod(
        floor(gl_FragCoord.x / checkerCell) +
        floor(gl_FragCoord.y / checkerCell),
        2.0);
    vec3 checkerColor = mix(
        vec3(0.78, 0.80, 0.86),
        vec3(0.52, 0.55, 0.62),
        checker);

    bvec2 aboveMin = greaterThanEqual(displayUv, contentMin);
    bvec2 belowMax = lessThanEqual(displayUv, contentMax);
    bool inside = all(aboveMin) && all(belowMax);
    if (!inside) {
        FragColor = vec4(checkerColor, 1.0);
        return;
    }

    vec2 contentUv = (displayUv - contentMin) / contentSize;
    vec2 sourceUv = vec2(
        mix(uCropMin.x, uCropMax.x, contentUv.x),
        mix(uCropMin.y, uCropMax.y, 1.0 - contentUv.y));
    vec4 canvas = texture(uCanvas, sourceUv);
    float alpha = clamp(canvas.a, 0.0, 1.0);
    FragColor = vec4(mix(checkerColor, linearToSrgb(canvas.rgb), alpha), 1.0);
}
