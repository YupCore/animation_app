#version 300 es
precision mediump float;
precision mediump sampler2DArray;

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode;
    float bufferUniformSoftness;
    float bufferUniformSharpnessThreshold;
    float bufferUniformDarken;
    float bufferUniformMix;
    float bufferUniformAntiAliasing;
    vec3 bufferUniformHSVShift;
    vec4 bufferUniformTipShape0; // hfade, vfade, density, randomness
    vec4 bufferUniformTipShape1; // superellipsePower, spikeCount, spikeDepth, dabShape
};

in vec2 vOffset;
flat in float vOpacity;
flat in float vFlow;
flat in float vLayerIndex;
flat in float vFlipH;
flat in float vFlipV;

flat in float vMaskLayerIndex;
in vec2 vMaskOffset;
flat in float vMaskScale;
flat in float vDabSeed;
flat in vec4 vPaintColor;
flat in vec2 vMixDarken;
flat in vec2 vSmudgePickupLength;
flat in vec2 vSmudgeRadiusBlend;
flat in vec2 vStrokeDirection;
flat in float vInstanceSize;

out vec4 FragColor;

uniform sampler2D uBrushTip;
uniform sampler2DArray uBrushTipArray;
uniform bool uUseTexture;
uniform bool uUseTextureArray;
uniform int uLayerCount;

uniform bool uMaskingEnabled;
uniform sampler2D uMaskBrushTip;
uniform sampler2DArray uMaskBrushTipArray;
uniform bool uMaskUseTexture;
uniform bool uMaskUseTextureArray;
uniform int uMaskLayerCount;
uniform int uMaskCompositeOp;
uniform sampler2D uCanvasState;
uniform int uBrushType;
uniform bool uScratchStoresColor;
uniform bool uSamplesCanvasColor;
uniform vec2 uCanvasTexelSize;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float dabNoise(vec2 uv, float seed) {
    return hash12(uv * 97.0 + vec2(seed * 0.013, seed * 0.007));
}

float shapeMetric(vec2 uv) {
    vec2 p = abs(uv) * 2.0;
    float shape = bufferUniformTipShape1.w;

    if (shape < 0.5) {
        return length(p);
    } else if (shape < 1.5) {
        return max(p.x, p.y);
    } else if (shape < 2.5) {
        float n = max(0.2, bufferUniformTipShape1.x);
        return pow(pow(max(1e-5, p.x), n) + pow(max(1e-5, p.y), n), 1.0 / n);
    } else {
        float radius = length(uv) * 2.0;
        float angle = atan(uv.y, uv.x);
        float spikeCount = max(2.0, bufferUniformTipShape1.y);
        float spikeDepth = clamp(bufferUniformTipShape1.z, 0.0, 1.0);
        float wave = 0.5 + 0.5 * cos(angle * spikeCount);
        float spikeRadius = max(0.05, 1.0 - spikeDepth * wave);
        return radius / spikeRadius;
    }
}

float shapeCoverage(vec2 uv) {
    float edgeMetric = shapeMetric(uv);

    if (edgeMetric > 1.2) {
        return 0.0;
    }

    float aa = max(fwidth(edgeMetric), 1e-4);
    aa *= mix(0.4, 1.8, clamp(bufferUniformAntiAliasing, 0.0, 1.0));

    float hardness = clamp(bufferUniformHardness, 0.0, 1.0);
    float innerRadius = mix(0.0, 0.95, hardness * hardness);
    float outerRadius = 1.0 + aa;
    float coverage = 1.0 - smoothstep(innerRadius, outerRadius, edgeMetric);

    float hfade = clamp(bufferUniformTipShape0.x, 0.0, 1.0);
    float vfade = clamp(bufferUniformTipShape0.y, 0.0, 1.0);
    float fx = mix(max(0.0, 1.0 - abs(uv.x) * 2.0), 1.0, hfade);
    float fy = mix(max(0.0, 1.0 - abs(uv.y) * 2.0), 1.0, vfade);
    return clamp(coverage * fx * fy, 0.0, 1.0);
}

vec3 sampleCanvasSmudgeColor(vec2 texelSize, float lengthFactor, float radiusFactor, vec2 strokeDir) {
    vec2 dir = strokeDir;
    float lenSq = dot(dir, dir);
    if (lenSq < 1e-4) {
        dir = vec2(1.0, 0.0);
    } else {
        dir = normalize(dir);
    }

    vec2 perp = vec2(-dir.y, dir.x);
    float sampleBackPx = lengthFactor * vInstanceSize;
    float sampleRadiusPx = radiusFactor * vInstanceSize * 0.5;
    vec2 baseUv = gl_FragCoord.xy * texelSize - dir * sampleBackPx * texelSize;
    vec2 radiusUv = sampleRadiusPx * texelSize;

    vec3 c0 = texture(uCanvasState, baseUv).rgb;
    vec3 c1 = texture(uCanvasState, baseUv + perp * radiusUv).rgb;
    vec3 c2 = texture(uCanvasState, baseUv - perp * radiusUv).rgb;
    vec3 c3 = texture(uCanvasState, baseUv + dir * radiusUv).rgb;
    vec3 c4 = texture(uCanvasState, baseUv - dir * radiusUv).rgb;
    return (c0 + c1 + c2 + c3 + c4) * 0.2;
}

