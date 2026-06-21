#ifndef APP_NOISE_GLSL
#define APP_NOISE_GLSL

const mat2 appNoiseRot = mat2(0.80, 0.60, -0.60, 0.80);

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float dabNoise(vec2 uv, float seed) {
    return hash12(uv * 97.0 + vec2(seed * 0.013, seed * 0.007));
}

float smoothNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash12(i + vec2(0.0, 0.0));
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float f = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int i = 0; i < 4; i++) {
        f += amp * smoothNoise(p);
        norm += amp;
        p = appNoiseRot * p * 2.0;
        amp *= 0.5;
    }
    return f / norm;
}

vec2 fbm2(vec2 p) {
    return vec2(fbm(p + vec2(0.0, 0.0)), fbm(p + vec2(5.2, 1.3)));
}

#endif
