#version 330

in vec2 fragmentUv;

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode; // 0 = Normal, 1 = SmoothAdditive, 2 = SweptSoftMask
    // Extended parameters (Phase 4)
    float bufferUniformSoftness;
    float bufferUniformSharpnessThreshold;
    float bufferUniformDarken;
    float bufferUniformMix;
    float bufferUniformAntiAliasing;
    vec3 bufferUniformHSVShift;
};

uniform sampler2D uCanvas;
uniform sampler2D uScratch;
uniform sampler2D uNoiseMap;
uniform bool uScratchStoresColor;
uniform bool uOutputScratchOnly;
uniform bool uScratchAlphaIsStrokeAlpha;
uniform bool uScratchStoresFilterResult;

// Blend Modes:
// 0:Normal,       1:Dissolve,     2:Darken,       3:Multiply,     4:ColorBurn,
// 5:LinearBurn,   6:DarkerColor,  7:Lighten,      8:Screen,       9:ColorDodge,
// 10:LinearDodge, 11:LighterColor, 12:Overlay,    13:SoftLight,   14:HardLight,
// 15:VividLight,  16:LinearLight, 17:PinLight,    18:HardMix,     19:Difference,
// 20:Exclusion,   21:Subtract,    22:Divide,      23:Hue,         24:Saturation,
// 25:Color,       26:Luminosity

out vec4 FragColor;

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

vec3 srgbToLinear(vec3 c) {
    return pow(clamp(c, 0.0, 1.0), vec3(2.2));
}

// --- HSL Helper Functions ---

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
    
    if (max_val > min_val) {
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
    return vec3(0.0);
}

vec2 rotate(vec2 p, float a)
{
    float s = sin(a);
    float c = cos(a);
    return mat2(c, -s, s, c) * p;
}

