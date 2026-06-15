#ifndef APP_ALPHA_GLSL
#define APP_ALPHA_GLSL

vec4 alphaOverStraight(vec3 srcRgb, float srcAlpha, vec4 dst) {
    float outAlpha = srcAlpha + dst.a * (1.0 - srcAlpha);
    if (outAlpha <= 1e-6) {
        return vec4(0.0);
    }
    vec3 outRgb = (
        srcRgb * srcAlpha +
        dst.rgb * dst.a * (1.0 - srcAlpha)) / outAlpha;
    return vec4(clamp(outRgb, 0.0, 1.0), outAlpha);
}

vec4 premulToStraight(vec4 c) {
    if (c.a <= 1e-6) {
        return vec4(0.0);
    }
    return vec4(clamp(c.rgb / c.a, 0.0, 1.0), clamp(c.a, 0.0, 1.0));
}

vec4 straightToPremul(vec4 c) {
    float alpha = clamp(c.a, 0.0, 1.0);
    return vec4(c.rgb * alpha, alpha);
}

vec3 unpremulOr(vec4 c, vec3 fallback) {
    if (c.a <= 1.0e-5) {
        return fallback;
    }
    return c.rgb / c.a;
}

#endif
