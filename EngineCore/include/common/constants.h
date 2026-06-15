#pragma once
#include <cstdint>
#include <cstdlib>

/**
 * @file constants.h
 * @brief Global constants and utility functions for the brush engine
 */

namespace AnimationAPP {
	// Brush preset file format
	constexpr const char* BRUSH_FILE_EXT = ".abp";  // New binary format
	constexpr const char* ANIMATED_BRUSH_TIP_EXT = ".gih"; // GIMP image hose brush tip
	constexpr int BRUSH_VER = 1;  // Reset version for new format

	// Mathematical constants
	constexpr double PI = 3.14159265358979323846;
	constexpr double TWO_PI = 6.28318530717958647692;
	constexpr double HALF_PI = 1.57079632679489661923;

	constexpr float PI_F = 3.1415927f;
	constexpr float TWO_PI_F = 6.2831855f;
	constexpr float HALF_PI_F = 1.5707964f;

	// Speed normalization factor for velocity-based brush dynamics
	// Maps typical drawing speeds (0-600+ px/sec) to 0.0-1.0 range
	constexpr float SPEED_NORMALIZE_FACTOR = 600.0f;

	// Smoothing constants
	constexpr float TARGET_SMOOTHING_FPS = 144.0f;
	constexpr float DEFAULT_SMOOTHING_ALPHA = 0.3f;

	// Instance data layout
	constexpr size_t FLOATS_PER_STAMP = 13;
	constexpr size_t TYPICAL_STROKE_STAMPS = 200;
	constexpr size_t DEFAULT_INSTANCE_BUFFER_SIZE = FLOATS_PER_STAMP * TYPICAL_STROKE_STAMPS;

	// Thresholds
	constexpr float EPSILON = 0.001f;
	constexpr float MIN_STAMP_SIZE = 0.5f;
	constexpr float MIN_ASPECT_RATIO = 0.1f;

	// Constants for packed buffer
	constexpr size_t PACKED_COVERAGE_STAMP_SIZE = 11;      // coverage-only stamp
	constexpr size_t PACKED_COLOR_STAMP_SIZE = 12;         // color-only stamp
	constexpr size_t PACKED_BLUR_STAMP_SIZE = 12;          // blur filter stamp
	constexpr size_t PACKED_COLOR_MIX_STAMP_SIZE = 13;     // color + canvas mix stamp
	constexpr size_t PACKED_SOFT_SEGMENT_SIZE = 6;         // swept soft-mask segment
	constexpr size_t PACKED_SMUDGE_STAMP_SIZE = 16;        // smudge filter stamp
	constexpr size_t PACKED_STAMP_SIZE = PACKED_SMUDGE_STAMP_SIZE;

} // namespace AnimationAPP
