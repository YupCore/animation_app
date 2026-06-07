#include "brush_engine/stroke_pipeline.h"

#include "brush_engine/stamp_packing.h"
#include "common/constants.h"
#include "engine_api.h"
#include "common/utilities.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace AnimationAPP {

namespace {

float calculate_speed(const StrokePoint& p1, const StrokePoint& p2) {
    const float dist = glm::distance(p1.position, p2.position);
    const double dt = p2.timestamp - p1.timestamp;
    if (dt <= 0.0001) {
        return 0.0f;
    }
    return dist / static_cast<float>(dt);
}

float normalize_speed(float speed) {
    return speed / (speed + SPEED_NORMALIZE_FACTOR);
}

std::uint32_t next_stroke_random(BrushStrokeState* state) {
    if (!state) {
        return static_cast<std::uint32_t>(rand());
    }
    std::uint32_t x = state->rngState;
    if (x == 0u) {
        x = 0x6D2B79F5u;
    }
    x ^= x << 13u;
    x ^= x >> 17u;
    x ^= x << 5u;
    state->rngState = x == 0u ? 0x6D2B79F5u : x;
    return state->rngState;
}

float stroke_random_float(BrushStrokeState* state) {
    return static_cast<float>(next_stroke_random(state) & 0x00FFFFFFu) /
           static_cast<float>(0x01000000u);
}

float stroke_random_float_signed(BrushStrokeState* state) {
    return (stroke_random_float(state) - 0.5f) * 2.0f;
}

int stroke_random_index(BrushStrokeState* state, int count) {
    if (count <= 0) {
        return 0;
    }
    return static_cast<int>(next_stroke_random(state) %
                            static_cast<std::uint32_t>(count));
}

float filter_angle_radians(float previous, float current, float alpha) {
    const float wrappedDelta = std::remainder(
        current - previous,
        static_cast<float>(TWO_PI));
    return previous + wrappedDelta * glm::clamp(alpha, 0.0f, 1.0f);
}

float compute_movement_spacing_px(float legacySpacingValue,
                                  float baseSizePx,
                                  float actualSizePx,
                                  float dabsPerBasicRadius,
                                  float dabsPerActualRadius,
                                  float curvatureSpacingFactor) {
    float spacing = std::numeric_limits<float>::infinity();

    if (legacySpacingValue > 0.0f) {
        spacing = std::min(spacing, std::max(1.0f, actualSizePx * legacySpacingValue));
    }
    if (dabsPerBasicRadius > 0.0f) {
        spacing = std::min(spacing, std::max(1.0f, (baseSizePx * 0.5f) / dabsPerBasicRadius));
    }
    if (dabsPerActualRadius > 0.0f) {
        spacing = std::min(spacing, std::max(1.0f, (actualSizePx * 0.5f) / dabsPerActualRadius));
    }

    if (!std::isfinite(spacing)) {
        spacing = std::max(1.0f, actualSizePx * std::max(legacySpacingValue, 0.01f));
    }

    return spacing * glm::clamp(curvatureSpacingFactor, 0.1f, 1.0f);
}

float apply_source_driven_realtime_spacing_floor(
    const BrushSettings& settings,
    float spacing,
    float actualSizePx) {
    if (settings.type != BrushType::Blur &&
        settings.type != BrushType::Smudge &&
        settings.type != BrushType::Liquify) {
        return spacing;
    }
    const bool usesBlurFloor =
        settings.type == BrushType::Blur ||
        settings.type == BrushType::Liquify;
    const float spacingFactor =
        usesBlurFloor ? 0.08f : 0.025f;
    const float minSpacingFloor =
        usesBlurFloor ? 1.5f : 1.25f;
    const float spacingFloor =
        std::clamp(
            std::max(1.0f, std::abs(actualSizePx)) * spacingFactor,
            minSpacingFloor,
            6.0f);
    return std::max(spacing, spacingFloor);
}

float get_input_value(InputSource src, float pressure, float speed, float tiltMag) {
    switch (src) {
        case InputSource::Pressure:
            return pressure;
        case InputSource::Speed:
            return speed;
        case InputSource::Tilt:
            return tiltMag / 90.0f;
        case InputSource::Random:
            return Utilities::randomFloat();
        case InputSource::Constant:
            return 1.0f;
        default:
            return 0.0f;
    }
}

float compute_parameter_from_input(const ParameterSettings& parameter, float input) {
    const float safeInput = std::clamp(input, 0.0f, 1.0f);
    const float inputCurved = parameter.curve.evaluate(safeInput);
    const float factor = parameter.minFactor + (1.0f - parameter.minFactor) * inputCurved;
    return parameter.baseValue * factor;
}

float compute_parameter_with_pressure_override(const ParameterSettings& parameter,
                                               bool pressureOverride,
                                               float pressure,
                                               float speed,
                                               float tiltMag) {
    const float input = pressureOverride
        ? std::clamp(pressure, 0.0f, 1.0f)
        : get_input_value(parameter.source, pressure, speed, tiltMag);
    return pressureOverride ? compute_parameter_from_input(parameter, input) : parameter.compute(input);
}

float select_layer_index(LayerSelectionMode mode,
                         int layerCount,
                         float pressure,
                         float speed,
                         float strokeAngle,
                         int* counter) {
    if (layerCount <= 0) {
        return 0.0f;
    }

    int layerIndex = 0;
    switch (mode) {
        case LayerSelectionMode::Random:
            layerIndex = rand() % layerCount;
            break;
        case LayerSelectionMode::Incremental:
            if (counter) {
                layerIndex = *counter % layerCount;
                *counter = (*counter + 1) % layerCount;
            }
            break;
        case LayerSelectionMode::Pressure:
            layerIndex = static_cast<int>(
                std::floor(std::clamp(pressure, 0.0f, 1.0f) * (layerCount - 1)));
            break;
        case LayerSelectionMode::Velocity:
            layerIndex = static_cast<int>(
                std::floor(std::clamp(speed, 0.0f, 1.0f) * (layerCount - 1)));
            break;
        case LayerSelectionMode::Angular: {
            const float normalizedAngle =
                (strokeAngle + static_cast<float>(PI)) / static_cast<float>(TWO_PI);
            layerIndex = static_cast<int>(
                std::floor(std::clamp(normalizedAngle, 0.0f, 1.0f) * (layerCount - 1)));
            break;
        }
    }
    return static_cast<float>(std::clamp(layerIndex, 0, layerCount - 1));
}

float compute_curvature(const glm::vec2& A,
                        const glm::vec2& B,
                        const glm::vec2& C,
                        float t) {
    const glm::vec2 dP = 3.0f * A * t * t + 2.0f * B * t + C;
    const glm::vec2 d2P = 6.0f * A * t + 2.0f * B;
    const float crossMag = std::abs(dP.x * d2P.y - dP.y * d2P.x);

    const float velMag = glm::length(dP);
    const float velCubed = velMag * velMag * velMag;

    if (velCubed < 0.0001f) {
        return 0.0f;
    }

    return crossMag / velCubed;
}

glm::vec3 rgb_to_hsv(const glm::vec3& rgb) {
    const float maxV = std::max({rgb.r, rgb.g, rgb.b});
    const float minV = std::min({rgb.r, rgb.g, rgb.b});
    const float delta = maxV - minV;

    float h = 0.0f;
    if (delta > 1e-6f) {
        if (maxV == rgb.r) {
            h = std::fmod(((rgb.g - rgb.b) / delta), 6.0f);
        } else if (maxV == rgb.g) {
            h = ((rgb.b - rgb.r) / delta) + 2.0f;
        } else {
            h = ((rgb.r - rgb.g) / delta) + 4.0f;
        }
        h /= 6.0f;
        if (h < 0.0f) {
            h += 1.0f;
        }
    }

    const float s = maxV <= 1e-6f ? 0.0f : (delta / maxV);
    return glm::vec3(h, s, maxV);
}

glm::vec3 hsv_to_rgb(const glm::vec3& hsv) {
    const float h = hsv.x - std::floor(hsv.x);
    const float s = std::clamp(hsv.y, 0.0f, 1.0f);
    const float v = std::clamp(hsv.z, 0.0f, 1.0f);

    const float i = std::floor(h * 6.0f);
    const float f = h * 6.0f - i;
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - f * s);
    const float t = v * (1.0f - (1.0f - f) * s);