void main() {
    vec4 scratch = texture(uScratch, fragmentUv);
    if (uOutputScratchOnly) {
        FragColor = scratch;
        return;
    }

    vec4 D = texture(uCanvas, fragmentUv);
    if (uScratchStoresFilterResult) {
        if (scratch.a < 0.0) {
            FragColor = vec4(
                clamp(scratch.rgb, 0.0, 1.0),
                clamp(-scratch.a - 1e-6, 0.0, 1.0));
        } else {
            FragColor = D;
        }
        return;
    }

    float coverage = uScratchStoresColor ? scratch.a : scratch.r;

    if (coverage <= 0.0) {
        FragColor = D;
        return;
    }

    float derivedAlpha;
    if (bufferUniformAccumulationMode == 1) {
        derivedAlpha = clamp(log(max(coverage, 0.0) + 1.0) / bufferUniformSharpness, 0.0, 1.0);
    } else {
        derivedAlpha = clamp(coverage, 0.0, 1.0);
    }

    float brushAlpha = uScratchAlphaIsStrokeAlpha ? 1.0 : bufferUniformColor.a;
    float strokeAlpha = derivedAlpha * bufferUniformStrokeOpacity * brushAlpha;
    vec3 S = uScratchStoresColor
        ? ((coverage > 1e-6) ? (scratch.rgb / coverage) : vec3(0.0))
        : srgbToLinear(bufferUniformColor.rgb);

    if (bufferUniformMode == 0) {
        FragColor = alphaOverStraight(S, strokeAlpha, D);
        return;
    }

    vec3 result = S;

    switch (bufferUniformMode) {
        case 0: // Normal
            result = S;
            break;

        case 1: // Dissolve
        {
            vec2 coord = gl_FragCoord.xy / 64.0;
            coord -= 0.5;
            float angle = 0.73;
            coord = rotate(coord, angle);
            coord += 0.5;

            vec4 textureNoise = texture(uNoiseMap, coord);
            float avgNoise = (textureNoise.r + textureNoise.g + textureNoise.b) / 3.0;

            strokeAlpha = (avgNoise >= strokeAlpha && strokeAlpha < 1.0) ? 0.0 : 1.0;
            result = S;
            break;
        }
        case 2: // Darken: min(D, S)
            result = min(D.rgb, S);
            break;

        case 3: // Multiply: D * S
            result = D.rgb * S;
            break;

        case 4: // Color Burn: 1 - (1 - D) / S
            result = clamp(vec3(1.0) - (vec3(1.0) - D.rgb) / max(S, vec3(0.001)), 0.0, 1.0);
            break;

        case 5: // Linear Burn: D + S - 1
            result = max(D.rgb + S - vec3(1.0), vec3(0.0));
            break;

        case 6: // Darker Color
            result = (getLuminosity(S) < getLuminosity(D.rgb)) ? S : D.rgb;
            break;

        case 7: // Lighten: max(D, S)
            result = max(D.rgb, S);
            break;

        case 8: // Screen: 1 - (1 - D) * (1 - S)
            result = vec3(1.0) - (vec3(1.0) - D.rgb) * (vec3(1.0) - S);
            break;

        case 9: // Color Dodge: D / (1 - S)
            result = min(D.rgb / max(vec3(1.0) - S, vec3(0.001)), vec3(1.0));
            break;

        case 10: // Linear Dodge (Add): D + S
            result = min(D.rgb + S, vec3(1.0));
            break;

        case 11: // Lighter Color
            result = (getLuminosity(S) > getLuminosity(D.rgb)) ? S : D.rgb;
            break;

        case 12: // Overlay: D < 0.5 ? 2*D*S : 1 - 2*(1-D)*(1-S)
            {
                vec3 r1 = 2.0 * D.rgb * S;
                vec3 r2 = vec3(1.0) - 2.0 * (vec3(1.0) - D.rgb) * (vec3(1.0) - S);
                result = mix(r2, r1, step(D.rgb, vec3(0.5)));
            }
            break;

        case 13: // Soft Light
            {
                vec3 resLow = D.rgb - (vec3(1.0) - 2.0 * S) * D.rgb * (vec3(1.0) - D.rgb);
                vec3 resHigh = D.rgb + (2.0 * S - vec3(1.0)) * (sqrt(D.rgb) - D.rgb);
                result = mix(resHigh, resLow, step(S, vec3(0.5)));
            }
            break;

        case 14: // Hard Light: S < 0.5 ? 2*S*D : 1 - 2*(1-S)*(1-D)
            {
                vec3 r1 = 2.0 * S * D.rgb;
                vec3 r2 = vec3(1.0) - 2.0 * (vec3(1.0) - S) * (vec3(1.0) - D.rgb);
                result = mix(r2, r1, step(S, vec3(0.5)));
            }
            break;

        case 15: // Vivid Light: S < 0.5 ? ColorBurn(D, 2*S) : ColorDodge(D, 2*S-1)
            {
                vec3 burn = vec3(1.0) - (vec3(1.0) - D.rgb) / max(2.0 * S, vec3(0.001));
                vec3 dodge = D.rgb / max(vec3(1.0) - (2.0 * S - vec3(1.0)), vec3(0.001));
                result = clamp(mix(dodge, burn, step(S, vec3(0.5))), 0.0, 1.0);
            }
            break;

        case 16: // Linear Light: D + 2*S - 1
            result = clamp(D.rgb + 2.0 * S - vec3(1.0), 0.0, 1.0);
            break;

        case 17: // Pin Light: S < 0.5 ? min(D, 2*S) : max(D, 2*S-1)
            {
                vec3 check1 = min(D.rgb, 2.0 * S);
                vec3 check2 = max(D.rgb, 2.0 * S - vec3(1.0));
                result = mix(check2, check1, step(S, vec3(0.5)));
            }
            break;

        case 18: // Hard Mix: S + D >= 1 ? 1 : 0
            result = step(vec3(1.0), S + D.rgb);
            break;

        case 19: // Difference: |D - S|
            result = abs(D.rgb - S);
            break;

        case 20: // Exclusion: D + S - 2*D*S
            result = D.rgb + S - 2.0 * D.rgb * S;
            break;

        case 21: // Subtract: D - S
            result = max(D.rgb - S, vec3(0.0));
            break;

        case 22: // Divide: D / S
            result = clamp(D.rgb / max(S, vec3(0.001)), 0.0, 1.0);
            break;

        case 23: // Hue
            result = setLuminosity(setSat(S, getSaturation(D.rgb)), getLuminosity(D.rgb));
            break;

        case 24: // Saturation
            result = setLuminosity(setSat(D.rgb, getSaturation(S)), getLuminosity(D.rgb));
            break;

        case 25: // Color
            result = setLuminosity(S, getLuminosity(D.rgb));
            break;

        case 26: // Luminosity
            result = setLuminosity(D.rgb, getLuminosity(S));
            break;

        default:
            result = S;
            break;
    }

    FragColor = alphaOverStraight(result, strokeAlpha, D);
}
