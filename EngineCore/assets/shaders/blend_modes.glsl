const int BLEND_NORMAL = 0;
const int BLEND_DISSOLVE = 1;
const int BLEND_DARKEN = 2;
const int BLEND_MULTIPLY = 3;
const int BLEND_COLOR_BURN = 4;
const int BLEND_LINEAR_BURN = 5;
const int BLEND_DARKER_COLOR = 6;
const int BLEND_LIGHTEN = 7;
const int BLEND_SCREEN = 8;
const int BLEND_COLOR_DODGE = 9;
const int BLEND_LINEAR_DODGE = 10;
const int BLEND_LIGHTER_COLOR = 11;
const int BLEND_OVERLAY = 12;
const int BLEND_SOFT_LIGHT = 13;
const int BLEND_HARD_LIGHT = 14;
const int BLEND_VIVID_LIGHT = 15;
const int BLEND_LINEAR_LIGHT = 16;
const int BLEND_PIN_LIGHT = 17;
const int BLEND_HARD_MIX = 18;
const int BLEND_DIFFERENCE = 19;
const int BLEND_EXCLUSION = 20;
const int BLEND_SUBTRACT = 21;
const int BLEND_DIVIDE = 22;
const int BLEND_HUE = 23;
const int BLEND_SATURATION = 24;
const int BLEND_COLOR = 25;
const int BLEND_LUMINOSITY = 26;

bool blendModeUsesSrgbCore(int mode) {
    return mode > BLEND_DISSOLVE;
}

float blendGetLuminosity(vec3 color) {
    return 0.3 * color.r + 0.59 * color.g + 0.11 * color.b;
}

vec3 blendSetLuminosity(vec3 color, float luminosity) {
    float delta = luminosity - blendGetLuminosity(color);
    color += delta;
    float resolved_luminosity = blendGetLuminosity(color);
    float min_component = min(color.r, min(color.g, color.b));
    float max_component = max(color.r, max(color.g, color.b));
    if (min_component < 0.0) {
        color = resolved_luminosity +
            (color - resolved_luminosity) *
                resolved_luminosity /
                (resolved_luminosity - min_component);
    }
    if (max_component > 1.0) {
        color = resolved_luminosity +
            (color - resolved_luminosity) *
                (1.0 - resolved_luminosity) /
                (max_component - resolved_luminosity);
    }
    return color;
}

float blendGetSaturation(vec3 color) {
    return max(color.r, max(color.g, color.b)) -
        min(color.r, min(color.g, color.b));
}

vec3 blendSetSaturation(vec3 color, float saturation) {
    float min_value = min(color.r, min(color.g, color.b));
    float max_value = max(color.r, max(color.g, color.b));
    if (max_value <= min_value) {
        return vec3(0.0);
    }
    vec3 result = vec3(0.0);
    float mid_value = color.r + color.g + color.b - max_value - min_value;
    float mid_normalized = (mid_value - min_value) / (max_value - min_value);
    float new_mid = mid_normalized * saturation;
    if (color.r == max_value) result.r = saturation;
    else if (color.r == min_value) result.r = 0.0;
    else result.r = new_mid;
    if (color.g == max_value) result.g = saturation;
    else if (color.g == min_value) result.g = 0.0;
    else result.g = new_mid;
    if (color.b == max_value) result.b = saturation;
    else if (color.b == min_value) result.b = 0.0;
    else result.b = new_mid;
    return result;
}

vec3 blendColorBurnCore(vec3 source, vec3 destination) {
    vec3 burned = vec3(1.0) - min(
        vec3(1.0),
        (vec3(1.0) - destination) / max(source, vec3(1.0e-6)));
    burned = mix(vec3(0.0), burned, step(vec3(1.0e-6), source));
    burned = mix(burned, vec3(1.0), step(vec3(1.0 - 1.0e-6), destination));
    return clamp(burned, 0.0, 1.0);
}

vec3 blendColorDodgeCore(vec3 source, vec3 destination) {
    vec3 dodged = min(
        vec3(1.0),
        destination / max(vec3(1.0) - source, vec3(1.0e-6)));
    dodged = mix(dodged, vec3(1.0), step(vec3(1.0 - 1.0e-6), source));
    dodged = mix(dodged, vec3(0.0), step(destination, vec3(1.0e-6)));
    return clamp(dodged, 0.0, 1.0);
}

vec3 blendVividLightCore(vec3 source, vec3 destination) {
    vec3 burn = blendColorBurnCore(2.0 * source, destination);
    vec3 dodge = blendColorDodgeCore(2.0 * source - vec3(1.0), destination);
    return mix(dodge, burn, step(source, vec3(0.5)));
}

vec4 blendCompositeStraight(
    vec3 sourceRgb,
    float sourceAlpha,
    vec4 destination,
    vec3 blendedRgb) {
    float srcAlpha = clamp(sourceAlpha, 0.0, 1.0);
    float dstAlpha = clamp(destination.a, 0.0, 1.0);
    float outAlpha = srcAlpha + dstAlpha * (1.0 - srcAlpha);
    if (outAlpha <= 1.0e-6) {
        return vec4(0.0);
    }
    vec3 outPremul =
        sourceRgb * srcAlpha * (1.0 - dstAlpha) +
        destination.rgb * dstAlpha * (1.0 - srcAlpha) +
        blendedRgb * srcAlpha * dstAlpha;
    return vec4(clamp(outPremul / outAlpha, 0.0, 1.0), outAlpha);
}

