#pragma once

#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

/**
 * @brief Segment interpolation modes for parameter curves.
 */
enum class CurveInterpolation : std::uint32_t {
    Off = 0,
    Linear = 1,
    Smooth = 2,
    EaseIn = 3,
    EaseOut = 4,
    EaseInOut = 5,
};

CurveInterpolation normalizeCurveInterpolation(std::uint32_t value);

/**
 * @brief A single control point on a parameter curve.
 *
 * interpolation controls the outgoing segment from this point to the next
 * point.
 */
struct CurvePoint {
    float x;                          // Input (0-1): pressure, speed, etc.
    float y;                          // Output (0-1): multiplier
    CurveInterpolation interpolation; // Outgoing segment mode

    CurvePoint(float x_ = 0.0f, float y_ = 0.0f,
               CurveInterpolation interpolation_ = CurveInterpolation::Smooth)
        : x(x_), y(y_), interpolation(interpolation_) {}

    bool operator<(const CurvePoint& other) const { return x < other.x; }

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        std::uint32_t interpolation =
            static_cast<std::uint32_t>(self.interpolation);
        archive(self.x, self.y, interpolation);
        if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
            self.interpolation = normalizeCurveInterpolation(interpolation);
        }
    }
};

/**
 * @brief Custom curve for mapping input values (pressure, speed, etc.) to output multipliers
 *
 * Uses monotonic cubic spline interpolation for smooth results without overshoot.
 * Points are automatically sorted by x-coordinate.
 */
class ParameterCurve {
public:
    friend zpp::serializer::access;

    ParameterCurve();

    // Factory methods for common curve shapes
    static ParameterCurve linear();              // y = x
    static ParameterCurve constant(float value); // y = value (horizontal line)
    static ParameterCurve power(float exponent); // Approximates y = x^exp with 5 points

    /**
     * @brief Add a control point to the curve
     * Points are automatically sorted by x-coordinate
     */
    void addPoint(float x, float y);

    /**
     * @brief Remove all control points
     */
    void clear();

    /**
     * @brief Replace all points
     */
    void setPoints(const std::vector<CurvePoint>& points);

    /**
     * @brief Evaluate the curve at a given input value
     * @param input Input value (clamped to 0-1)
     * @return Interpolated output value
     */
    [[nodiscard]] float evaluate(float input) const;

    /**
     * @brief Get all control points
     */
    const std::vector<CurvePoint>& getPoints() const { return m_points; }

    CurveInterpolation getInterpolation() const { return m_interpolation; }
    void setInterpolation(CurveInterpolation interpolation);

    /**
     * @brief Check if curve has any points
     */
    bool isEmpty() const { return m_points.empty(); }

    /**
     * @brief Check if curve is linear (y=x)
     */
    bool isLinear() const;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        std::uint32_t interpolation =
            static_cast<std::uint32_t>(self.m_interpolation);
        archive(interpolation);
        if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
            self.m_interpolation = normalizeInterpolation(interpolation);
        }
        archive(self.m_points);
    }

private:
    CurveInterpolation m_interpolation = CurveInterpolation::Smooth;
    std::vector<CurvePoint> m_points;

    // Spline coefficients (computed lazily)
    mutable std::vector<float> m_slopes;  // Slopes at each point for monotonic cubic
    mutable bool m_splineDirty = true;

    void computeSpline() const;
    void markDirty() { m_splineDirty = true; }

    // Monotonic cubic Hermite interpolation between two points
    static float hermite(float t, float p0, float p1, float m0, float m1);
    static CurveInterpolation normalizeInterpolation(std::uint32_t value);
    static float applyInterpolation(CurveInterpolation interpolation, float t);
};

} // namespace AnimationAPP
