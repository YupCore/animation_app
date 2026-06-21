#ifndef APP_EDGE_DETECT_GLSL
#define APP_EDGE_DETECT_GLSL

vec2 sobelAlpha(sampler2D tex, vec2 uv, vec2 texel) {
    float tl = texture(tex, uv + vec2(-1.0, -1.0) * texel).a;
    float tc = texture(tex, uv + vec2( 0.0, -1.0) * texel).a;
    float tr = texture(tex, uv + vec2( 1.0, -1.0) * texel).a;
    float ml = texture(tex, uv + vec2(-1.0,  0.0) * texel).a;
    float mr = texture(tex, uv + vec2( 1.0,  0.0) * texel).a;
    float bl = texture(tex, uv + vec2(-1.0,  1.0) * texel).a;
    float bc = texture(tex, uv + vec2( 0.0,  1.0) * texel).a;
    float br = texture(tex, uv + vec2( 1.0,  1.0) * texel).a;
    return vec2(
        -tl - 2.0 * ml - bl + tr + 2.0 * mr + br,
        -tl - 2.0 * tc - tr + bl + 2.0 * bc + br
    );
}

vec2 sobelLuminance(sampler2D tex, vec2 uv, vec2 texel) {
    float tl = dot(texture(tex, uv + vec2(-1.0, -1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float tc = dot(texture(tex, uv + vec2( 0.0, -1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float tr = dot(texture(tex, uv + vec2( 1.0, -1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float ml = dot(texture(tex, uv + vec2(-1.0,  0.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float mr = dot(texture(tex, uv + vec2( 1.0,  0.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float bl = dot(texture(tex, uv + vec2(-1.0,  1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float bc = dot(texture(tex, uv + vec2( 0.0,  1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    float br = dot(texture(tex, uv + vec2( 1.0,  1.0) * texel).rgb, vec3(0.299, 0.587, 0.114));
    return vec2(
        -tl - 2.0 * ml - bl + tr + 2.0 * mr + br,
        -tl - 2.0 * tc - tr + bl + 2.0 * bc + br
    );
}

#endif
