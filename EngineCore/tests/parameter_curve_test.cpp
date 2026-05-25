#include "brush_engine/parameter_curve.h"

#include <gtest/gtest.h>

#include <vector>

using AnimationAPP::CurvePoint;
using AnimationAPP::CurveInterpolation;
using AnimationAPP::ParameterCurve;

TEST(ParameterCurveTest, EmptyCurveEvaluatesLinearly) {
    const ParameterCurve curve;

    EXPECT_FLOAT_EQ(curve.evaluate(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.25f), 0.25f);
    EXPECT_FLOAT_EQ(curve.evaluate(1.0f), 1.0f);
}

TEST(ParameterCurveTest, LinearFactoryPreservesInputAndClamps) {
    const ParameterCurve curve = ParameterCurve::linear();

    EXPECT_TRUE(curve.isLinear());
    EXPECT_FLOAT_EQ(curve.evaluate(-1.0f), 0.0f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.5f);
    EXPECT_FLOAT_EQ(curve.evaluate(2.0f), 1.0f);
}

TEST(ParameterCurveTest, ConstantFactoryReturnsConstantAcrossDomain) {
    const ParameterCurve curve = ParameterCurve::constant(0.35f);

    EXPECT_FLOAT_EQ(curve.evaluate(0.0f), 0.35f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.35f);
    EXPECT_FLOAT_EQ(curve.evaluate(1.0f), 0.35f);
}

TEST(ParameterCurveTest, PointsAreClampedAndSorted) {
    ParameterCurve curve;
    curve.setPoints({
        CurvePoint(1.4f, -0.5f),
        CurvePoint(0.25f, 0.75f),
        CurvePoint(-0.2f, 1.5f),
    });

    const std::vector<CurvePoint>& points = curve.getPoints();
    ASSERT_EQ(points.size(), 3u);

    EXPECT_FLOAT_EQ(points[0].x, 0.0f);
    EXPECT_FLOAT_EQ(points[0].y, 1.0f);
    EXPECT_FLOAT_EQ(points[1].x, 0.25f);
    EXPECT_FLOAT_EQ(points[1].y, 0.75f);
    EXPECT_FLOAT_EQ(points[2].x, 1.0f);
    EXPECT_FLOAT_EQ(points[2].y, 0.0f);
}

TEST(ParameterCurveTest, MonotonicCurveDoesNotOvershootControlRange) {
    ParameterCurve curve;
    curve.setPoints({
        CurvePoint(0.0f, 0.0f),
        CurvePoint(0.35f, 0.55f),
        CurvePoint(0.7f, 0.85f),
        CurvePoint(1.0f, 1.0f),
    });

    float previous = curve.evaluate(0.0f);
    EXPECT_GE(previous, 0.0f);
    EXPECT_LE(previous, 1.0f);

    for (int i = 1; i <= 20; ++i) {
        const float x = static_cast<float>(i) / 20.0f;
        const float value = curve.evaluate(x);
        EXPECT_GE(value, previous);
        EXPECT_GE(value, 0.0f);
        EXPECT_LE(value, 1.0f);
        previous = value;
    }
}

TEST(ParameterCurveTest, InterpolationModesShapeSegmentEvaluation) {
    ParameterCurve curve;
    curve.setPoints({
        CurvePoint(0.0f, 0.0f),
        CurvePoint(1.0f, 1.0f),
    });

    curve.setInterpolation(CurveInterpolation::Off);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.0f);
    EXPECT_FLOAT_EQ(curve.evaluate(1.0f), 1.0f);

    curve.setInterpolation(CurveInterpolation::Linear);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.5f);

    curve.setInterpolation(CurveInterpolation::EaseIn);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.25f);

    curve.setInterpolation(CurveInterpolation::EaseOut);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.75f);

    curve.setInterpolation(CurveInterpolation::EaseInOut);
    EXPECT_FLOAT_EQ(curve.evaluate(0.25f), 0.15625f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.5f), 0.5f);
}

TEST(ParameterCurveTest, PointInterpolationShapesOutgoingSegments) {
    ParameterCurve curve;
    curve.setPoints({
        CurvePoint(0.0f, 0.0f, CurveInterpolation::EaseIn),
        CurvePoint(0.5f, 1.0f, CurveInterpolation::EaseOut),
        CurvePoint(1.0f, 0.0f, CurveInterpolation::Linear),
    });

    EXPECT_FLOAT_EQ(curve.evaluate(0.25f), 0.25f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.75f), 0.25f);

    curve.setInterpolation(CurveInterpolation::Linear);
    EXPECT_FLOAT_EQ(curve.evaluate(0.25f), 0.5f);
    EXPECT_FLOAT_EQ(curve.evaluate(0.75f), 0.5f);
}