vec3 applyDarkenMix(vec3 paintColor, vec3 canvasColor, float darkenAmount, float mixAmount, float coverage) {
    float value = max(canvasColor.r, max(canvasColor.g, canvasColor.b));
    float darken = clamp(darkenAmount * (1.0 - value) * coverage, 0.0, 1.0);
    vec3 darkened = paintColor * (1.0 - darken);
    float mixFactor = clamp(mixAmount * coverage, 0.0, 1.0);
    return mix(darkened, canvasColor, mixFactor);
}

void main()
{
    float coverage = 0.0;

    vec2 uv = vOffset;
    if (vFlipH > 0.5) {
        uv.x = -uv.x;
    }
    if (vFlipV > 0.5) {
        uv.y = -uv.y;
    }

    float threshold = bufferUniformSharpnessThreshold / 100.0;

    if (uUseTextureArray && uLayerCount > 0) {
        vec3 uvw = vec3(uv + 0.5, vLayerIndex);
        vec4 texColor = texture(uBrushTipArray, uvw);
        float rawAlpha = texColor.r;
        if (texColor.a < 0.99) {
            rawAlpha *= texColor.a;
        }
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
        }
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        if (bufferUniformSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), bufferUniformSoftness);
        }
    } else if (uUseTexture) {
        vec4 texColor = texture(uBrushTip, uv + 0.5);
        float rawAlpha = texColor.r;
        if (texColor.a < 0.99) {
            rawAlpha *= texColor.a;
        }
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            if (bufferUniformAntiAliasing > 0.01) {
                float aaWidth = bufferUniformAntiAliasing * 0.1;
                float lower = threshold - aaWidth * 0.5;
                float upper = threshold + aaWidth * 0.5;
                rawAlpha = smoothstep(lower, upper, rawAlpha);
            } else {
                rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
            }
        }
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        float effectiveSoftness = bufferUniformSoftness;
        if (effectiveSoftness <= 0.0 && bufferUniformAntiAliasing > 0.0) {
             effectiveSoftness = bufferUniformAntiAliasing * 0.05;
        }
        if (effectiveSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), effectiveSoftness);
        }
    } else {
        coverage = shapeCoverage(uv);
    }

    if (coverage <= 0.0) {
        discard;
    }

    float density = clamp(bufferUniformTipShape0.z, 0.0, 1.0);
    float randomness = clamp(bufferUniformTipShape0.w, 0.0, 1.0);
    if (randomness > 0.001 || density < 0.999) {
        float noiseValue = dabNoise(uv, vDabSeed);
        float grainMask = smoothstep(1.0 - density, 1.0, noiseValue);
        if (grainMask <= 0.001) {
            discard;
        }
        float dryGrain = mix(1.0, grainMask, 0.65 + randomness * 0.35);
        coverage *= mix(1.0, dryGrain, max(randomness, 1.0 - density));
    }

    if (uMaskingEnabled && coverage > 0.0) {
        float maskValue = 1.0;
        vec2 maskUV = vMaskOffset;
        if (vFlipH > 0.5) {
            maskUV.x = -maskUV.x;
        }
        if (vFlipV > 0.5) {
            maskUV.y = -maskUV.y;
        }

        if (uMaskUseTextureArray && uMaskLayerCount > 0) {
            vec3 maskUVW = vec3(maskUV + 0.5, vMaskLayerIndex);
            vec4 maskColor = texture(uMaskBrushTipArray, maskUVW);
            maskValue = maskColor.r;
            if (maskColor.a < 0.99) {
                maskValue *= maskColor.a;
            }
        } else if (uMaskUseTexture) {
            vec4 maskColor = texture(uMaskBrushTip, maskUV + 0.5);
            maskValue = maskColor.r;
            if (maskColor.a < 0.99) {
                maskValue *= maskColor.a;
            }
        }

        if (uMaskCompositeOp == 0) {
            coverage *= maskValue;
        } else if (uMaskCompositeOp == 1) {
            coverage = max(0.0, coverage - maskValue);
        } else if (uMaskCompositeOp == 2) {
            coverage = min(coverage, maskValue);
        }
    }

    coverage *= vFlow * vOpacity;

    if (coverage <= 0.0) {
        discard;
    }

    vec3 paintColor = vPaintColor.rgb;

    if (uSamplesCanvasColor) {
        vec3 canvasColor = texture(uCanvasState, gl_FragCoord.xy * uCanvasTexelSize).rgb;

        if (uBrushType == 2) {
            vec3 sampled = sampleCanvasSmudgeColor(
                uCanvasTexelSize,
                vSmudgePickupLength.y,
                vSmudgeRadiusBlend.x,
                vStrokeDirection);
            vec3 picked = mix(paintColor, sampled, vSmudgePickupLength.x);
            paintColor = mix(paintColor, picked, vSmudgeRadiusBlend.y);
        }

        paintColor = applyDarkenMix(
            paintColor,
            canvasColor,
            vMixDarken.y,
            vMixDarken.x,
            coverage);
    }

    float alphaOut;
    if (bufferUniformAccumulationMode == 1) {
        alphaOut = exp(coverage * bufferUniformSharpness) - 1.0;
    } else {
        alphaOut = coverage;
    }

    if (uScratchStoresColor) {
        vec3 premul = paintColor * alphaOut;
        FragColor = vec4(premul, alphaOut);
    } else {
        FragColor = vec4(alphaOut, 0.0, 0.0, 0.0);
    }
}
