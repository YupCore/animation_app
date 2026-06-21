layout(location = 0) in vec2 a_positionUv;
layout(location = 1) in vec2 a_uv0;
out vec2 fragmentUv;
out float v_shadow;

uniform float u_curlAmount;
uniform float u_curlRadius;
uniform int u_corner;
uniform float u_shadowStrength;

vec2 getCorner() {
    if (u_corner == 0) return vec2(1.0, 1.0);
    if (u_corner == 1) return vec2(0.0, 1.0);
    if (u_corner == 2) return vec2(1.0, 0.0);
    return vec2(0.0, 0.0);
}

void main() {
    fragmentUv = a_uv0;

    vec2 corner = getCorner();
    vec2 toCorner = corner - a_positionUv;
    float dist = length(toCorner);
    vec2 dir = dist > 0.001 ? toCorner / dist : vec2(1.0, 0.0);

    float curlEnd = u_curlAmount + u_curlRadius;
    vec2 newPos = a_positionUv;
    float shadow = 0.0;

    if (dist < curlEnd) {
        float curlStart = max(0.0, u_curlAmount);
        float clampedDist = clamp(dist, curlStart, curlEnd);
        float t = (clampedDist - curlStart) / max(0.001, u_curlRadius);
        float curlAngle = t * 1.5708;
        float newDist = curlEnd - u_curlRadius * sin(curlAngle);
        newPos = corner - dir * newDist;
        shadow = sin(curlAngle) * u_shadowStrength;
    }

    v_shadow = shadow;
    gl_Position = vec4(newPos * 2.0 - 1.0, 0.0, 1.0);
}
