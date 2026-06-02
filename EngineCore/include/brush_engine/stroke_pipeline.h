#pragma once

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace AnimationAPP {

struct BrushStamp {
    glm::vec2 position = glm::vec2(0.0f);
    float size = 1.0f;
    float flow = 1.0f;
    float opacity = 1.0f;
    float rotation = 0.0f;
    float aspect = 1.0f;
    float layerIndex = 0.0f;
    float flipH = 0.0f;
    float flipV = 0.0f;
    float hardness = 1.0f;
    float softness = 0.0f;
    float sharpness = 8.0f;
    float maskLayerIndex = 0.0f;
    float maskScale = 1.0f;
    float maskRotation = 0.0f;
    float maskOpacity = 1.0f;
    float maskFlow = 1.0f;
    float maskRatio = 1.0f;
    glm::vec2 maskScatter = glm::vec2(0.0f);
    float maskFlipH = 0.0f;
    float maskFlipV = 0.0f;
    glm::vec4 paintColor = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    float mixAmount = 0.0f;
    float darkenAmount = 0.0f;
    float smudgePickup = 0.0f;
    float smudgeLength = 0.0f;
    float smudgeRadius = 0.0f;
    float smudgeColorBlend = 1.0f;
    glm::vec2 previousDabOffset = glm::vec2(0.0f);
    glm::vec2 strokeDirection = glm::vec2(1.0f, 0.0f);
    std::uint16_t seed = 0u;
    float distance = 0.0f;
};

struct BrushStampShape {
    glm::vec2 position = glm::vec2(0.0f);
    float size = 1.0f;
    float opacity = 1.0f;
    float flow = 1.0f;
    float rotation = 0.0f;
    float aspect = 1.0f;
    float layerIndex = 0.0f;
    float flipH = 0.0f;
    float flipV = 0.0f;
    float hardness = 1.0f;
    float softness = 0.0f;
    float sharpness = 8.0f;
};

struct BrushStrokeState {
    std::vector<StrokePoint> currentStroke;
    std::deque<StrokePoint> inputHistory;
    glm::vec2 filteredPos = glm::vec2(0.0f);

    float distanceRemainder = 0.0f;
    std::size_t lastDrawnIndex = 0;
    float smoothedSpeed = 0.0f;
    float smoothedStrokeAngle = 0.0f;
    bool hasSmoothedStrokeAngle = false;
    double lastRotationSampleTime = 0.0;
    float strokeTotalDistance = 0.0f;

    std::vector<BrushStamp> strokeStamps;
    std::size_t lastRenderedStamp = 0;
    bool needsFadeOut = false;

    bool firstStampDeferred = false;
    StrokePoint deferredFirstPoint;
    bool finishingStroke = false;

    double lastAirbrushTime = 0.0;
    double nextTimedDabTime = 0.0;
    bool hasMovementSinceTimedDab = false;
    StrokePoint lastStrokePoint;
    StrokePoint lastRawInputPoint;
    float lastRawInputDistance = 0.0f;

    glm::vec2 previousSmudgeDabPos = glm::vec2(0.0f);
    bool hasPreviousSmudgeDab = false;

    bool hasPreviousSoftMaskDab = false;
    glm::vec2 previousSoftMaskPos = glm::vec2(0.0f);
    float previousSoftMaskSize = 1.0f;
    float previousSoftMaskOpacity = 1.0f;
    float previousSoftMaskFlow = 1.0f;
    int maskStampCounter = 0;

    glm::vec2 dirtyMin = glm::vec2(0.0f);
    glm::vec2 dirtyMax = glm::vec2(0.0f);

    BrushRuntimeResources* runtimeResources = nullptr;
    bool scratchStoresColor = false;
    bool usesSweptSoftMask = false;
    std::uint32_t rngState = 0x6D2B79F5u;
};

void reset_stroke_state(BrushStrokeState& state, int canvasWidth, int canvasHeight);

float compute_start_fade_multiplier(float distanceFromStart,
                                    const FadeSettings& fade,
                                    float brushSize);

float compute_end_fade_multiplier(float distanceFromStart,
                                  float totalDistance,
                                  const FadeSettings& fade,
                                  float brushSize);

float compute_curvature_spacing_factor(float curvature,
                                       float brushSize,
                                       float roundness);

float select_brush_texture_layer_index(LayerSelectionMode mode,
                                       int layerCount,
                                       float pressure,
                                       float speed,
                                       float strokeAngle,
                                       int* counter);

BrushStampShape compute_brush_stamp_shape(const BrushSettings& settings,
                                          BrushStrokeState* state,
                                          glm::vec2 position,
                                          float pressure,
                                          float speed,
                                          float tiltMag,
                                          float distanceFromStart,
                                          float strokeAngle,
                                          const StrokePoint* sourcePoint,
                                          bool mutateRuntimeState);

float emit_brush_stamp(const BrushSettings& settings,
                       BrushStrokeState& state,
                       std::vector<std::uint32_t>& packedOut,
                       glm::vec2 position,
                       float pressure,
                       float speed,
                       float tiltMag,
                       float distanceFromStart,
                       float strokeAngle,
                       const StrokePoint* sourcePoint);

void sample_stroke_segment_catmull_rom(const BrushSettings& settings,
                                       BrushStrokeState& state,
                                       const StrokePoint& p0,
                                       const StrokePoint& p1,
                                       const StrokePoint& p2,
                                       const StrokePoint& p3,
                                       std::vector<std::uint32_t>& packedOut);

void emit_timed_dab_if_due(const BrushSettings& settings,
                           BrushStrokeState& state,
                           double currentTimeSeconds,
                           std::vector<std::uint32_t>& packedOut);

} // namespace AnimationAPP
