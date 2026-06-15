#ifndef APP_COLOR_GLSL
#define APP_COLOR_GLSL

vec3 srgbToLinear(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c / 12.92;
    vec3 hi = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(lo, hi, step(vec3(0.04045), c));
}

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

// BT.709 OETF inverse. Matches the broadcast-standard transfer characteristics:
//   V <  0.081 : L = V / 4.5
//   V >= 0.081 : L = ((V + 0.099) / 1.099) ^ (1 / 0.45)
// 0.081 = 4.5 * 0.018 is the spec knee. Diverges from srgbToLinear() in the toe.
vec3 bt709ToLinear(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c / 4.5;
    vec3 hi = pow((c + 0.099) / 1.099, vec3(1.0 / 0.45));
    return mix(lo, hi, step(vec3(0.081), c));
}

#endif
