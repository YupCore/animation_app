#pragma once

#include "engine_api.h"
#include "rendering/passes/present_pass.h"
#include "rendering/viewport_camera_math.h"

#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP {

class ViewportCameraController {
public:
    bool setContext(const EngineViewportCameraContext& context);
    bool panByOutput(double output_dx, double output_dy, int output_width, int output_height);
    bool zoomAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor,
        int output_width,
        int output_height);
    bool reset();
    bool setActualSize();
    bool getSnapshot(EngineViewportCameraSnapshot* out_snapshot) const;

    bool hasState() const { return m_hasState; }
    bool dirty() const { return m_dirty; }
    void clearDirty() { m_dirty = false; }

    bool resolveOutputScale(
        int output_width,
        int output_height,
        double* out_scale_x,
        double* out_scale_y) const;
    PresentOutputRect resolvePresentOutputRect(
        int output_width,
        int output_height) const;
    bool mapOutputPointToComposition(
        float output_x,
        float output_y,
        int output_width,
        int output_height,
        bool require_inside,
        bool clamp_to_bounds,
        float* out_composition_x,
        float* out_composition_y) const;
    bool mapCompositionToOutput(
        double composition_x,
        double composition_y,
        std::uint32_t composition_width,
        std::uint32_t composition_height,
        int output_width,
        int output_height,
        float* out_output_x,
        float* out_output_y) const;
    bool computeCompositionOutputMetrics(
        std::uint32_t composition_width,
        std::uint32_t composition_height,
        int output_width,
        int output_height,
        ViewportDisplayMetrics* out_metrics,
        double* out_output_px_per_composition_x,
        double* out_output_px_per_composition_y) const;
    bool buildCompositionOutputTransform(
        std::uint32_t composition_width,
        std::uint32_t composition_height,
        int output_width,
        int output_height,
        glm::mat3* out_composition_to_output,
        glm::mat3* out_output_to_composition) const;

private:
    bool m_hasState = false;
    ViewportSizeD m_viewportSize = {};
    ViewportSizeD m_compositionSize = {};
    ViewportTransformState m_transform = {};
    double m_devicePixelRatio = 1.0;
    bool m_dirty = false;
};

}  // namespace AnimationAPP
