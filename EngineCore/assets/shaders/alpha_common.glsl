vec4 alphaOverPremul(vec4 srcPremul, vec4 dstPremul) {
    float srcAlpha = clamp(srcPremul.a, 0.0, 1.0);
    float dstAlpha = clamp(dstPremul.a, 0.0, 1.0);
    return vec4(
        clamp(srcPremul.rgb + dstPremul.rgb * (1.0 - srcAlpha), 0.0, 1.0),
        srcAlpha + dstAlpha * (1.0 - srcAlpha));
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
    if (c.a <= 1e-5) {
        return fallback;
    }
    return c.rgb / c.a;
}