    switch (static_cast<int>(i) % 6) {
        case 0:
            return glm::vec3(v, t, p);
        case 1:
            return glm::vec3(q, v, p);
        case 2:
            return glm::vec3(p, v, t);
        case 3:
            return glm::vec3(p, q, v);
        case 4:
            return glm::vec3(t, p, v);
        default:
            return glm::vec3(v, p, q);
    }
}

} // namespace

float select_brush_texture_layer_index(LayerSelectionMode mode,
                                       int layerCount,
                                       float pressure,
                                       float speed,
                                       float strokeAngle,
                                       int* counter) {
    return select_layer_index(mode, layerCount, pressure, speed, strokeAngle, counter);
}

void reset_stroke_state(BrushStrokeState& state, int canvasWidth, int canvasHeight) {
    state.currentStroke.clear();
    state.inputHistory.clear();
    state.filteredPos = glm::vec2(0.0f);

    state.distanceRemainder = 0.0f;
    state.lastDrawnIndex = 0;
    state.smoothedSpeed = 0.0f;
    state.smoothedStrokeAngle = 0.0f;
    state.hasSmoothedStrokeAngle = false;
    state.lastRotationSampleTime = 0.0;
    state.strokeTotalDistance = 0.0f;

    state.strokeStamps.clear();
    state.lastRenderedStamp = 0;
    state.needsFadeOut = false;

    state.firstStampDeferred = false;
    state.deferredFirstPoint = StrokePoint();
    state.finishingStroke = false;

    state.lastAirbrushTime = 0.0;
    state.nextTimedDabTime = 0.0;
    state.hasMovementSinceTimedDab = false;
    state.lastStrokePoint = StrokePoint();
    state.lastRawInputPoint = StrokePoint();
    state.lastRawInputDistance = 0.0f;

    state.previousSmudgeDabPos = glm::vec2(0.0f);
    state.hasPreviousSmudgeDab = false;

    state.hasPreviousSoftMaskDab = false;
    state.previousSoftMaskPos = glm::vec2(0.0f);
    state.previousSoftMaskSize = 1.0f;
    state.previousSoftMaskOpacity = 1.0f;
    state.previousSoftMaskFlow = 1.0f;
    state.maskStampCounter = 0;

    state.dirtyMin = glm::vec2(static_cast<float>(canvasWidth), static_cast<float>(canvasHeight));
    state.dirtyMax = glm::vec2(0.0f);
    state.rngState = 0x6D2B79F5u;
}

float compute_start_fade_multiplier(float distanceFromStart,
                                    const FadeSettings& fade,
                                    float brushSize) {
    if (fade.fadeDistance <= 0.0f || std::abs(fade.start - 1.0f) < 0.001f) {
        return fade.start;
    }

    const float actualFadeDistance = fade.fadeDistance * brushSize;
    const float t = glm::clamp(distanceFromStart / actualFadeDistance, 0.0f, 1.0f);
    const float smoothT = t * t * (3.0f - 2.0f * t);
    return glm::mix(fade.start, 1.0f, smoothT);
}

float compute_end_fade_multiplier(float distanceFromStart,
                                  float totalDistance,
                                  const FadeSettings& fade,
                                  float brushSize) {
    if (fade.fadeDistance <= 0.0f || std::abs(fade.end - 1.0f) < 0.001f) {
        return 1.0f;
    }

    const float actualFadeDistance = fade.fadeDistance * brushSize;
    const float distanceFromEnd = totalDistance - distanceFromStart;
    if (distanceFromEnd >= actualFadeDistance) {
        return 1.0f;
    }

    const float t = glm::clamp(distanceFromEnd / actualFadeDistance, 0.0f, 1.0f);
    const float smoothT = t * t * (3.0f - 2.0f * t);
    return glm::mix(fade.end, 1.0f, smoothT);
}

float compute_curvature_spacing_factor(float curvature,
                                       float brushSize,
                                       float roundness) {
    if (roundness >= 0.95f) {
        return 1.0f;
    }

    const float halfWidth = brushSize * 0.5f;
    const float elongation = 1.0f - roundness;
    const float extraArcRate = curvature * halfWidth * elongation;
    const float spacingFactor = 1.0f / (1.0f + extraArcRate);
    return std::max(0.25f, spacingFactor);
}

