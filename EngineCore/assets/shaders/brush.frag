#version 300 es
precision mediump float;
precision mediump sampler2DArray;

layout(std140) uniform bufferBrushSettings {
    vec4 bufferUniformColor;
    float bufferUniformStrokeOpacity;
    float bufferUniformSharpness;
    float bufferUniformHardness;
    int bufferUniformMode;
    int bufferUniformAccumulationMode; // 0 = Normal, 1 = SmoothAdditive
    // Extended parameters
    float bufferUniformSoftness;
    float bufferUniformSharpnessThreshold;
    float bufferUniformDarken;
    float bufferUniformMix;
    float bufferUniformAntiAliasing;
    vec3 bufferUniformHSVShift;
};

// Main brush inputs
in vec2 vOffset;
flat in float vOpacity;
flat in float vFlow; // Added flow input
flat in float vLayerIndex;
flat in float vFlipH;
flat in float vFlipV;

// Mask brush inputs
flat in float vMaskLayerIndex;
in vec2 vMaskOffset;
flat in float vMaskScale;

out float FragColor;

// Main brush textures
uniform sampler2D uBrushTip;
uniform sampler2DArray uBrushTipArray;
uniform bool uUseTexture;
uniform bool uUseTextureArray;
uniform int uLayerCount;

// Masking brush textures and controls
uniform bool uMaskingEnabled;
uniform sampler2D uMaskBrushTip;
uniform sampler2DArray uMaskBrushTipArray;
uniform bool uMaskUseTexture;
uniform bool uMaskUseTextureArray;
uniform int uMaskLayerCount;
uniform int uMaskCompositeOp;  // 0=Multiply, 1=Subtract, 2=Intersect

void main()
{
    float coverage = 0.0;

    // Apply mirror/flip to UV
    vec2 uv = vOffset;
    if (vFlipH > 0.5) {
        uv.x = -uv.x;
    }
    if (vFlipV > 0.5) {
        uv.y = -uv.y;
    }

    // Apply sharpness threshold (Krita-style)
    float threshold = bufferUniformSharpnessThreshold / 100.0;

    if (uUseTextureArray && uLayerCount > 0) {
        // Sample from texture array using layer index
        vec3 uvw = vec3(uv + 0.5, vLayerIndex);
        vec4 texColor = texture(uBrushTipArray, uvw);
        float rawAlpha = texColor.r;
        
        // Handle transparent textures
        if (texColor.a < 0.99) {
            rawAlpha *= texColor.a;
        }
        
        // Apply threshold
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
        }
        
        // Apply hardness as gamma/power curve
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        
        // Apply softness (smooth edge transition)
        if (bufferUniformSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), bufferUniformSoftness);
        }
    } else if (uUseTexture) {
        vec4 texColor = texture(uBrushTip, uv + 0.5);
        float rawAlpha = texColor.r;
        
        if (texColor.a < 0.99) {
            rawAlpha *= texColor.a;
        }
        
        // Apply threshold BEFORE hardness (consistent with texture array path)
        if (rawAlpha < threshold) {
            rawAlpha = 0.0;
        } else if (threshold > 0.0) {
            // Optional: smooth threshold transition for AA
            if (bufferUniformAntiAliasing > 0.01) {
                float aaWidth = bufferUniformAntiAliasing * 0.1; 
                float lower = threshold - aaWidth * 0.5;
                float upper = threshold + aaWidth * 0.5;
                rawAlpha = smoothstep(lower, upper, rawAlpha);
            } else {
                rawAlpha = (rawAlpha - threshold) / (1.0 - threshold);
            }
        }
        
        // Apply hardness as gamma/power curve
        float gamma = 2.0 - bufferUniformHardness * 1.8;
        coverage = pow(clamp(rawAlpha, 0.0, 1.0), gamma);
        
        // Apply softness (smooth edge transition)
        float effectiveSoftness = bufferUniformSoftness;
        if (effectiveSoftness <= 0.0 && bufferUniformAntiAliasing > 0.0) {
             effectiveSoftness = bufferUniformAntiAliasing * 0.05;
        }

        if (effectiveSoftness > 0.0) {
            coverage = mix(coverage, smoothstep(0.0, 1.0, coverage), effectiveSoftness);
        }
    } else {
        // Procedural circle
        float dist = length(uv);

        if (dist > 0.5)
            discard;
            
        float t = dist / 0.5;
        
        // Ensure inner radius doesn't create infinitely sharp edge if AA is on
        float aaWidth = bufferUniformAntiAliasing * 0.05; // Minimum edge width
        float maxHardness = 1.0 - aaWidth;
        
        float innerRadius = min(bufferUniformHardness * bufferUniformHardness, maxHardness);
        coverage = 1.0 - smoothstep(innerRadius, 1.0, t);
    }

    // === Apply masking brush if enabled ===
    if (uMaskingEnabled && coverage > 0.0) {
        float maskValue = 1.0;
        
        // Apply mirroring to mask offset as well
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
        
        // Apply mask composite operation
        if (uMaskCompositeOp == 0) {  // Multiply (default)
            coverage *= maskValue;
        } else if (uMaskCompositeOp == 1) {  // Subtract
            coverage = max(0.0, coverage - maskValue);
        } else if (uMaskCompositeOp == 2) {  // Intersect (min)
            coverage = min(coverage, maskValue);
        }
    }

    // Apply Flow (per-stamp strength)
    coverage *= vFlow;

    // Apply Opacity (global limit max)
    coverage *= vOpacity;

    // Output based on accumulation mode
    if (bufferUniformAccumulationMode == 1) {
        FragColor = exp(coverage * bufferUniformSharpness) - 1.0;
    } else {
        FragColor = coverage;
    }
}