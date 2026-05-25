#include "brush_engine/parameter_curve.h"
#include <cmath>
#include <algorithm>

namespace AnimationAPP {

ParameterCurve::ParameterCurve() = default;

CurveInterpolation normalizeCurveInterpolation(std::uint32_t value) {
    switch (static_cast<CurveInterpolation>(value)) {
    case CurveInterpolation::Off:
    case CurveInterpolation::Linear:
    case CurveInterpolation::Smooth:
    case CurveInterpolation::EaseIn:
    case CurveInterpolation::EaseOut:
    case CurveInterpolation::EaseInOut:
        return static_cast<CurveInterpolation>(value);
    }
    return CurveInterpolation::Smooth;
}

ParameterCurve ParameterCurve::linear() {
    ParameterCurve curve;
    curve.setInterpolation(CurveInterpolation::Linear);
    curve.addPoint(0.0f, 0.0f);
    curve.addPoint(1.0f, 1.0f);
    return curve;
}

ParameterCurve ParameterCurve::constant(float value) {
    ParameterCurve curve;
    curve.setInterpolation(CurveInterpolation::Linear);
    curve.addPoint(0.0f, value);
    curve.addPoint(1.0f, value);
    return curve;
}

ParameterCurve ParameterCurve::power(float exponent) {
    ParameterCurve curve;
    curve.setInterpolation(CurveInterpolation::Smooth);
    // Approximate power curve with 5 sample points
    for (int i = 0; i <= 4; ++i) {
        float x = static_cast<float>(i) / 4.0f;
        float y = std::pow(x, exponent);
        curve.addPoint(x, y);
    }
    return curve;
}

void ParameterCurve::addPoint(float x, float y) {
    m_points.emplace_back(
        std::clamp(x, 0.0f, 1.0f),
        std::clamp(y, 0.0f, 1.0f),
        m_interpolation);
    std::sort(m_points.begin(), m_points.end());
    markDirty();
}

void ParameterCurve::clear() {
    m_points.clear();
    m_slopes.clear();
    m_splineDirty = true;
}

void ParameterCurve::setPoints(const std::vector<CurvePoint>& points) {
    m_points = points;
    for (auto& pt : m_points) {
        pt.x = std::clamp(pt.x, 0.0f, 1.0f);
        pt.y = std::clamp(pt.y, 0.0f, 1.0f);
        pt.interpolation = normalizeCurveInterpolation(
            static_cast<std::uint32_t>(pt.interpolation));
    }
    std::sort(m_points.begin(), m_points.end());
    markDirty();
}

void ParameterCurve::setInterpolation(CurveInterpolation interpolation) {
    m_interpolation = normalizeInterpolation(
        static_cast<std::uint32_t>(interpolation));
    for (auto& pt : m_points) {
        pt.interpolation = m_interpolation;
    }
    markDirty();
}

bool ParameterCurve::isLinear() const {
    if (m_points.size() != 2) return false;
    return std::abs(m_points[0].x - 0.0f) < 0.001f &&
           std::abs(m_points[0].y - 0.0f) < 0.001f &&
           std::abs(m_points[1].x - 1.0f) < 0.001f &&
           std::abs(m_points[1].y - 1.0f) < 0.001f;
}

void ParameterCurve::computeSpline() const {
    if (!m_splineDirty) return;

    size_t n = m_points.size();
    m_slopes.resize(n);

    if (n == 0) {
        m_splineDirty = false;
        return;
    }

    if (n == 1) {
        m_slopes[0] = 0.0f;
        m_splineDirty = false;
        return;
    }

    // Compute secant slopes (deltas)
    std::vector<float> deltas(n - 1);
    std::vector<float> h(n - 1); // x-distances

    for (size_t i = 0; i < n - 1; ++i) {
        h[i] = m_points[i + 1].x - m_points[i].x;
        if (h[i] > 0.0001f) {
            deltas[i] = (m_points[i + 1].y - m_points[i].y) / h[i];
        } else {
            deltas[i] = 0.0f;
        }
    }

    // Fritsch-Carlson monotonic spline algorithm
    // Step 1: Initialize slopes to average of neighboring secants
    m_slopes[0] = deltas[0];
    for (size_t i = 1; i < n - 1; ++i) {
        if (deltas[i - 1] * deltas[i] <= 0.0f) {
            // Sign change or zero - set slope to 0 for monotonicity
            m_slopes[i] = 0.0f;
        } else {
            // Harmonic mean of deltas weighted by segment lengths
            m_slopes[i] = (h[i - 1] + h[i]) /
                          (h[i - 1] / deltas[i - 1] + h[i] / deltas[i]);
        }
    }
    m_slopes[n - 1] = deltas[n - 2];

    // Step 2: Modify slopes to ensure monotonicity
    for (size_t i = 0; i < n - 1; ++i) {
        if (std::abs(deltas[i]) < 0.00001f) {
            m_slopes[i] = 0.0f;
            m_slopes[i + 1] = 0.0f;
        } else {
            float alpha = m_slopes[i] / deltas[i];
            float beta = m_slopes[i + 1] / deltas[i];
            float r2 = alpha * alpha + beta * beta;

            // Limit slopes to maintain monotonicity (circle constraint)
            if (r2 > 9.0f) {
                float tau = 3.0f / std::sqrt(r2);
                m_slopes[i] = tau * alpha * deltas[i];
                m_slopes[i + 1] = tau * beta * deltas[i];
            }
        }
    }

    m_splineDirty = false;
}

float ParameterCurve::hermite(float t, float p0, float p1, float m0, float m1) {
    float t2 = t * t;
    float t3 = t2 * t;

    // Hermite basis functions
    float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
    float h10 = t3 - 2.0f * t2 + t;
    float h01 = -2.0f * t3 + 3.0f * t2;
    float h11 = t3 - t2;

    return h00 * p0 + h10 * m0 + h01 * p1 + h11 * m1;
}

CurveInterpolation ParameterCurve::normalizeInterpolation(std::uint32_t value) {
    return normalizeCurveInterpolation(value);
}

float ParameterCurve::applyInterpolation(CurveInterpolation interpolation, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (interpolation) {
        case CurveInterpolation::Off:
        case CurveInterpolation::Linear:
            return t;
        case CurveInterpolation::Smooth:
        case CurveInterpolation::EaseInOut:
            return t * t * (3.0f - 2.0f * t);
        case CurveInterpolation::EaseIn:
            return t * t;
        case CurveInterpolation::EaseOut: {
            const float inverse = 1.0f - t;
            return 1.0f - inverse * inverse;
        }
    }
    return t;
}

float ParameterCurve::evaluate(float input) const {
    input = std::clamp(input, 0.0f, 1.0f);

    if (m_points.empty()) {
        return input; // Default to linear if no points
    }

    if (m_points.size() == 1) {
        return m_points[0].y;
    }

    bool linearIdentityShape = true;
    for (size_t segment = 0; segment + 1 < m_points.size(); ++segment) {
        const auto mode = m_points[segment].interpolation;
        if (mode != CurveInterpolation::Linear && mode != CurveInterpolation::Smooth) {
            linearIdentityShape = false;
            break;
        }
    }

    // Fast path for mode/point combinations that are exactly y=x.
    if (linearIdentityShape && isLinear()) {
        return input;
    }

    // Find the segment containing input
    size_t i = 0;
    for (i = 0; i < m_points.size() - 1; ++i) {
        if (input <= m_points[i + 1].x) break;
    }

    // Clamp to last segment if beyond
    if (i >= m_points.size() - 1) {
        i = m_points.size() - 2;
    }

    const auto& p0 = m_points[i];
    const auto& p1 = m_points[i + 1];

    float dx = p1.x - p0.x;
    if (dx < 0.00001f) {
        return p0.y; // Degenerate segment
    }

    float t = (input - p0.x) / dx;

    const CurveInterpolation segmentInterpolation = p0.interpolation;

    if (segmentInterpolation == CurveInterpolation::Off) {
        return t >= 1.0f ? p1.y : p0.y;
    }

    if (segmentInterpolation == CurveInterpolation::Smooth) {
        computeSpline();
        // Cubic Hermite interpolation with scaled slopes
        return hermite(t, p0.y, p1.y, m_slopes[i] * dx, m_slopes[i + 1] * dx);
    }

    const float shaped = applyInterpolation(segmentInterpolation, t);
    return p0.y + (p1.y - p0.y) * shaped;
}

} // namespace AnimationAPP
