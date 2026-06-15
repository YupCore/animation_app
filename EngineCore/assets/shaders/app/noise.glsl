#ifndef APP_NOISE_GLSL
#define APP_NOISE_GLSL

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float dabNoise(vec2 uv, float seed) {
    return hash12(uv * 97.0 + vec2(seed * 0.013, seed * 0.007));
}

#endif
