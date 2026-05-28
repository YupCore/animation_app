#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSource;
uniform sampler2D uDestination;
uniform ivec4 uDestRect;
uniform ivec2 uSourceOrigin;
uniform ivec2 uCanvasSize;
uniform ivec2 uSourceSize;
uniform int uUseSourceRectMapping;
uniform int uHasDestination;
uniform int uOutputPremul;

#include "alpha_common.glsl"

void main() {
    vec4 source = texture(uSource, fragmentUv);
    vec4 destination = vec4(0.0);
    if (uHasDestination != 0) {
        if (uUseSourceRectMapping != 0) {
            ivec2 canvasPxBottom = ivec2(gl_FragCoord.xy);
            ivec2 canvasPxTop = ivec2(
                canvasPxBottom.x,
                uCanvasSize.y - 1 - canvasPxBottom.y);
            ivec2 sourceTop = uSourceOrigin + (canvasPxTop - uDestRect.xy);
            ivec2 sourceBottom = ivec2(sourceTop.x, uSourceSize.y - 1 - sourceTop.y);
            ivec2 maxCoords = max(uSourceSize - ivec2(1), ivec2(0));
            sourceBottom = clamp(sourceBottom, ivec2(0), maxCoords);
            destination = texelFetch(uDestination, sourceBottom, 0);
        } else {
            destination = texture(uDestination, fragmentUv);
        }
    }
    vec4 composed = alphaOverStraight(source.rgb, source.a, destination);
    if (uOutputPremul != 0) {
        FragColor = vec4(composed.rgb * composed.a, composed.a);
    } else {
        FragColor = composed;
    }
}
