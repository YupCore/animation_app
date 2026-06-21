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

vec2 to_corner_uv(CornerBasis basis, vec2 uv) {
    return (uv - basis.corner) * basis.inwardSign;
}

vec2 from_corner_uv(CornerBasis basis, vec2 cornerUv) {
    return basis.corner + cornerUv * basis.inwardSign;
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
    vec2 cornerUv = to_corner_uv(basis, app_uv);
    vec2 layerSize = max(app_layerResolution, vec2(1.0));
    float minLayerExtent = max(min(layerSize.x, layerSize.y), 1.0);
    vec2 metricScale = layerSize / minLayerExtent;
    vec2 metric = cornerUv * metricScale;

    float r = length(metric);
    float aa = max(fwidth(r) * 1.5, 0.0015);
    vec2 radialDir = r > 0.0001 ? metric / r : vec2(kInvSqrt2);

    float curlFront = amount * 0.95;
    float curlWidth = max(u_curlRadius, 0.015) * 1.45;
    float curlBack = curlFront + curlWidth;
    float curlT = clamp((r - curlFront) / curlWidth, 0.0, 1.0);

    if (r < curlFront - aa) {
        app_outColor = vec4(0.0);
        return;
    }

    float foldMask =
        soft_line(r, curlFront, aa) *
        (1.0 - soft_line(r, curlBack, aa));

    if (foldMask > 0.001) {
        float sourceR = curlFront * (1.0 - curlT * curlT * (3.0 - 2.0 * curlT));
        vec2 foldedUv = from_corner_uv(basis, (radialDir * sourceR) / metricScale);
        vec4 src = texture(u_source, clamp(foldedUv, vec2(0.0), vec2(1.0)));

        float roundness = sin(curlT * kPi);
        float edgeShade = smoothstep(0.68, 1.0, curlT);
        float hingeShade = 1.0 - smoothstep(0.0, 0.32, curlT);
        float highlight = exp(-pow((curlT - 0.45) / 0.22, 2.0));

        vec3 underside = mix(
            src.rgb,
            vec3(dot(src.rgb, vec3(0.299, 0.587, 0.114))),
            0.28);
        underside *= vec3(0.78, 0.80, 0.86);
        underside *= 1.0 - u_shadowStrength * (0.12 + hingeShade * 0.25 + edgeShade * 0.35);
        underside += vec3(0.11, 0.12, 0.14) * highlight * roundness * (1.0 - edgeShade);

        vec4 flatSrc = texture(u_source, app_uv);
        app_outColor = mix(flatSrc, vec4(underside, src.a), foldMask);
        return;
    }

    vec4 flatSrc = texture(u_source, app_uv);
    float shadowDistance = max(r - curlBack, 0.0);
    float arcShadow = exp(-pow(shadowDistance / max(curlWidth * 0.55, 0.001), 2.0));
    arcShadow *= smoothstep(curlBack - aa, curlBack + aa, r);
    flatSrc.rgb *= 1.0 - arcShadow * u_shadowStrength * 0.42;
    app_outColor = flatSrc;
}
