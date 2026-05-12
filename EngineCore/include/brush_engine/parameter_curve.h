#pragma once

#include <vector>
#include <algorithm>
#include <cmath>
#include <nlohmann/json_fwd.hpp>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

/**
 * @brief A single control point on a parameter curve
 */
struct CurvePoint {
    float x; // Input (0-1): pressure, speed, etc.
    float y; // Output (0-1): multiplier

    CurvePoint(float x_ = 0.0f, float y_ = 0.0f) : x(x_), y(y_) {}

    bool operator<(const CurvePoint& other) const { return x < other.x; }

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.x, self.y);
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
        archive(self.m_points);
    }

    // JSON serialization (implemented in brush.cpp)
    friend void to_json(nlohmann::json& j, const ParameterCurve& c);
    friend void from_json(const nlohmann::json& j, ParameterCurve& c);

private:
    std::vector<CurvePoint> m_points;

    // Spline coefficients (computed lazily)
    mutable std::vector<float> m_slopes;  // Slopes at each point for monotonic cubic
    mutable bool m_splineDirty = true;

    void computeSpline() const;
    void markDirty() { m_splineDirty = true; }

    // Monotonic cubic Hermite interpolation between two points
    static float hermite(float t, float p0, float p1, float m0, float m1);
};

} // namespace AnimationAPP
