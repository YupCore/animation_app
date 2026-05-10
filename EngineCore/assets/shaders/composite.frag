#version 300 es
precision highp float; // Keep highp for color accuracy in compositing

in vec2 fragmentUv;

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode; // 0 = Normal, 1 = SmoothAdditive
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

// Blend Modes:
// 0:Normal,       1:Dissolve,     2:Darken,       3:Multiply,     4:ColorBurn,
// 5:LinearBurn,   6:DarkerColor,  7:Lighten,      8:Screen,       9:ColorDodge,
// 10:LinearDodge, 11:LighterColor, 12:Overlay,    13:SoftLight,   14:HardLight,
// 15:VividLight,  16:LinearLight, 17:PinLight,    18:HardMix,     19:Difference,
// 20:Exclusion,   21:Subtract,    22:Divide,      23:Hue,         24:Saturation,
// 25:Color,       26:Luminosity

out vec4 FragColor;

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

// --- RGB <-> HSV Conversion (for Color Dynamics) ---

vec3 rgb2hsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

vec3 hsv2rgb(vec3 c) {
    vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}

// --- Apply HSV Shift to brush color ---
vec3 applyHSVShift(vec3 brushColor, vec3 hsvShift) {
    if (abs(hsvShift.x) < 0.001 && abs(hsvShift.y) < 0.001 && abs(hsvShift.z) < 0.001) {
        return brushColor;
    }
    
    vec3 hsv = rgb2hsv(brushColor);
    hsv.x = fract(hsv.x + hsvShift.x);                    // Hue (wraps around)
    hsv.y = clamp(hsv.y + hsvShift.y, 0.0, 1.0);         // Saturation
    hsv.z = clamp(hsv.z + hsvShift.z, 0.0, 1.0);         // Value
    return hsv2rgb(hsv);
}

// --- Apply Darken effect based on canvas ---
vec3 applyDarken(vec3 brushColor, vec3 canvasColor, float darkenAmount, float coverage) {
    if (darkenAmount < 0.001) {
        return brushColor;
    }
    
    // Get canvas value (brightness)
    float canvasValue = rgb2hsv(canvasColor).z;
    
    // Darker canvas areas cause more darkening of the brush color
    float darkenFactor = (1.0 - canvasValue) * darkenAmount * coverage;
    
    // Apply darkening in HSV space
    vec3 brushHSV = rgb2hsv(brushColor);
    brushHSV.z = max(0.0, brushHSV.z - darkenFactor);
    
    return hsv2rgb(brushHSV);
}

// --- Apply color mixing with canvas ---
vec3 applyColorMix(vec3 brushColor, vec3 canvasColor, float mixAmount, float coverage) {
    if (mixAmount < 0.001) {
        return brushColor;
    }
    
    // Mix brush color with canvas color based on coverage and mix amount
    float effectiveMix = mixAmount * coverage;
    return mix(brushColor, canvasColor, effectiveMix);
}

// --- End helpers ---

void main() {
    vec4 D = texture(uCanvas, fragmentUv);
    float coverage = texture(uScratch, fragmentUv).r;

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

    float strokeAlpha = derivedAlpha * bufferUniformStrokeOpacity * bufferUniformColor.a;
    
    // Start with brush color
    vec3 S = bufferUniformColor.rgb;
    
    // === Apply Color Dynamics (Phase 4) ===
    
    // 1. Apply HSV shift
    S = applyHSVShift(S, bufferUniformHSVShift);
    
    // 2. Apply darken effect (interaction with canvas)
    S = applyDarken(S, D.rgb, bufferUniformDarken, derivedAlpha);
    
    // 3. Apply color mixing with canvas
    S = applyColorMix(S, D.rgb, bufferUniformMix, derivedAlpha);
    
    // === End Color Dynamics ===
    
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

    float outAlpha = strokeAlpha + D.a * (1.0 - strokeAlpha);
    FragColor = vec4(mix(D.rgb, result, strokeAlpha), outAlpha);
}
