#version 330

in vec2 fragmentUv;

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode;
    float bufferUniformSoftness;
    float bufferUniformSharpnessThreshold;
    float bufferUniformAntiAliasing;
};

uniform sampler2D uCanvas;
uniform sampler2D uScratch;
uniform sampler2D uNoiseMap;
uniform bool uScratchStoresColor;

out vec4 FragColor;

#include "alpha_common.glsl"

vec3 srgbToLinear(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c / 12.92;
    vec3 hi = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(lo, hi, step(vec3(0.04045), c));
}

float getLuminosity(vec3 c) {
    return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b;
}

vec3 setLuminosity(vec3 c, float l) {
    float d = l - getLuminosity(c);
    c += d;
    float l_res = getLuminosity(c);
    float min_c = min(c.r, min(c.g, c.b));
    float max_c = max(c.r, max(c.g, c.b));
    if (min_c < 0.0) {
        c = l_res + (c - l_res) * l_res / (l_res - min_c);
    }
    if (max_c > 1.0) {
        c = l_res + (c - l_res) * (1.0 - l_res) / (max_c - l_res);
    }
    return c;
}

float getSaturation(vec3 c) {
    return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
}

vec3 setSat(vec3 c, float s) {
    float min_val = min(c.r, min(c.g, c.b));
    float max_val = max(c.r, max(c.g, c.b));
    if (max_val <= min_val) {
        return vec3(0.0);
    }
    vec3 res = vec3(0.0);
    float mid_val = c.r + c.g + c.b - max_val - min_val;
    float mid_norm = (mid_val - min_val) / (max_val - min_val);
    float new_mid = mid_norm * s;
    if (c.r == max_val) res.r = s;
    else if (c.r == min_val) res.r = 0.0;
    else res.r = new_mid;
    if (c.g == max_val) res.g = s;
    else if (c.g == min_val) res.g = 0.0;
    else res.g = new_mid;
    if (c.b == max_val) res.b = s;
    else if (c.b == min_val) res.b = 0.0;
    else res.b = new_mid;
    return res;
}

vec2 rotate(vec2 p, float a) {
    float s = sin(a);
    float c = cos(a);
    return mat2(c, -s, s, c) * p;
}

void main() {
    vec4 scratch = texture(uScratch, fragmentUv);
    vec4 D = texture(uCanvas, fragmentUv);
    float coverage = uScratchStoresColor ? scratch.a : scratch.r;
    if (coverage <= 0.0) {
        FragColor = D;
        return;
    }

    float derivedAlpha = bufferUniformAccumulationMode == 1
        ? clamp(log(max(coverage, 0.0) + 1.0) / bufferUniformSharpness, 0.0, 1.0)
        : clamp(coverage, 0.0, 1.0);
    float strokeAlpha = derivedAlpha * bufferUniformStrokeOpacity * bufferUniformColor.a;
    vec3 S = uScratchStoresColor
        ? ((coverage > 1e-6) ? (scratch.rgb / coverage) : vec3(0.0))
        : srgbToLinear(bufferUniformColor.rgb);

    if (bufferUniformMode == -1) {
        float eraseStrength = clamp(strokeAlpha, 0.0, 1.0);
        float outAlpha = D.a * (1.0 - eraseStrength);
        vec3 outRgb = outAlpha <= 1e-6 ? vec3(0.0) : D.rgb;
        FragColor = vec4(outRgb, outAlpha);
        return;
    }

    if (bufferUniformMode == 0) {
        FragColor = alphaOverStraight(S, strokeAlpha, D);
        return;
    }

    vec3 result = S;
    switch (bufferUniformMode) {
        case 1: {
            vec2 coord = gl_FragCoord.xy / 64.0;
            coord -= 0.5;
            coord = rotate(coord, 0.73);
            coord += 0.5;
            vec4 textureNoise = texture(uNoiseMap, coord);
            float avgNoise = (textureNoise.r + textureNoise.g + textureNoise.b) / 3.0;
            strokeAlpha = (avgNoise >= strokeAlpha && strokeAlpha < 1.0) ? 0.0 : 1.0;
            result = S;
            break;
        }
        case 2: result = min(D.rgb, S); break;
        case 3: result = D.rgb * S; break;
        case 4: result = clamp(vec3(1.0) - (vec3(1.0) - D.rgb) / max(S, vec3(0.001)), 0.0, 1.0); break;
        case 5: result = max(D.rgb + S - vec3(1.0), vec3(0.0)); break;
        case 6: result = (getLuminosity(S) < getLuminosity(D.rgb)) ? S : D.rgb; break;
        case 7: result = max(D.rgb, S); break;
        case 8: result = vec3(1.0) - (vec3(1.0) - D.rgb) * (vec3(1.0) - S); break;
        case 9: result = min(D.rgb / max(vec3(1.0) - S, vec3(0.001)), vec3(1.0)); break;
        case 10: result = min(D.rgb + S, vec3(1.0)); break;
        case 11: result = (getLuminosity(S) > getLuminosity(D.rgb)) ? S : D.rgb; break;
        case 12: {
            vec3 r1 = 2.0 * D.rgb * S;
            vec3 r2 = vec3(1.0) - 2.0 * (vec3(1.0) - D.rgb) * (vec3(1.0) - S);
            result = mix(r2, r1, step(D.rgb, vec3(0.5)));
            break;
        }
        case 13: {
            vec3 resLow = D.rgb - (vec3(1.0) - 2.0 * S) * D.rgb * (vec3(1.0) - D.rgb);
            vec3 resHigh = D.rgb + (2.0 * S - vec3(1.0)) * (sqrt(D.rgb) - D.rgb);
            result = mix(resHigh, resLow, step(S, vec3(0.5)));
            break;
        }
        case 14: {
            vec3 r1 = 2.0 * S * D.rgb;
            vec3 r2 = vec3(1.0) - 2.0 * (vec3(1.0) - S) * (vec3(1.0) - D.rgb);
            result = mix(r2, r1, step(S, vec3(0.5)));
            break;
        }
        case 15: {
            vec3 burn = vec3(1.0) - (vec3(1.0) - D.rgb) / max(2.0 * S, vec3(0.001));
            vec3 dodge = D.rgb / max(vec3(1.0) - (2.0 * S - vec3(1.0)), vec3(0.001));
            result = clamp(mix(dodge, burn, step(S, vec3(0.5))), 0.0, 1.0);
            break;
        }
        case 16: result = clamp(D.rgb + 2.0 * S - vec3(1.0), 0.0, 1.0); break;
        case 17: result = mix(max(D.rgb, 2.0 * S - vec3(1.0)), min(D.rgb, 2.0 * S), step(S, vec3(0.5))); break;
        case 18: result = step(vec3(1.0), S + D.rgb); break;
        case 19: result = abs(D.rgb - S); break;
        case 20: result = D.rgb + S - 2.0 * D.rgb * S; break;
        case 21: result = max(D.rgb - S, vec3(0.0)); break;
        case 22: result = clamp(D.rgb / max(S, vec3(0.001)), 0.0, 1.0); break;
        case 23: result = setLuminosity(setSat(S, getSaturation(D.rgb)), getLuminosity(D.rgb)); break;
        case 24: result = setLuminosity(setSat(D.rgb, getSaturation(S)), getLuminosity(D.rgb)); break;
        case 25: result = setLuminosity(S, getLuminosity(D.rgb)); break;
        case 26: result = setLuminosity(D.rgb, getLuminosity(S)); break;
        default: result = S; break;
    }

    FragColor = alphaOverStraight(result, strokeAlpha, D);
}