BrushStampShape compute_brush_stamp_shape(const BrushSettings& settings,
                                          BrushStrokeState* state,
                                          glm::vec2 position,
                                          float pressure,
                                          float speed,
                                          float tiltMag,
                                          float distanceFromStart,
                                          float strokeAngle,
                                          const StrokePoint* sourcePoint,
                                          bool mutateRuntimeState) {
    const float clampedPressure = std::clamp(pressure, 0.0f, 1.0f);
    const float pressureSize = settings.size.compute(
        get_input_value(settings.size.source, pressure, speed, tiltMag));
    const float pressureOpacity = settings.opacity.compute(
        get_input_value(settings.opacity.source, pressure, speed, tiltMag));
    const float pressureFlow = settings.flow.compute(
        get_input_value(settings.flow.source, pressure, speed, tiltMag));
    const float dynamicHardness = settings.hardness.compute(
        get_input_value(settings.hardness.source, pressure, speed, tiltMag));
    const float dynamicSoftness = settings.softness.compute(
        get_input_value(settings.softness.source, pressure, speed, tiltMag));
    const float dynamicSharpness = settings.sharpness.compute(
        get_input_value(settings.sharpness.source, pressure, speed, tiltMag));

    const float ratioInput = get_input_value(settings.ratio.source, pressure, speed, tiltMag);
    const float dynamicRatio = settings.ratio.compute(ratioInput);

    const float brushBaseSize = settings.size.baseValue;
    const float sizeFadeMultiplier =
        compute_start_fade_multiplier(distanceFromStart, settings.sizeFade, brushBaseSize);
    const float opacityFadeMultiplier =
        compute_start_fade_multiplier(distanceFromStart, settings.opacityFade, brushBaseSize);

    const float finalSize = pressureSize * sizeFadeMultiplier * settings.textureScale;

    float finalOpacity = pressureOpacity * opacityFadeMultiplier;
    const float finalFlow = pressureFlow;

    if (settings.accumulationMode == AccumulationMode::Normal && finalOpacity > 0.0f &&
        finalOpacity < 0.999f) {
        const float spacingInput =
            get_input_value(settings.spacing.source, pressure, speed, tiltMag);
        const float spacingValue = settings.spacing.compute(spacingInput);
        const float spacingPx = compute_movement_spacing_px(
            spacingValue,
            settings.size.baseValue,
            finalSize,
            settings.dabsPerBasicRadius,
            settings.dabsPerActualRadius,
            1.0f);
        const float overlapRatio = std::clamp(finalSize / std::max(1.0f, spacingPx), 1.0f, 8.0f);
        if (overlapRatio > 1.1f) {
            const float overlapGuard =
                std::clamp((overlapRatio - 1.0f) / 3.0f, 0.0f, 1.0f);
            const float effectiveCount = 1.0f + overlapGuard * (overlapRatio - 1.0f);
            const float clampedOpacity = std::clamp(finalOpacity, 0.0f, 1.0f);
            finalOpacity = 1.0f - std::pow(1.0f - clampedOpacity, 1.0f / effectiveCount);
        }
    }

    glm::vec2 scatterOffset(0.0f);
    const float scatterAmount = settings.scatter.amount.compute(
        get_input_value(settings.scatter.amount.source, pressure, speed, tiltMag));
    if (mutateRuntimeState && scatterAmount > 0.0f) {
        const float scatterRange = finalSize * scatterAmount;
        const float randX = stroke_random_float_signed(state);
        const float randY = stroke_random_float_signed(state);
        if (settings.scatter.axisX) {
            scatterOffset.x = randX * scatterRange;
        }
        if (settings.scatter.axisY) {
            scatterOffset.y = randY * scatterRange;
        }
    }

    const float tiltAspect = std::max(0.1f, std::cos(glm::radians(tiltMag)));
    const float finalAspect = tiltAspect * dynamicRatio;

    float sensorAngle = 0.0f;
    switch (settings.rotationMode) {
        case RotationMode::Random:
            sensorAngle = mutateRuntimeState
                ? stroke_random_float(state) * static_cast<float>(TWO_PI)
                : 0.0f;
            break;
        case RotationMode::StrokeDirection:
            sensorAngle = strokeAngle;
            break;
        case RotationMode::DrawingAngle: {
            sensorAngle = strokeAngle;
            const float smoothSeconds = std::max(0.0f, settings.rotationSmoothingSeconds);
            if (smoothSeconds > 0.0f && sourcePoint != nullptr && state != nullptr) {
                float smoothedAngle = state->smoothedStrokeAngle;
                if (!state->hasSmoothedStrokeAngle || state->lastRotationSampleTime <= 0.0) {
                    smoothedAngle = sensorAngle;
                } else {
                    const double dtSeconds =
                        std::max(0.0, sourcePoint->timestamp - state->lastRotationSampleTime);
                    const float alpha = static_cast<float>(
                        1.0 - std::exp(-dtSeconds / static_cast<double>(smoothSeconds)));
                    smoothedAngle = filter_angle_radians(
                        state->smoothedStrokeAngle,
                        sensorAngle,
                        alpha);
                }
                if (mutateRuntimeState) {
                    state->smoothedStrokeAngle = smoothedAngle;
                    state->hasSmoothedStrokeAngle = true;
                    state->lastRotationSampleTime = sourcePoint->timestamp;
                }
                sensorAngle = smoothedAngle;
            }
            break;
        }
        case RotationMode::Ascension:
            if (sourcePoint != nullptr &&
                (sourcePoint->inputFlags & ENGINE_POINTER_INPUT_FLAG_HAS_ORIENTATION_RADIANS) !=
                    0u) {
                sensorAngle = sourcePoint->orientationRadians;
            } else {
                sensorAngle = std::atan2(
                    glm::radians(sourcePoint ? sourcePoint->tilt.y : 0.0f),
                    glm::radians(sourcePoint ? sourcePoint->tilt.x : 0.0f));
            }
            break;
        case RotationMode::Fixed:
        default:
            break;
    }
    float baseRot = settings.angle + sensorAngle;

    const float rotAmountInput =
        get_input_value(settings.rotationAmount.source, pressure, speed, tiltMag);
    const float rotMultiplier = settings.rotationAmount.compute(rotAmountInput);
    baseRot *= rotMultiplier;

    float flipH = 0.0f;
    float flipV = 0.0f;
    if (mutateRuntimeState && settings.mirror.horizontalEnabled) {
        const float mirrorProb = settings.mirror.sensor.compute(
            get_input_value(settings.mirror.sensor.source, pressure, speed, tiltMag));
        if (stroke_random_float(state) < mirrorProb * 0.5f) {
            flipH = 1.0f;
        }
    }
    if (mutateRuntimeState && settings.mirror.verticalEnabled) {
        const float mirrorProb = settings.mirror.sensor.compute(
            get_input_value(settings.mirror.sensor.source, pressure, speed, tiltMag));
        if (stroke_random_float(state) < mirrorProb * 0.5f) {
            flipV = 1.0f;
        }
    }

    float layerIndex = 0.0f;
    if (state != nullptr && state->runtimeResources != nullptr &&
        state->runtimeResources->brushTextureArray &&
        state->runtimeResources->brushTextureArray->isValid()) {
        const int layerCount = state->runtimeResources->brushTextureArray->getLayerCount();
        if (state->runtimeResources->gihDimensions.empty()) {
            switch (state->runtimeResources->layerSelection) {
                case LayerSelectionMode::Random:
                    layerIndex = mutateRuntimeState
                        ? static_cast<float>(stroke_random_index(state, layerCount))
                        : 0.0f;
                    break;
                case LayerSelectionMode::Incremental:
                    layerIndex =
                        static_cast<float>(state->runtimeResources->stampCounter % layerCount);
                    if (mutateRuntimeState) {
                        state->runtimeResources->stampCounter++;
                    }
                    break;
                case LayerSelectionMode::Pressure:
                    layerIndex = std::floor(clampedPressure * (layerCount - 1));
                    break;
                case LayerSelectionMode::Velocity:
                    layerIndex = std::floor(speed * (layerCount - 1));
                    break;
                case LayerSelectionMode::Angular: {
                    const float normalizedAngle =
                        (strokeAngle + static_cast<float>(PI)) / static_cast<float>(TWO_PI);
                    layerIndex = std::floor(normalizedAngle * (layerCount - 1));
                    break;
                }
            }
            layerIndex = std::clamp(layerIndex, 0.0f, static_cast<float>(layerCount - 1));
        } else {
            int finalIndex = 0;
            int stride = 1;

            if (mutateRuntimeState &&
                state->runtimeResources->dimensionCounters.size() !=
                    state->runtimeResources->gihDimensions.size()) {
                state->runtimeResources->dimensionCounters.resize(
                    state->runtimeResources->gihDimensions.size(),
                    0);
            }

            for (int d = static_cast<int>(state->runtimeResources->gihDimensions.size()) - 1;
                 d >= 0;
                 --d) {
                const auto& dim = state->runtimeResources->gihDimensions[d];
                const int rank = dim.rank;
                if (rank <= 0) {
                    continue;
                }

                int dimIndex = 0;
                switch (dim.selection) {
                    case LayerSelectionMode::Random:
                        dimIndex = mutateRuntimeState ? stroke_random_index(state, rank) : 0;
                        break;
                    case LayerSelectionMode::Incremental:
                        if (d < static_cast<int>(state->runtimeResources->dimensionCounters.size())) {
                            dimIndex = state->runtimeResources->dimensionCounters[d];
                            if (mutateRuntimeState) {
                                state->runtimeResources->dimensionCounters[d] =
                                    (dimIndex + 1) % rank;
                            }
                        }
                        break;
                    case LayerSelectionMode::Pressure:
                        dimIndex = static_cast<int>(std::floor(clampedPressure * (rank - 0.01f)));
                        break;
                    case LayerSelectionMode::Velocity:
                        dimIndex = static_cast<int>(std::floor(speed * (rank - 0.01f)));
                        break;
                    case LayerSelectionMode::Angular: {
                        const float normalizedAngle =
                            (strokeAngle + static_cast<float>(PI)) / static_cast<float>(TWO_PI);
                        dimIndex =
                            static_cast<int>(std::floor(normalizedAngle * (rank - 0.01f)));
                        break;
                    }
                }
                dimIndex = std::clamp(dimIndex, 0, rank - 1);
                finalIndex += dimIndex * stride;
                stride *= rank;
            }

            layerIndex = static_cast<float>(finalIndex);
            if (layerIndex >= layerCount) {
                layerIndex = static_cast<float>(layerCount - 1);
            }
        }
    }

    BrushStampShape shape;
    shape.position = glm::vec2(position.x + scatterOffset.x, position.y + scatterOffset.y);
    shape.size = finalSize;
    shape.opacity = finalOpacity;
    shape.flow = finalFlow;
    shape.rotation = baseRot;
    shape.aspect = finalAspect;
    shape.layerIndex = layerIndex;
    shape.flipH = flipH;
    shape.flipV = flipV;
    shape.hardness = dynamicHardness;
    shape.softness = dynamicSoftness;
    shape.sharpness = dynamicSharpness;
    return shape;
}

