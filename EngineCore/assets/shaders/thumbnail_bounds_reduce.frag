#version 330

in vec2 fragmentUv;
out vec4 FragColor;

uniform sampler2D uSource;
uniform ivec2 uSourceSize;

vec4 mergeBounds(vec4 a, vec4 b) {
    bool aValid = a.z > a.x && a.w > a.y;
    bool bValid = b.z > b.x && b.w > b.y;
    if (!aValid) {
        return b;
    }
    if (!bValid) {
        return a;
    }
    return vec4(min(a.xy, b.xy), max(a.zw, b.zw));
}

void main() {
    ivec2 base = ivec2(floor(gl_FragCoord.xy - vec2(0.5))) * 2;
    vec4 bounds = vec4(1.0, 1.0, 0.0, 0.0);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            ivec2 p = base + ivec2(x, y);
            if (p.x < uSourceSize.x && p.y < uSourceSize.y) {
                bounds = mergeBounds(bounds, texelFetch(uSource, p, 0));
            }
        }
    }
    FragColor = bounds;
}
