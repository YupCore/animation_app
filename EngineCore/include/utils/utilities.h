#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <cstdint>
#include <string>
#include <fstream>
#include <filesystem>
#include <glm.hpp>
#include <png.h>

namespace fs = std::filesystem;

namespace AnimationAPP
{
    namespace Utilities
    {
        // ====================================================================
        // Path injection (set once at engine init from Dart/platform layer)
        // ====================================================================

        inline std::string& getAssetsBasePath() {
            static std::string s_path = "assets/";
            return s_path;
        }

        inline std::string& getDocsBasePath() {
            static std::string s_path = "";
            return s_path;
        }

        inline void setBasePaths(const std::string& assets, const std::string& docs) {
            getAssetsBasePath() = assets;
            getDocsBasePath()   = docs;
        }

        // ====================================================================
        // File I/O (std::ifstream - no SDL dependency)
        // ====================================================================

        inline bool LoadFile(const char* originalPath, std::vector<std::uint8_t>& out)
        {
            std::string finalPath = originalPath;

            if (!fs::path(finalPath).is_absolute())
            {
                // Replace leading "assets/" or "assets\" with the configured base path
                // so callers can use either the legacy relative form or a bare relative name.
                if (finalPath.size() >= 7 && finalPath.substr(0, 7) == "assets/")
                    finalPath = getAssetsBasePath() + finalPath.substr(7);
                else if (finalPath.size() >= 7 && finalPath.substr(0, 7) == "assets\\")
                    finalPath = getAssetsBasePath() + finalPath.substr(7);
                else
                    finalPath = getAssetsBasePath() + finalPath;
            }

            std::ifstream f(finalPath, std::ios::binary | std::ios::ate);
            if (!f.is_open()) return false;

            std::streamsize size = f.tellg();
            if (size <= 0) return false;
            f.seekg(0, std::ios::beg);

            out.resize(static_cast<size_t>(size));
            return static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), size));
        }

        inline bool LoadString(const char* path, std::string& out)
        {
            std::vector<std::uint8_t> buffer;
            if (!LoadFile(path, buffer)) return false;
            out.assign(buffer.begin(), buffer.end());
            return true;
        }

        // ====================================================================
        // Preferences / documents directory
        // ====================================================================

        inline std::string getPrefDir(const std::string& subDir = "")
        {
            const std::string& base = getDocsBasePath();
            if (base.empty()) return "";

            std::string relative = subDir;
            while (!relative.empty() && (relative.front() == '/' || relative.front() == '\\')) {
                relative.erase(relative.begin());
            }

            fs::path dir = fs::path(base) / "AnimationAPP";
            if (!relative.empty()) {
                dir /= fs::path(relative);
            }
            if (!fs::exists(dir)) fs::create_directories(dir);

            std::string normalized = dir.string();
            std::replace(normalized.begin(), normalized.end(), '\\', '/');
            const bool wantsTrailingSlash =
                !subDir.empty() && (subDir.back() == '/' || subDir.back() == '\\');
            if (wantsTrailingSlash && !normalized.empty() && normalized.back() != '/') {
                normalized += '/';
            }
            return normalized;
        }

        inline std::string getTempPath()
        {
            fs::path tmp = fs::temp_directory_path();
            std::string dir = tmp.string();
            std::replace(dir.begin(), dir.end(), '\\', '/');
            return dir;
        }

        // ====================================================================
        // Math helpers
        // ====================================================================

        inline float randomFloat() {
            return static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
        }

        inline float randomFloatSigned() {
            return (randomFloat() - 0.5f) * 2.0f;
        }

        inline float randomFloatRange(float min, float max) {
            return min + randomFloat() * (max - min);
        }

        // ====================================================================
        // Instance data packing helpers
        // ====================================================================

        inline uint32_t floatToUint(float f) {
            uint32_t result;
            std::memcpy(&result, &f, sizeof(float));
            return result;
        }

        inline uint16_t packRotation(float radians) {
            constexpr float PI = 3.14159265f;
            constexpr float TWO_PI = 6.28318530f;
            float wrapped = std::remainder(radians, TWO_PI);
            wrapped = std::clamp(wrapped, -PI, PI);
            int32_t packed = static_cast<int32_t>(std::round(wrapped / PI * 32767.0f));
            return static_cast<uint16_t>(packed & 0xFFFF);
        }

        inline uint32_t packRotations(float mainRot, float maskRot) {
            uint32_t high = static_cast<uint32_t>(packRotation(mainRot)) << 16;
            uint32_t low  = static_cast<uint32_t>(packRotation(maskRot));
            return high | low;
        }

        inline uint16_t packUnorm16(float value) {
            float clamped = std::clamp(value, 0.0f, 1.0f);
            return static_cast<uint16_t>(std::round(clamped * 65535.0f));
        }

        inline uint32_t packUnorms(float high, float low) {
            return (static_cast<uint32_t>(packUnorm16(high)) << 16) |
                    static_cast<uint32_t>(packUnorm16(low));
        }

        inline uint32_t packRgba8(float r, float g, float b, float a) {
            uint32_t rr = static_cast<uint32_t>(
                std::round(std::clamp(r, 0.0f, 1.0f) * 255.0f)) & 0xFFu;
            uint32_t gg = static_cast<uint32_t>(
                std::round(std::clamp(g, 0.0f, 1.0f) * 255.0f)) & 0xFFu;
            uint32_t bb = static_cast<uint32_t>(
                std::round(std::clamp(b, 0.0f, 1.0f) * 255.0f)) & 0xFFu;
            uint32_t aa = static_cast<uint32_t>(
                std::round(std::clamp(a, 0.0f, 1.0f) * 255.0f)) & 0xFFu;
            return (rr << 24) | (gg << 16) | (bb << 8) | aa;
        }

        inline uint32_t packSnorm2x16(float x, float y) {
            auto packSnorm16 = [](float value) -> uint16_t {
                const float clamped = std::clamp(value, -1.0f, 1.0f);
                const int32_t packed =
                    static_cast<int32_t>(std::round(clamped * 32767.0f));
                return static_cast<uint16_t>(packed & 0xFFFF);
            };
            const uint32_t high = static_cast<uint32_t>(packSnorm16(x)) << 16;
            const uint32_t low = static_cast<uint32_t>(packSnorm16(y));
            return high | low;
        }

        inline uint16_t packFixed4_12(float value) {
            float clamped = std::clamp(value, 0.0f, 15.9998f);
            return static_cast<uint16_t>(std::round(clamped * 4096.0f));
        }

        inline uint32_t packFixed4_12s(float high, float low) {
            return (static_cast<uint32_t>(packFixed4_12(high)) << 16) |
                    static_cast<uint32_t>(packFixed4_12(low));
        }

        inline uint32_t packFlags(
            float layerIdx,
            float maskLayerIdx,
            float flipH,
            float flipV,
            std::uint16_t seed14 = 0u) {
            uint32_t layer     = static_cast<uint32_t>(std::clamp(layerIdx,     0.0f, 255.0f)) & 0xFF;
            uint32_t maskLayer = static_cast<uint32_t>(std::clamp(maskLayerIdx, 0.0f, 255.0f)) & 0xFF;
            uint32_t seed = static_cast<uint32_t>(seed14 & 0x3FFFu);
            uint32_t fH = (flipH > 0.5f) ? 1u : 0u;
            uint32_t fV = (flipV > 0.5f) ? 1u : 0u;
            return (layer << 24) | (maskLayer << 16) | (seed << 2) | (fH << 1) | fV;
        }

        inline void pushPackedStamp(
            std::vector<uint32_t>& buffer,
            glm::vec2 position, float size,
            float rotation, float maskRotation,
            float opacity, float flow,
            float aspect, float maskScale,
            float layerIndex, float maskLayerIndex,
            float flipH, float flipV,
            const glm::vec4& paintColor,
            float mixAmount, float darkenAmount,
            float smudgePickup, float smudgeLength,
            float smudgeRadius, float smudgeColorBlend,
            const glm::vec2& strokeDirection,
            const glm::vec2& previousDabOffset = glm::vec2(0.0f),
            float smudgeTransparency = 0.0f,
            float smudgeBucket = 0.0f,
            std::uint16_t seed14 = 0u)
        {
            const float safeSize = std::max(1.0f, std::abs(size));
            const glm::vec2 normalizedPreviousOffset = previousDabOffset / safeSize;
            buffer.push_back(floatToUint(position.x));
            buffer.push_back(floatToUint(position.y));
            buffer.push_back(floatToUint(size));
            buffer.push_back(packRotations(rotation, maskRotation));
            buffer.push_back(packUnorms(opacity, flow));
            buffer.push_back(packFixed4_12s(aspect, maskScale));
            buffer.push_back(packFlags(layerIndex, maskLayerIndex, flipH, flipV, seed14));
            buffer.push_back(packRgba8(paintColor.r, paintColor.g, paintColor.b, paintColor.a));
            buffer.push_back(packUnorms(mixAmount, darkenAmount));
            buffer.push_back(packUnorms(smudgePickup, smudgeLength));
            buffer.push_back(packUnorms(smudgeRadius, smudgeColorBlend));
            buffer.push_back(packSnorm2x16(strokeDirection.x, strokeDirection.y));
            buffer.push_back(packSnorm2x16(normalizedPreviousOffset.x, normalizedPreviousOffset.y));
            buffer.push_back(packUnorms((smudgeTransparency + 1.0f) * 0.5f, smudgeBucket / 255.0f));
        }

        inline void pushPackedCoverageStamp(
            std::vector<uint32_t>& buffer,
            glm::vec2 position, float size,
            float rotation, float maskRotation,
            float opacity, float flow,
            float aspect, float maskScale,
            float layerIndex, float maskLayerIndex,
            float flipH, float flipV,
            std::uint16_t seed14 = 0u)
        {
            buffer.push_back(floatToUint(position.x));
            buffer.push_back(floatToUint(position.y));
            buffer.push_back(floatToUint(size));
            buffer.push_back(packRotations(rotation, maskRotation));
            buffer.push_back(packUnorms(opacity, flow));
            buffer.push_back(packFixed4_12s(aspect, maskScale));
            buffer.push_back(packFlags(layerIndex, maskLayerIndex, flipH, flipV, seed14));
        }

        inline void pushPackedSoftSegment(
            std::vector<uint32_t>& buffer,
            glm::vec2 start, glm::vec2 end,
            float startSize, float endSize,
            float startOpacity, float startFlow,
            float endOpacity, float endFlow)
        {
            buffer.push_back(floatToUint(start.x));
            buffer.push_back(floatToUint(start.y));
            buffer.push_back(floatToUint(end.x));
            buffer.push_back(floatToUint(end.y));
            buffer.push_back(floatToUint(startSize));
            buffer.push_back(floatToUint(endSize));
            buffer.push_back(packUnorms(startOpacity, startFlow));
            buffer.push_back(packUnorms(endOpacity, endFlow));
        }

        inline int ChannelsToColorType(int channels) {
            switch (channels) {
            case 1: return PNG_COLOR_TYPE_GRAY;
            case 2: return PNG_COLOR_TYPE_GRAY_ALPHA;
            case 3: return PNG_COLOR_TYPE_RGB;
            case 4: return PNG_COLOR_TYPE_RGBA;
            default: return -1;
            }
        }

        struct PngMemoryWriter {
            std::vector<uint8_t>* buffer;
        };

        static void PngWriteCallback(png_structp png, png_bytep data, png_size_t length) {
            auto* writer = static_cast<PngMemoryWriter*>(png_get_io_ptr(png));
            writer->buffer->insert(writer->buffer->end(), data, data + length);
        }

        static void PngFlushCallback(png_structp) {}

        inline bool WritePNG(
            const char* filename,
            const uint8_t* pixels,
            int width, int height, int channels,
            bool flipVertical = false)
        {
            int colorType = ChannelsToColorType(channels);
            if (colorType < 0) return false;

            FILE* fp = fopen(filename, "wb");
            if (!fp) return false;

            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png) { fclose(fp); return false; }

            png_infop info = png_create_info_struct(png);
            if (!info) { png_destroy_write_struct(&png, nullptr); fclose(fp); return false; }

            if (setjmp(png_jmpbuf(png))) {
                png_destroy_write_struct(&png, &info);
                fclose(fp);
                return false;
            }

            png_init_io(png, fp);
            png_set_compression_level(png, 9);
            png_set_filter(png, 0, PNG_ALL_FILTERS);
            png_set_compression_mem_level(png, 9);
            png_set_compression_window_bits(png, 15);

            png_set_IHDR(png, info, width, height, 8, colorType,
                PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
            png_write_info(png, info);

            const size_t stride = width * channels;
            std::vector<png_bytep> rows(height);
            for (int y = 0; y < height; ++y) {
                int srcY = flipVertical ? (height - 1 - y) : y;
                rows[y] = const_cast<png_bytep>(&pixels[srcY * stride]);
            }

            png_write_image(png, rows.data());
            png_write_end(png, nullptr);
            png_destroy_write_struct(&png, &info);
            fclose(fp);
            return true;
        }

        inline bool WritePNG(
            std::vector<uint8_t>& output,
            const uint8_t* pixels,
            int width, int height, int channels,
            bool flipVertical = false)
        {
            int colorType = ChannelsToColorType(channels);
            if (colorType < 0) return false;

            output.clear();

            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png) return false;

            png_infop info = png_create_info_struct(png);
            if (!info) { png_destroy_write_struct(&png, nullptr); return false; }

            if (setjmp(png_jmpbuf(png))) {
                png_destroy_write_struct(&png, &info);
                return false;
            }

            PngMemoryWriter writer{ &output };
            png_set_write_fn(png, &writer, PngWriteCallback, PngFlushCallback);

            png_set_compression_level(png, 9);
            png_set_filter(png, 0, PNG_ALL_FILTERS);
            png_set_compression_mem_level(png, 9);
            png_set_compression_window_bits(png, 15);

            png_set_IHDR(png, info, width, height, 8, colorType,
                PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
            png_write_info(png, info);

            const size_t stride = width * channels;
            std::vector<png_bytep> rows(height);
            for (int y = 0; y < height; ++y) {
                int srcY = flipVertical ? (height - 1 - y) : y;
                rows[y] = const_cast<png_bytep>(&pixels[srcY * stride]);
            }

            png_write_image(png, rows.data());
            png_write_end(png, nullptr);
            png_destroy_write_struct(&png, &info);
            return true;
        }
    }
}
