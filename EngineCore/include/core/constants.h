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
	constexpr const char* ANIMATED_BRUSH_TIP_EXT = ".abtt"; // Animated brush tip texture
	constexpr int BRUSH_VER = 1;  // Reset version for new format
	constexpr int ABTT_VER = 1;   // Animated brush tip texture version

	// Mathematical constants
	constexpr double PI = 3.14159265358979323846f;
	constexpr double TWO_PI = 6.28318530717958647692f;
	constexpr double HALF_PI = 1.57079632679489661923f;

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
	constexpr size_t PACKED_COVERAGE_STAMP_SIZE = 7;   // 7 uint32_t per coverage-only stamp
	constexpr size_t PACKED_SOFT_SEGMENT_SIZE = 8;     // 8 uint32_t per swept soft-mask segment
	constexpr size_t PACKED_STAMP_SIZE = 13;            // 13 uint32_t per color/smudge stamp

} // namespace AnimationAPP
