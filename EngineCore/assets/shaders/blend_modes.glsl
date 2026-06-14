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

vec3 applyBlendModeCore(int mode, vec3 source, vec3 destination) {
    switch (mode) {
        case 2: return min(destination, source);
        case 3: return destination * source;
        case 4: return blendColorBurnCore(source, destination);
        case 5: return max(destination + source - vec3(1.0), vec3(0.0));
        case 6: return blendGetLuminosity(source) < blendGetLuminosity(destination)
            ? source
            : destination;
        case 7: return max(destination, source);
        case 8: return vec3(1.0) - (vec3(1.0) - destination) * (vec3(1.0) - source);
        case 9: return blendColorDodgeCore(source, destination);
        case 10: return min(destination + source, vec3(1.0));
        case 11: return blendGetLuminosity(source) > blendGetLuminosity(destination)
            ? source
            : destination;
        case 12: {
            vec3 low = 2.0 * destination * source;
            vec3 high = vec3(1.0) - 2.0 * (vec3(1.0) - destination) * (vec3(1.0) - source);
            return mix(high, low, step(destination, vec3(0.5)));
        }
        case 13: {
            vec3 low =
                destination - (vec3(1.0) - 2.0 * source) * destination * (vec3(1.0) - destination);
            vec3 high =
                destination + (2.0 * source - vec3(1.0)) * (sqrt(destination) - destination);
            return mix(high, low, step(source, vec3(0.5)));
        }
        case 14: {
            vec3 low = 2.0 * source * destination;
            vec3 high = vec3(1.0) - 2.0 * (vec3(1.0) - source) * (vec3(1.0) - destination);
            return mix(high, low, step(source, vec3(0.5)));
        }
        case 15: return blendVividLightCore(source, destination);
        case 16: return clamp(destination + 2.0 * source - vec3(1.0), 0.0, 1.0);
        case 17: return mix(
            max(destination, 2.0 * source - vec3(1.0)),
            min(destination, 2.0 * source),
            step(source, vec3(0.5)));
        case 18: return step(vec3(0.5), blendVividLightCore(source, destination));
        case 19: return abs(destination - source);
        case 20: return destination + source - 2.0 * destination * source;
        case 21: return max(destination - source, vec3(0.0));
        case 22: return clamp(destination / max(source, vec3(0.001)), 0.0, 1.0);
        case 23: return blendSetLuminosity(
            blendSetSaturation(source, blendGetSaturation(destination)),
            blendGetLuminosity(destination));
        case 24: return blendSetLuminosity(
            blendSetSaturation(destination, blendGetSaturation(source)),
            blendGetLuminosity(destination));
        case 25: return blendSetLuminosity(source, blendGetLuminosity(destination));
        case 26: return blendSetLuminosity(destination, blendGetLuminosity(source));
        default: return source;
    }
}
