#pragma once
#include "common/numeric_utils.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>
#include <cstdint>
#include <string>
#include <fstream>
#include <filesystem>
#include <glm.hpp>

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
        // Preferences / app data directory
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
            return float_bits(f);
        }

        inline uint16_t packRotation(float radians) {
            constexpr float PI = 3.14159265f;
            constexpr float TWO_PI = 6.28318530f;
            float wrapped = std::remainder(radians, TWO_PI);
            wrapped = std::clamp(wrapped, -PI, PI);
            int32_t packed = static_cast<int32_t>(std::round(wrapped / PI * 32767.0f));
            return static_cast<uint16_t>(packed & 0xFFFF);
        }

        inline uint32_t packU16Pair(uint16_t high, uint16_t low) {
            return (static_cast<uint32_t>(high) << 16) |
                   static_cast<uint32_t>(low);
        }

        inline uint32_t packRotations(float mainRot, float maskRot) {
            return packU16Pair(packRotation(mainRot), packRotation(maskRot));
        }

        inline uint16_t packUnorm16(float value) {
            float clamped = std::clamp(value, 0.0f, 1.0f);
            return static_cast<uint16_t>(std::round(clamped * 65535.0f));
        }

        inline uint32_t packUnorms(float high, float low) {
            return packU16Pair(packUnorm16(high), packUnorm16(low));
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
            return packU16Pair(packSnorm16(x), packSnorm16(y));
        }

        inline uint16_t packFixed13_3(float value) {
            const float clamped = std::clamp(value, 0.0f, 8191.875f);
            return static_cast<uint16_t>(std::round(clamped * 8.0f));
        }

        inline uint32_t packFixed13_3s(float high, float low) {
            return packU16Pair(packFixed13_3(high), packFixed13_3(low));
        }

        inline glm::vec2 unpackFixed13_3s(uint32_t packed) {
            const uint32_t high = (packed >> 16u) & 0xFFFFu;
            const uint32_t low = packed & 0xFFFFu;
            return glm::vec2(
                static_cast<float>(high) * 0.125f,
                static_cast<float>(low) * 0.125f);
        }

        inline uint16_t packFixed4_12(float value) {
            float clamped = std::clamp(value, 0.0f, 15.9998f);
            return static_cast<uint16_t>(std::round(clamped * 4096.0f));
        }

        inline uint32_t packFixed4_12s(float high, float low) {
            return packU16Pair(packFixed4_12(high), packFixed4_12(low));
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
    }
}
