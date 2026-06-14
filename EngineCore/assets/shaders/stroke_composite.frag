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
#include "blend_modes.glsl"
#include "color_space.glsl"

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
        default: result = S; break;
    }

    if (bufferUniformMode > 1) {
        vec3 sourceBlendRgb = linearToSrgb(S);
        vec3 destinationBlendRgb = linearToSrgb(D.rgb);
        vec3 blendedRgb = applyBlendModeCore(
            bufferUniformMode,
            sourceBlendRgb,
            destinationBlendRgb);
        vec4 blended = blendCompositeStraight(
            sourceBlendRgb,
            strokeAlpha,
            vec4(destinationBlendRgb, D.a),
            blendedRgb);
        FragColor = vec4(srgbToLinear(blended.rgb), blended.a);
        return;
    }

    FragColor = alphaOverStraight(result, strokeAlpha, D);
}
