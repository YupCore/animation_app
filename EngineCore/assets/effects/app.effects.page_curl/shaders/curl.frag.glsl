#include <app/common.glsl>

const float kPi = 3.14159265358979323846;
const float kInvSqrt2 = 0.70710678118654752440;

struct CornerBasis {
    vec2 corner;
    vec2 inwardSign;
};

CornerBasis corner_basis() {
    if (u_corner == 0) {
        return CornerBasis(vec2(1.0, 1.0), vec2(-1.0, -1.0));
    }
    if (u_corner == 1) {
        return CornerBasis(vec2(0.0, 1.0), vec2(1.0, -1.0));
    }
    if (u_corner == 2) {
        return CornerBasis(vec2(1.0, 0.0), vec2(-1.0, 1.0));
    }
    return CornerBasis(vec2(0.0, 0.0), vec2(1.0, 1.0));
}

vec2 to_corner_local(CornerBasis basis, vec2 uv) {
    return (uv - basis.corner) * basis.inwardSign;
}

vec2 from_corner_local(CornerBasis basis, vec2 local) {
    return basis.corner + local * basis.inwardSign;
}

bool inside_unit_square(vec2 uv) {
    return uv.x >= 0.0 && uv.x <= 1.0 && uv.y >= 0.0 && uv.y <= 1.0;
}

float soft_line(float value, float edge, float aa) {
    return smoothstep(edge - aa, edge + aa, value);
}

void app_main() {
    float amount = clamp(u_curlAmount, 0.0, 0.95);
    if (amount <= 0.001) {
        app_outColor = texture(u_source, app_uv);
        return;
    }

    CornerBasis basis = corner_basis();
    vec2 local = to_corner_local(basis, app_uv);
    vec2 foldNormal = vec2(kInvSqrt2);
    float foldS = amount * 0.78;
    float s = dot(local, foldNormal);
    float aa = max(fwidth(s) * 1.5, 0.0015);

    float sourceS = foldS * 2.0 - s;
    vec2 foldedLocal = local + (sourceS - s) * foldNormal;
    vec2 foldedUv = from_corner_local(basis, foldedLocal);

    bool canDrawFold =
        s >= foldS - aa &&
        sourceS >= -aa &&
        inside_unit_square(foldedUv);

    if (canDrawFold) {
        vec4 src = texture(u_source, clamp(foldedUv, vec2(0.0), vec2(1.0)));
        float curlT = clamp((s - foldS) / max(foldS, 0.001), 0.0, 1.0);
        float radius = max(u_curlRadius, 0.01);
        float roundness = sin(curlT * kPi);
        float hinge = 1.0 - soft_line(s, foldS + radius * 0.45, aa + radius * 0.12);
        float leadingEdge = soft_line(s, foldS * 2.0 - radius * 0.55, aa + radius * 0.1);

        vec3 underside = mix(
            src.rgb,
            vec3(dot(src.rgb, vec3(0.299, 0.587, 0.114))),
            0.28);
        underside *= vec3(0.78, 0.80, 0.86);
        underside += vec3(0.10, 0.11, 0.13) * roundness * (1.0 - leadingEdge);
        underside *= 1.0 - u_shadowStrength * (0.18 + hinge * 0.22);

        float foldAlpha = soft_line(s, foldS, aa) *
            (1.0 - soft_line(s, foldS * 2.0, aa));
        vec4 flatSrc = texture(u_source, app_uv);
        app_outColor = mix(flatSrc, vec4(underside, src.a), foldAlpha);
        return;
    }

    if (s < foldS) {
        app_outColor = vec4(0.0);
        return;
    }

    vec4 flatSrc = texture(u_source, app_uv);
    float castShadow =
        (1.0 - soft_line(s, foldS * 2.0 + u_curlRadius * 0.55, aa + u_curlRadius * 0.35)) *
        soft_line(s, foldS * 2.0 - aa, aa);
    flatSrc.rgb *= 1.0 - castShadow * u_shadowStrength * 0.35;
    app_outColor = flatSrc;
}
