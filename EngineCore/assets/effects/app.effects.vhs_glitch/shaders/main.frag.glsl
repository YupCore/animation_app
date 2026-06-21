#include <app/common.glsl>

float hash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void app_main() {
    vec2 uv = app_uv;
    float t = app_timeSeconds * u_speed;
    float i = u_intensity;

    float row = floor(uv.y / u_blockSize);
    vec2 blockUv = vec2(uv.x, row * u_blockSize);
    float blockHash = hash(blockUv + floor(t));

    float offset = 0.0;
    float blockActive = step(0.85 - i * 0.3, blockHash);
    offset = (blockHash - 0.5) * 0.1 * blockActive * i;

    vec2 glitchUv = uv + vec2(offset, 0.0);

    float r = texture(u_source, glitchUv + vec2(offset * 0.5, 0.0)).r;
    float g = texture(u_source, glitchUv).g;
    float b = texture(u_source, glitchUv - vec2(offset * 0.5, 0.0)).b;
    float a = texture(u_source, glitchUv).a;

    if (u_colorFringe) {
        float fringeStrength = i * 0.02;
        r = texture(u_source, glitchUv + vec2( fringeStrength, 0.0)).r;
        b = texture(u_source, glitchUv + vec2(-fringeStrength, 0.0)).b;
    }

    vec3 color = vec3(r, g, b);

    if (u_scanline) {
        float scanline = 0.65 + 0.35 * sin(uv.y * app_outputResolution.y * 3.14159);
        color *= scanline;
    }

    float noise = hash(uv + t) * 0.06 * i;
    color += noise;

    float vhsShift = sin(uv.y * 200.0 + t * 5.0) * 0.01 * i;
    color += vhsShift;

    app_outColor = vec4(color, a);
}