vec4 blendCompositePremul(
    vec3 sourceRgb,
    float sourceAlpha,
    vec4 destinationPremul,
    vec3 blendedRgb) {
    float srcAlpha = clamp(sourceAlpha, 0.0, 1.0);
    float dstAlpha = clamp(destinationPremul.a, 0.0, 1.0);
    return vec4(
        clamp(
            sourceRgb * srcAlpha * (1.0 - dstAlpha) +
            destinationPremul.rgb * (1.0 - srcAlpha) +
            blendedRgb * srcAlpha * dstAlpha,
            0.0,
            1.0),
        srcAlpha + dstAlpha * (1.0 - srcAlpha));
}

vec3 applyBlendModeSrgbCore(int mode, vec3 source, vec3 destination) {
    switch (mode) {
        case BLEND_DARKEN: return min(destination, source);
        case BLEND_MULTIPLY: return destination * source;
        case BLEND_COLOR_BURN: return blendColorBurnCore(source, destination);
        case BLEND_LINEAR_BURN: return max(destination + source - vec3(1.0), vec3(0.0));
        case BLEND_DARKER_COLOR: return blendGetLuminosity(source) < blendGetLuminosity(destination)
            ? source
            : destination;
        case BLEND_LIGHTEN: return max(destination, source);
        case BLEND_SCREEN: return vec3(1.0) - (vec3(1.0) - destination) * (vec3(1.0) - source);
        case BLEND_COLOR_DODGE: return blendColorDodgeCore(source, destination);
        case BLEND_LINEAR_DODGE: return min(destination + source, vec3(1.0));
        case BLEND_LIGHTER_COLOR: return blendGetLuminosity(source) > blendGetLuminosity(destination)
            ? source
            : destination;
        case BLEND_OVERLAY: {
            vec3 low = 2.0 * destination * source;
            vec3 high = vec3(1.0) - 2.0 * (vec3(1.0) - destination) * (vec3(1.0) - source);
            return mix(high, low, step(destination, vec3(0.5)));
        }
        case BLEND_SOFT_LIGHT: {
            vec3 low =
                destination - (vec3(1.0) - 2.0 * source) * destination * (vec3(1.0) - destination);
            vec3 high =
                destination + (2.0 * source - vec3(1.0)) * (sqrt(destination) - destination);
            return mix(high, low, step(source, vec3(0.5)));
        }
        case BLEND_HARD_LIGHT: {
            vec3 low = 2.0 * source * destination;
            vec3 high = vec3(1.0) - 2.0 * (vec3(1.0) - source) * (vec3(1.0) - destination);
            return mix(high, low, step(source, vec3(0.5)));
        }
        case BLEND_VIVID_LIGHT: return blendVividLightCore(source, destination);
        case BLEND_LINEAR_LIGHT: return clamp(destination + 2.0 * source - vec3(1.0), 0.0, 1.0);
        case BLEND_PIN_LIGHT: return mix(
            max(destination, 2.0 * source - vec3(1.0)),
            min(destination, 2.0 * source),
            step(source, vec3(0.5)));
        case BLEND_HARD_MIX: return step(vec3(0.5), blendVividLightCore(source, destination));
        case BLEND_DIFFERENCE: return abs(destination - source);
        case BLEND_EXCLUSION: return destination + source - 2.0 * destination * source;
        case BLEND_SUBTRACT: return max(destination - source, vec3(0.0));
        case BLEND_DIVIDE: return clamp(destination / max(source, vec3(0.001)), 0.0, 1.0);
        case BLEND_HUE: return blendSetLuminosity(
            blendSetSaturation(source, blendGetSaturation(destination)),
            blendGetLuminosity(destination));
        case BLEND_SATURATION: return blendSetLuminosity(
            blendSetSaturation(destination, blendGetSaturation(source)),
            blendGetLuminosity(destination));
        case BLEND_COLOR: return blendSetLuminosity(source, blendGetLuminosity(destination));
        case BLEND_LUMINOSITY: return blendSetLuminosity(destination, blendGetLuminosity(source));
        default: return source;
    }
}

vec4 blendCompositePremulLinear(
    int mode,
    vec3 sourceLinearRgb,
    float sourceAlpha,
    vec4 destinationPremulLinear) {
    if (!blendModeUsesSrgbCore(mode)) {
        return alphaOverPremul(
            vec4(sourceLinearRgb * sourceAlpha, sourceAlpha),
            destinationPremulLinear);
    }

    vec4 destinationStraightLinear = premulToStraight(destinationPremulLinear);
    vec3 sourceSrgb = linearToSrgb(sourceLinearRgb);
    vec3 destinationSrgb = linearToSrgb(destinationStraightLinear.rgb);
    vec3 blendedSrgb = applyBlendModeSrgbCore(mode, sourceSrgb, destinationSrgb);
    vec4 resultSrgb = blendCompositeStraight(
        sourceSrgb,
        sourceAlpha,
        vec4(destinationSrgb, destinationStraightLinear.a),
        blendedSrgb);
    vec3 resultLinear = srgbToLinear(resultSrgb.rgb);
    return vec4(resultLinear * resultSrgb.a, resultSrgb.a);
}
