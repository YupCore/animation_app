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

out float FragColor;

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

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float dabNoise(vec2 uv, float seed) {
    return hash12(uv * 97.0 + vec2(seed * 0.013, seed * 0.007));
}

float shapeCoverage(vec2 uv) {
    float edgeMetric = 0.0;
    vec2 p = abs(uv) * 2.0;
    float shape = bufferUniformTipShape1.w;

    if (shape < 0.5) {
        edgeMetric = length(p);
    } else if (shape < 1.5) {
        edgeMetric = max(p.x, p.y);
    } else if (shape < 2.5) {
        float n = max(0.2, bufferUniformTipShape1.x);
        edgeMetric = pow(pow(max(1e-5, p.x), n) + pow(max(1e-5, p.y), n), 1.0 / n);
    } else {
        float radius = length(uv) * 2.0;
        float angle = atan(uv.y, uv.x);
        float spikeCount = max(2.0, bufferUniformTipShape1.y);
        float spikeDepth = clamp(bufferUniformTipShape1.z, 0.0, 1.0);
        float wave = 0.5 + 0.5 * cos(angle * spikeCount);
        float spikeRadius = max(0.05, 1.0 - spikeDepth * wave);
        edgeMetric = radius / spikeRadius;
    }

    if (edgeMetric > 1.0) {
        return 0.0;
    }

    float aaWidth = bufferUniformAntiAliasing * 0.05;
    float innerRadius = min(bufferUniformHardness * bufferUniformHardness, 1.0 - aaWidth);
    float coverage = 1.0 - smoothstep(innerRadius, 1.0, edgeMetric);

    float hfade = clamp(bufferUniformTipShape0.x, 0.0, 1.0);
    float vfade = clamp(bufferUniformTipShape0.y, 0.0, 1.0);
    float fx = mix(max(0.0, 1.0 - abs(uv.x) * 2.0), 1.0, hfade);
    float fy = mix(max(0.0, 1.0 - abs(uv.y) * 2.0), 1.0, vfade);
    return coverage * fx * fy;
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
    float noiseValue = dabNoise(uv, vDabSeed);
    if (noiseValue > density) {
        discard;
    }
    coverage *= mix(1.0, noiseValue, randomness);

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

    coverage *= vFlow;
    coverage *= vOpacity;

    if (bufferUniformAccumulationMode == 1) {
        FragColor = exp(coverage * bufferUniformSharpness) - 1.0;
    } else {
        FragColor = coverage;
    }
}