float emit_brush_stamp(const BrushSettings& settings,
                       BrushStrokeState& state,
                       std::vector<std::uint32_t>& packedOut,
                       glm::vec2 position,
                       float pressure,
                       float speed,
                       float tiltMag,
                       float distanceFromStart,
                       float strokeAngle,
                       const StrokePoint* sourcePoint) {
    const float clampedPressure = std::clamp(pressure, 0.0f, 1.0f);

    const auto compute_pressure_flagged = [&](const ParameterSettings& parameter,
                                              bool pressureFlag) -> float {
        if (pressureFlag) {
            return parameter.baseValue * clampedPressure;
        }
        return parameter.compute(get_input_value(parameter.source, pressure, speed, tiltMag));
    };

    const BrushStampShape shape = compute_brush_stamp_shape(
        settings,
        &state,
        position,
        pressure,
        speed,
        tiltMag,
        distanceFromStart,
        strokeAngle,
        sourcePoint,
        true);
    const glm::vec2 finalPos = shape.position;
    const float finalSize = shape.size;
    const float finalOpacity = shape.opacity;
    const float finalFlow = shape.flow;
    const float baseRot = shape.rotation;
    const float finalAspect = shape.aspect;
    const float layerIndex = shape.layerIndex;
    const float flipH = shape.flipH;
    const float flipV = shape.flipV;
    const float materialHardness = std::clamp(shape.hardness, 0.0f, 1.0f);
    const float materialSoftness = std::clamp(shape.softness, 0.0f, 1.0f);
    const float materialSharpness = std::clamp(shape.sharpness, 0.0f, 32.0f);

    glm::vec4 paintColor(settings.color);
    float mixAmount = 0.0f;
    float darkenAmount = 0.0f;
    float smudgePickup = 0.0f;
    float smudgeLength = 0.0f;
    float smudgeRadius = 0.0f;
    float smudgeColorBlend = 1.0f;
    glm::vec2 previousDabOffset(0.0f);
    glm::vec2 strokeDirection(1.0f, 0.0f);

    if (state.scratchStoresColor) {
        glm::vec3 paintRgb = glm::vec3(settings.color);
        glm::vec3 paintHsv = rgb_to_hsv(paintRgb);
        paintHsv.x = paintHsv.x + compute_pressure_flagged(
                                     settings.colorDynamics.hue,
                                     settings.colorDynamics.pressureHue);
        paintHsv.x -= std::floor(paintHsv.x);
        paintHsv.y = std::clamp(
            paintHsv.y + compute_pressure_flagged(
                             settings.colorDynamics.saturation,
                             settings.colorDynamics.pressureSaturation),
            0.0f,
            1.0f);
        paintHsv.z = std::clamp(
            paintHsv.z + compute_pressure_flagged(
                             settings.colorDynamics.value,
                             settings.colorDynamics.pressureValue),
            0.0f,
            1.0f);
        paintRgb = hsv_to_rgb(paintHsv);
        paintColor = glm::vec4(paintRgb, std::clamp(settings.color.a, 0.0f, 1.0f));

        mixAmount = std::clamp(
            compute_pressure_flagged(settings.colorMix.mix, settings.colorMix.pressureMix),
            0.0f,
            1.0f);
        darkenAmount = std::clamp(
            compute_pressure_flagged(
                settings.colorMix.darken,
                settings.colorMix.pressureDarken),
            0.0f,
            1.0f);

        if (settings.type == BrushType::Blur) {
            smudgePickup = std::clamp(
                settings.blur.strength.compute(
                    get_input_value(settings.blur.strength.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
            smudgeRadius = std::clamp(
                settings.blur.radius.compute(
                    get_input_value(settings.blur.radius.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
        } else if (settings.type == BrushType::Liquify) {
            smudgePickup = std::clamp(
                settings.liquify.strength.compute(
                    get_input_value(
                        settings.liquify.strength.source,
                        pressure,
                        speed,
                        tiltMag)),
                0.0f,
                1.0f);
            smudgeRadius = std::clamp(
                settings.liquify.radius.compute(
                    get_input_value(
                        settings.liquify.radius.source,
                        pressure,
                        speed,
                        tiltMag)),
                0.0f,
                1.0f);
        } else {
            smudgePickup = std::clamp(
                settings.smudge.pickup.compute(
                    get_input_value(settings.smudge.pickup.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
            smudgeLength = std::clamp(
                settings.smudge.length.compute(
                    get_input_value(settings.smudge.length.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
            smudgeRadius = std::clamp(
                settings.smudge.radius.compute(
                    get_input_value(settings.smudge.radius.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
            smudgeColorBlend = std::clamp(
                settings.smudge.colorBlend.compute(
                    get_input_value(settings.smudge.colorBlend.source, pressure, speed, tiltMag)),
                0.0f,
                1.0f);
        }

        strokeDirection = glm::vec2(std::cos(strokeAngle), std::sin(strokeAngle));
        if (glm::dot(strokeDirection, strokeDirection) < 1e-6f) {
            strokeDirection = glm::vec2(1.0f, 0.0f);
        } else {
            strokeDirection = glm::normalize(strokeDirection);
        }
    }

    const bool sweptSoftMask = state.usesSweptSoftMask;
    const glm::vec2 softSegmentStart =
        state.hasPreviousSoftMaskDab ? state.previousSoftMaskPos : finalPos;
    const float softSegmentStartSize =
        state.hasPreviousSoftMaskDab ? state.previousSoftMaskSize : finalSize;
    const float softSegmentStartOpacity =
        state.hasPreviousSoftMaskDab ? state.previousSoftMaskOpacity : finalOpacity;
    const float softSegmentStartFlow =
        state.hasPreviousSoftMaskDab ? state.previousSoftMaskFlow : finalFlow;

    const bool firstSmudgeStamp =
        (settings.type == BrushType::Smudge ||
         (settings.type == BrushType::Liquify &&
          settings.liquify.mode == LiquifyMode::Push)) &&
        !state.hasPreviousSmudgeDab;
    if (settings.type == BrushType::Smudge ||
        settings.type == BrushType::Blur ||
        settings.type == BrushType::Liquify) {
        if (state.hasPreviousSmudgeDab) {
            previousDabOffset = state.previousSmudgeDabPos - finalPos;
        }
        state.previousSmudgeDabPos = finalPos;
        state.hasPreviousSmudgeDab = true;
    }

    if (sweptSoftMask) {
        const float radius = std::max(softSegmentStartSize, finalSize) * 0.5f + 10.0f;
        state.dirtyMin = glm::min(state.dirtyMin, glm::min(softSegmentStart, finalPos) - radius);
        state.dirtyMax = glm::max(state.dirtyMax, glm::max(softSegmentStart, finalPos) + radius);
    } else {
        const float radius = finalSize * 0.5f + 10.0f;
        state.dirtyMin = glm::min(state.dirtyMin, finalPos - radius);
        state.dirtyMax = glm::max(state.dirtyMax, finalPos + radius);
    }

    float maskLayerIndex = 0.0f;
    float maskScale = 1.0f;
    float maskRotation = 0.0f;
    float maskOpacity = 1.0f;
    float maskFlow = 1.0f;
    float maskRatio = 1.0f;
    glm::vec2 maskScatter(0.0f);
    float maskFlipH = 0.0f;
    float maskFlipV = 0.0f;

    if (settings.maskingBrush.enabled) {
        if (settings.maskingBrush.useMasterSize) {
            maskScale = settings.maskingBrush.masterSizeCoeff;
            if (settings.maskingBrush.pressureSize) {
                maskScale *= clampedPressure;
            }
        } else {
            maskScale = compute_parameter_with_pressure_override(
                settings.maskingBrush.maskSize,
                settings.maskingBrush.pressureSize,
                pressure,
                speed,
                tiltMag);
        }
        maskScale = std::max(0.0f, maskScale);

        maskOpacity = std::clamp(
            settings.maskingBrush.maskOpacity.compute(
                get_input_value(settings.maskingBrush.maskOpacity.source, pressure, speed, tiltMag)),
            0.0f,
            1.0f);
        maskFlow = std::clamp(
            settings.maskingBrush.maskFlow.compute(
                get_input_value(settings.maskingBrush.maskFlow.source, pressure, speed, tiltMag)),
            0.0f,
            1.0f);
        maskRatio = std::max(
            0.01f,
            compute_parameter_with_pressure_override(
                settings.maskingBrush.maskRatio,
                settings.maskingBrush.pressureRatio,
                pressure,
                speed,
                tiltMag));

        const float maskScatterAmount = std::max(
            0.0f,
            compute_parameter_with_pressure_override(
                settings.maskingBrush.maskScatter,
                settings.maskingBrush.pressureScatter,
                pressure,
                speed,
                tiltMag));
        if (maskScatterAmount > 0.0f) {
            maskScatter = glm::vec2(
                stroke_random_float_signed(&state) * maskScatterAmount,
                stroke_random_float_signed(&state) * maskScatterAmount);
        }

        maskRotation = settings.maskingBrush.maskAngle;
        maskRotation +=
            compute_parameter_with_pressure_override(
                settings.maskingBrush.maskRotation,
                settings.maskingBrush.pressureRotation,
                pressure,
                speed,
                tiltMag) *
            static_cast<float>(TWO_PI);

        if (settings.maskingBrush.maskMirror.horizontalEnabled) {
            const float mirrorProb = compute_parameter_with_pressure_override(
                settings.maskingBrush.maskMirror.sensor,
                settings.maskingBrush.pressureMirror,
                pressure,
                speed,
                tiltMag);
            if (stroke_random_float(&state) < mirrorProb * 0.5f) {
                maskFlipH = 1.0f;
            }
        }
        if (settings.maskingBrush.maskMirror.verticalEnabled) {
            const float mirrorProb = compute_parameter_with_pressure_override(
                settings.maskingBrush.maskMirror.sensor,
                settings.maskingBrush.pressureMirror,
                pressure,
                speed,
                tiltMag);
            if (stroke_random_float(&state) < mirrorProb * 0.5f) {
                maskFlipV = 1.0f;
            }
        }

        if (state.runtimeResources != nullptr && state.runtimeResources->maskTextureArray &&
            state.runtimeResources->maskTextureArray->isValid()) {
            const int maskLayerCount = state.runtimeResources->maskTextureArray->getLayerCount();
            if (maskLayerCount > 0) {
                maskLayerIndex = select_layer_index(
                    state.runtimeResources->maskLayerSelection,
                    maskLayerCount,
                    clampedPressure,
                    speed,
                    strokeAngle,
                    &state.maskStampCounter);
            }
        }
    }

    const std::uint16_t dabSeed =
        static_cast<std::uint16_t>(next_stroke_random(&state) & 0x3FFFu);
    const float effectiveSmudgePickup = firstSmudgeStamp ? 0.0f : smudgePickup;

    if (state.needsFadeOut) {
        BrushStamp stamp;
        stamp.position = finalPos;
        stamp.size = finalSize;
        stamp.flow = finalFlow;
        stamp.opacity = finalOpacity;
        stamp.rotation = baseRot;
        stamp.aspect = finalAspect;
        stamp.layerIndex = layerIndex;
        stamp.flipH = flipH;
        stamp.flipV = flipV;
        stamp.hardness = materialHardness;
        stamp.softness = materialSoftness;
        stamp.sharpness = materialSharpness;
        stamp.maskLayerIndex = maskLayerIndex;
        stamp.maskScale = maskScale;
        stamp.maskRotation = maskRotation;
        stamp.maskOpacity = maskOpacity;
        stamp.maskFlow = maskFlow;
        stamp.maskRatio = maskRatio;
        stamp.maskScatter = maskScatter;
        stamp.maskFlipH = maskFlipH;
        stamp.maskFlipV = maskFlipV;
        stamp.paintColor = paintColor;
        stamp.mixAmount = mixAmount;
        stamp.darkenAmount = darkenAmount;
        stamp.smudgePickup = effectiveSmudgePickup;
        stamp.smudgeLength = smudgeLength;
        stamp.smudgeRadius = smudgeRadius;
        stamp.smudgeColorBlend = smudgeColorBlend;
        stamp.previousDabOffset = previousDabOffset;
        stamp.strokeDirection = strokeDirection;
        stamp.seed = dabSeed;
        stamp.distance = distanceFromStart;
        state.strokeStamps.push_back(stamp);
    } else {
        if (sweptSoftMask) {
            append_packed_soft_segment(
                packedOut,
                softSegmentStart,
                finalPos,
                softSegmentStartSize,
                finalSize,
                softSegmentStartOpacity,
                softSegmentStartFlow,
                finalOpacity,
                finalFlow);
        } else if (state.scratchStoresColor) {
            if (settings.type == BrushType::Blur) {
                append_packed_blur_stamp(
                    packedOut,
                    finalPos,
                    finalSize,
                    baseRot,
                    maskRotation,
                    finalOpacity,
                    finalFlow,
                    finalAspect,
                    maskScale,
                    layerIndex,
                    maskLayerIndex,
                    flipH,
                    flipV,
                    effectiveSmudgePickup,
                    smudgeRadius,
                    materialHardness,
                    materialSoftness,
                    materialSharpness,
                    maskOpacity,
                    maskFlow,
                    maskRatio,
                    maskScatter,
                    maskFlipH,
                    maskFlipV,
                    dabSeed);
            } else if (settings.type == BrushType::Liquify) {
                const int liquify_mode = std::clamp(
                    static_cast<int>(settings.liquify.mode),
                    static_cast<int>(LiquifyMode::Push),
                    static_cast<int>(LiquifyMode::Bloat));
                append_packed_smudge_stamp(
                    packedOut,
                    finalPos,
                    finalSize,
                    baseRot,
                    maskRotation,
                    finalOpacity,
                    finalFlow,
                    finalAspect,
                    maskScale,
                    layerIndex,
                    maskLayerIndex,
                    flipH,
                    flipV,
                    glm::vec4(0.0f),
                    effectiveSmudgePickup,
                    static_cast<float>(liquify_mode) * 0.25f,
                    smudgeRadius,
                    0.0f,
                    strokeDirection,
                    previousDabOffset,
                    materialHardness,
                    materialSoftness,
                    materialSharpness,
                    maskOpacity,
                    maskFlow,
                    maskRatio,
                    maskScatter,
                    maskFlipH,
                    maskFlipV,
                    dabSeed);
            } else if (settings.type == BrushType::Smudge) {
                append_packed_smudge_stamp(
                    packedOut,
                    finalPos,
                    finalSize,
                    baseRot,
                    maskRotation,
                    finalOpacity,
                    finalFlow,
                    finalAspect,
                    maskScale,
                    layerIndex,
                    maskLayerIndex,
                    flipH,
                    flipV,
                    paintColor,
                    effectiveSmudgePickup,
                    smudgeLength,
                    smudgeRadius,
                    smudgeColorBlend,
                    strokeDirection,
                    previousDabOffset,
                    materialHardness,
                    materialSoftness,
                    materialSharpness,
                    maskOpacity,
                    maskFlow,
                    maskRatio,
                    maskScatter,
                    maskFlipH,
                    maskFlipV,
                    dabSeed);
            } else if (!settings.colorMix.isDefault()) {
                append_packed_color_mix_stamp(
                    packedOut,
                    finalPos,
                    finalSize,
                    baseRot,
                    maskRotation,
                    finalOpacity,
                    finalFlow,
                    finalAspect,
                    maskScale,
                    layerIndex,
                    maskLayerIndex,
                    flipH,
                    flipV,
                    paintColor,
                    mixAmount,
                    darkenAmount,
                    materialHardness,
                    materialSoftness,
                    materialSharpness,
                    maskOpacity,
                    maskFlow,
                    maskRatio,
                    maskScatter,
                    maskFlipH,
                    maskFlipV,
                    dabSeed);
            } else {
                append_packed_color_stamp(
                    packedOut,
                    finalPos,
                    finalSize,
                    baseRot,
                    maskRotation,
                    finalOpacity,
                    finalFlow,
                    finalAspect,
                    maskScale,
                    layerIndex,
                    maskLayerIndex,
                    flipH,
                    flipV,
                    paintColor,
                    materialHardness,
                    materialSoftness,
                    materialSharpness,
                    maskOpacity,
                    maskFlow,
                    maskRatio,
                    maskScatter,
                    maskFlipH,
                    maskFlipV,
                    dabSeed);
            }
        } else {
            append_packed_coverage_stamp(
                packedOut,
                finalPos,
                finalSize,
                baseRot,
                maskRotation,
                finalOpacity,
                finalFlow,
                finalAspect,
                maskScale,
                layerIndex,
                maskLayerIndex,
                flipH,
                flipV,
                materialHardness,
                materialSoftness,
                materialSharpness,
                maskOpacity,
                maskFlow,
                maskRatio,
                maskScatter,
                maskFlipH,
                maskFlipV,
                dabSeed);
        }
    }

    if (sweptSoftMask) {
        state.previousSoftMaskPos = finalPos;
        state.previousSoftMaskSize = finalSize;
        state.previousSoftMaskOpacity = finalOpacity;
        state.previousSoftMaskFlow = finalFlow;
        state.hasPreviousSoftMaskDab = true;
    }

    return finalSize;
}

void sample_stroke_segment_catmull_rom(const BrushSettings& settings,
                                       BrushStrokeState& state,
                                       const StrokePoint& p0,
                                       const StrokePoint& p1,
                                       const StrokePoint& p2,
                                       const StrokePoint& p3,
                                       std::vector<std::uint32_t>& packedOut) {
    const glm::vec2 A =
        0.5f * (-p0.position + 3.0f * p1.position - 3.0f * p2.position + p3.position);
    const glm::vec2 B =
        0.5f * (2.0f * p0.position - 5.0f * p1.position + 4.0f * p2.position - p3.position);
    const glm::vec2 C = 0.5f * (p2.position - p0.position);
    const glm::vec2 D = p1.position;

    const float startPressure = p1.pressure;
    const float endPressure = p2.pressure;
    const glm::vec2 startTilt = p1.tilt;
    const glm::vec2 endTilt = p2.tilt;

    const float deltaPressure = endPressure - startPressure;
    const float segmentLength = glm::distance(p1.position, p2.position);

    const float speed1 = normalize_speed(calculate_speed(p0, p2));
    const float speed2 = normalize_speed(calculate_speed(p1, p3));

    if (segmentLength < 0.0001f) {
        return;
    }

    const float segmentStartDistance = state.strokeTotalDistance;

    const float startSizeVal = settings.size.compute(
        get_input_value(settings.size.source, startPressure, speed1, glm::length(startTilt)));
    const float spacingInput =
        get_input_value(settings.spacing.source, startPressure, speed1, 0.0f);
    const float spacingValue = settings.spacing.compute(spacingInput);
    float currentSpacing = compute_movement_spacing_px(
        spacingValue,
        settings.size.baseValue,
        startSizeVal,
        settings.dabsPerBasicRadius,
        settings.dabsPerActualRadius,
        1.0f);
    currentSpacing = apply_source_driven_realtime_spacing_floor(
        settings,
        currentSpacing,
        startSizeVal);

    const float invSegmentLength = 1.0f / segmentLength;
    float d = currentSpacing - state.distanceRemainder;
    float lastD = -state.distanceRemainder;

    if (settings.dabsPerSecond > 0.0f && p2.timestamp > p1.timestamp) {
        const double interval = 1.0 / static_cast<double>(settings.dabsPerSecond);
        if (state.nextTimedDabTime <= 0.0) {
            state.nextTimedDabTime = p1.timestamp + interval;
        }

        while (state.nextTimedDabTime <= p2.timestamp) {
            if (state.nextTimedDabTime < p1.timestamp) {
                state.nextTimedDabTime += interval;
                continue;
            }

            const float timedT = static_cast<float>(
                (state.nextTimedDabTime - p1.timestamp) / (p2.timestamp - p1.timestamp));
            const float clampedTimedT = std::clamp(timedT, 0.0f, 1.0f);
            const glm::vec2 timedPos =
                ((A * clampedTimedT + B) * clampedTimedT + C) * clampedTimedT + D;
            const float timedPressure = startPressure + deltaPressure * clampedTimedT;
            const float timedSpeed = glm::mix(speed1, speed2, clampedTimedT);
            const glm::vec2 timedTangent =
                3.0f * A * clampedTimedT * clampedTimedT + 2.0f * B * clampedTimedT + C;
            const float timedAngle = std::atan2(timedTangent.y, timedTangent.x);
            state.smoothedStrokeAngle = timedAngle;
            state.hasSmoothedStrokeAngle = true;
            const glm::vec2 timedTilt = glm::mix(startTilt, endTilt, clampedTimedT);
            const float timedTiltMag = glm::length(timedTilt);
            const float timedOrientation =
                glm::mix(p1.orientationRadians, p2.orientationRadians, clampedTimedT);
            const float timedTiltRadians =
                glm::mix(p1.tiltRadians, p2.tiltRadians, clampedTimedT);
            const std::uint32_t timedFlags = p1.inputFlags | p2.inputFlags;
            StrokePoint timedPoint(
                timedPos,
                timedPressure,
                timedTilt,
                timedOrientation,
                timedTiltRadians,
                timedFlags,
                p1.timestamp +
                    (p2.timestamp - p1.timestamp) * static_cast<double>(clampedTimedT));
            const float timedDistance = segmentStartDistance + segmentLength * clampedTimedT;

            emit_brush_stamp(
                settings,
                state,
                packedOut,
                timedPos,
                timedPressure,
                timedSpeed,
                timedTiltMag,
                timedDistance,
                timedAngle,
                &timedPoint);
            state.lastAirbrushTime = state.nextTimedDabTime;
            state.nextTimedDabTime += interval;
            state.hasMovementSinceTimedDab = false;
        }
    }

    while (d <= segmentLength) {
        const float t = d * invSegmentLength;

        const glm::vec2 pos = ((A * t + B) * t + C) * t + D;

        const float pressure = startPressure + deltaPressure * t;
        const float rawSpeedT = glm::mix(speed1, speed2, t);

        float adaptiveAlpha = 0.5f;
        if (settings.precision.autoSmoothing) {
            const float speedDelta = std::abs(rawSpeedT - state.smoothedSpeed);
            const float responsiveness = std::clamp(speedDelta / 0.2f, 0.0f, 1.0f);
            adaptiveAlpha = glm::mix(0.04f, 0.45f, responsiveness);
        }

        state.smoothedSpeed = glm::mix(state.smoothedSpeed, rawSpeedT, adaptiveAlpha);
        const float currentSpeedT = state.smoothedSpeed;

        const glm::vec2 tangent = 3.0f * A * t * t + 2.0f * B * t + C;
        const float tangentAngle = std::atan2(tangent.y, tangent.x);
        state.smoothedStrokeAngle = tangentAngle;
        state.hasSmoothedStrokeAngle = true;

        const glm::vec2 tilt = glm::mix(startTilt, endTilt, t);
        const float tiltMag = glm::length(tilt);
        const float orientation = glm::mix(p1.orientationRadians, p2.orientationRadians, t);
        const float tiltRadians = glm::mix(p1.tiltRadians, p2.tiltRadians, t);
        const std::uint32_t inputFlags = p1.inputFlags | p2.inputFlags;
        const double sampleTimestamp =
            p1.timestamp + (p2.timestamp - p1.timestamp) * static_cast<double>(t);
        StrokePoint samplePoint(
            pos,
            pressure,
            tilt,
            orientation,
            tiltRadians,
            inputFlags,
            sampleTimestamp);

        const float stampDistance = segmentStartDistance + d;
        const float curvature = compute_curvature(A, B, C, t);
        const float finalSize = emit_brush_stamp(
            settings,
            state,
            packedOut,
            pos,
            pressure,
            currentSpeedT,
            tiltMag,
            stampDistance,
            tangentAngle,
            &samplePoint);

        const float curvatureFactor =
            compute_curvature_spacing_factor(curvature, finalSize, settings.ratio.baseValue);

        const float stampSpacingInput =
            get_input_value(settings.spacing.source, pressure, currentSpeedT, tiltMag);
        const float stampSpacingValue = settings.spacing.compute(stampSpacingInput);
        currentSpacing = compute_movement_spacing_px(
            stampSpacingValue,
            settings.size.baseValue,
            finalSize,
            settings.dabsPerBasicRadius,
            settings.dabsPerActualRadius,
            curvatureFactor);
        currentSpacing = apply_source_driven_realtime_spacing_floor(
            settings,
            currentSpacing,
            finalSize);

        lastD = d;
        d += currentSpacing;
    }

    state.distanceRemainder = segmentLength - lastD;
    state.strokeTotalDistance += segmentLength;
}

void emit_timed_dab_if_due(const BrushSettings& settings,
                           BrushStrokeState& state,
                           double currentTimeSeconds,
                           std::vector<std::uint32_t>& packedOut) {
    const bool hasTimedSpacing = settings.dabsPerSecond > 0.0f;
    const float rate = hasTimedSpacing
        ? settings.dabsPerSecond
        : (settings.airbrush.enabled ? settings.airbrush.rate : 0.0f);
    if (rate <= 0.0f) {
        return;
    }

    const bool canStationaryBuild = hasTimedSpacing
        ? !state.hasMovementSinceTimedDab
        : (settings.airbrush.ignoreSpacing || state.hasMovementSinceTimedDab);
    if (!canStationaryBuild) {
        return;
    }

    const double interval = 1.0 / static_cast<double>(rate);
    if (state.nextTimedDabTime <= 0.0) {
        state.lastAirbrushTime = currentTimeSeconds;
        state.nextTimedDabTime = currentTimeSeconds + interval;
    }

    while (currentTimeSeconds >= state.nextTimedDabTime) {
        const StrokePoint& point = state.lastStrokePoint;
        const float tiltMag = glm::length(point.tilt);

        float strokeAngle = 0.0f;
        if (state.currentStroke.size() >= 2) {
            const std::size_t last = state.currentStroke.size() - 1;
            glm::vec2 direction =
                state.currentStroke[last].position - state.currentStroke[last - 1].position;
            if (glm::length(direction) > 0.1f) {
                strokeAngle = std::atan2(direction.y, direction.x);
            } else if (state.hasSmoothedStrokeAngle) {
                strokeAngle = state.smoothedStrokeAngle;
            }
        } else if (state.hasSmoothedStrokeAngle) {
            strokeAngle = state.smoothedStrokeAngle;
        }

        emit_brush_stamp(
            settings,
            state,
            packedOut,
            point.position,
            point.pressure,
            0.0f,
            tiltMag,
            state.strokeTotalDistance,
            strokeAngle,
            &point);

        state.lastAirbrushTime = state.nextTimedDabTime;
        state.nextTimedDabTime += interval;
        state.hasMovementSinceTimedDab = false;
    }
}

} // namespace AnimationAPP
