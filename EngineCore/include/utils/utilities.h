#pragma once
#include <vector>
#include <cstdint>
#include <string>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_log.h>
#include <filesystem>
#include <glm.hpp>
#include <png.h>

namespace fs = std::filesystem;

namespace AnimationAPP
{
    namespace Utilities
    {
        inline bool LoadFileSDL3(const char* originalPath, std::vector<std::uint8_t>& out)
        {
            std::string finalPath = originalPath;

            // On Desktop, assets are in "assets/" folder relative to CWD
            // On Android, assets are at root of APK assets
#if !defined(PLATFORM_ANDROID) && !defined(PLATFORM_IOS)
            // Check if path already starts with assets/ to avoid double-prefixing
            // Also check if path is absolute (e.g. from getPrefDir)
            if (!fs::path(finalPath).is_absolute() && 
                finalPath.find("assets/") != 0 && 
                finalPath.find("assets\\") != 0) {
                finalPath = "assets/" + finalPath;
            }
#endif
            // On Android, strip "assets/" if present, because SDL opens from root
#if defined(PLATFORM_ANDROID)
            if (finalPath.find("assets/") == 0) {
                finalPath = finalPath.substr(7);
            }
#endif

            SDL_IOStream* io = SDL_IOFromFile(finalPath.c_str(), "rb");
            if (!io) {
                SDL_Log("Failed to load file: %s (Original: %s)", finalPath.c_str(), originalPath);
                return false;
            }

            Sint64 size = SDL_GetIOSize(io);
            if (size <= 0)
            {
                SDL_CloseIO(io);
                return false;
            }

            out.resize(static_cast<size_t>(size));
            bool ok = SDL_ReadIO(io, out.data(), size) == size;

            SDL_CloseIO(io);
            return ok;
        }

        inline bool LoadStringSDL3(const char* path, std::string& out)
        {
            std::vector<std::uint8_t> buffer;
            if (!LoadFileSDL3(path, buffer))
                return false;

            // Construct string from bytes
            out.assign(buffer.begin(), buffer.end());
            return true;
        }

        /*
        * @brief This function returns an absolute path to application's preferences directory + an arbitrary sub-path
        * @brief NOTE: on Android it currently returns a user-visible path(External Storage), NOT the internal path
        * @param subDir the subdirectory inside the pref directory, can be any depth. Created if not exists
        */
        inline std::string getPrefDir(const std::string& subDir = "")
        {
#if ANDROID
            const char* path = SDL_GetAndroidExternalStoragePath();
#else
            char* path = SDL_GetPrefPath("YupInd", "AnimationAPP");
#endif
            if (!path) return "";
            std::string dir = std::string(path) + subDir;

            if (!fs::exists(dir)) fs::create_directories(dir);

			std::replace(dir.begin(), dir.end(), '\\', '/'); // Normalize to forward slashes

            return dir;
        }

        /*
		* @brief This function returns an absolute path to application's temporary cache directory,
		* @brief it is the job of the caller to create files inside this directory and clean them up later.
        */
        inline std::string getTempPath()
        {
#if ANDROID
            const char* path = SDL_GetAndroidCachePath();
            if (!path) return "";
            return std::string(path);
#else
            fs::path temp_dir_path = fs::temp_directory_path();
            std::string dir = temp_dir_path.string();
            std::replace(dir.begin(), dir.end(), '\\', '/'); // Normalize to forward slashes
            return dir;
#endif
		}


        /**
         * @brief Generate a random float in range [0.0, 1.0]
         * @note Uses rand() internally - not cryptographically secure
         */
        inline float randomFloat() {
            return static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
        }

        /**
         * @brief Generate a random float in range [-1.0, 1.0]
         */
        inline float randomFloatSigned() {
            return (randomFloat() - 0.5f) * 2.0f;
        }

        /**
         * @brief Generate a random float in range [min, max]
         */
        inline float randomFloatRange(float min, float max) {
            return min + randomFloat() * (max - min);
        }

        // ============================================================================
        // INSTANCE DATA PACKING HELPERS
        // ============================================================================
        // These functions pack brush instance data into a compact 28-byte format.
        // The shader unpacks these values. This reduces memory bandwidth by 46%.

        // Convert float to uint32_t bits (type punning)
        inline uint32_t floatToUint(float f) {
            uint32_t result;
            std::memcpy(&result, &f, sizeof(float));
            return result;
        }

        // Pack rotation [-PI, PI] to snorm16 (int16 mapped to -32768..32767)
        inline uint16_t packRotation(float radians) {
            constexpr float PI = 3.14159265f;
            // Clamp just in case
            float clamped = std::clamp(radians, -PI, PI);
            // Map [-PI, PI] to [-32767, 32767]
            int32_t packed = static_cast<int32_t>(std::round(clamped / PI * 32767.0f));
            // Convert to uint16_t (preserves bit pattern for negative values)
            return static_cast<uint16_t>(packed & 0xFFFF);
        }

        // Pack two rotations into one uint32_t
        inline uint32_t packRotations(float mainRot, float maskRot) {
            uint32_t high = static_cast<uint32_t>(packRotation(mainRot)) << 16;
            uint32_t low = static_cast<uint32_t>(packRotation(maskRot));
            return high | low;
        }

        // Pack unorm [0, 1] to uint16 (0..65535)
        inline uint16_t packUnorm16(float value) {
            float clamped = std::clamp(value, 0.0f, 1.0f);
            return static_cast<uint16_t>(std::round(clamped * 65535.0f));
        }

        // Pack two unorm values into one uint32_t
        inline uint32_t packUnorms(float high, float low) {
            return (static_cast<uint32_t>(packUnorm16(high)) << 16) |
                static_cast<uint32_t>(packUnorm16(low));
        }

        // Pack fixed-point 4.12 (range 0-16 with 12 fractional bits) to uint16
        inline uint16_t packFixed4_12(float value) {
            // Range: 0 to 15.9998... (4 integer bits, 12 fractional)
            float clamped = std::clamp(value, 0.0f, 15.9998f);
            return static_cast<uint16_t>(std::round(clamped * 4096.0f));
        }

        // Pack two fixed4.12 values into one uint32_t
        inline uint32_t packFixed4_12s(float high, float low) {
            return (static_cast<uint32_t>(packFixed4_12(high)) << 16) |
                static_cast<uint32_t>(packFixed4_12(low));
        }

        // Pack layer indices and flip flags into one uint32_t
        // Layout: [layerIdx:8][maskLayerIdx:8][reserved:14][flipH:1][flipV:1]
        inline uint32_t packFlags(float layerIdx, float maskLayerIdx, float flipH, float flipV) {
            uint32_t layer = static_cast<uint32_t>(std::clamp(layerIdx, 0.0f, 255.0f)) & 0xFF;
            uint32_t maskLayer = static_cast<uint32_t>(std::clamp(maskLayerIdx, 0.0f, 255.0f)) & 0xFF;
            uint32_t fH = (flipH > 0.5f) ? 1u : 0u;
            uint32_t fV = (flipV > 0.5f) ? 1u : 0u;
            return (layer << 24) | (maskLayer << 16) | (fH << 1) | fV;
        }

        // Push a complete packed stamp to the instance buffer (7 uint32_t = 28 bytes)
        inline void pushPackedStamp(
            std::vector<uint32_t>& buffer,
            glm::vec2 position, float size,
            float rotation, float maskRotation,
            float opacity, float flow,
            float aspect, float maskScale,
            float layerIndex, float maskLayerIndex,
            float flipH, float flipV)
        {
            // [0-1] Position (as 2 floats reinterpreted as uint32_t)
            buffer.push_back(floatToUint(position.x));
            buffer.push_back(floatToUint(position.y));
            // [2] Size
            buffer.push_back(floatToUint(size));
            // [3] Rotations packed
            buffer.push_back(packRotations(rotation, maskRotation));
            // [4] Opacity + Flow packed
            buffer.push_back(packUnorms(opacity, flow));
            // [5] Aspect + MaskScale packed (fixed 4.12)
            buffer.push_back(packFixed4_12s(aspect, maskScale));
            // [6] Flags packed
            buffer.push_back(packFlags(layerIndex, maskLayerIndex, flipH, flipV));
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

        // Optimized callback using vector::insert to avoid zero-initialization overhead
        static void PngWriteCallback(png_structp png, png_bytep data, png_size_t length) {
            auto* writer = static_cast<PngMemoryWriter*>(png_get_io_ptr(png));
            writer->buffer->insert(writer->buffer->end(), data, data + length);
        }

        static void PngFlushCallback(png_structp) {}

        inline bool WritePNG(
            const char* filename,
            const uint8_t* pixels,
            int width,
            int height,
            int channels,
            bool flipVertical = false
        ) {
            int colorType = ChannelsToColorType(channels);
            if (colorType < 0) return false;

            FILE* fp = fopen(filename, "wb");
            if (!fp) return false;

            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png) {
                fclose(fp);
                return false;
            }

            png_infop info = png_create_info_struct(png);
            if (!info) {
                png_destroy_write_struct(&png, nullptr);
                fclose(fp);
                return false;
            }

            if (setjmp(png_jmpbuf(png))) {
                png_destroy_write_struct(&png, &info);
                fclose(fp);
                return false;
            }

            png_init_io(png, fp);

            // --- MAX COMPRESSION SETTINGS ---
            // 1. Set compression level to 9 (Best)
            png_set_compression_level(png, 9);
            // 2. Allow the encoder to try all row filters (None, Sub, Up, Avg, Paeth)
            //    and choose the best one for each row (Adaptive filtering).
            png_set_filter(png, 0, PNG_ALL_FILTERS);
            // 3. Maximize memory usage for zlib (window bits and mem level)
            png_set_compression_mem_level(png, 9);
            png_set_compression_window_bits(png, 15);
            // --------------------------------

            png_set_IHDR(
                png, info, width, height, 8, colorType,
                PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE
            );

            png_write_info(png, info);

            const size_t stride = width * channels;
            std::vector<png_bytep> rows(height);

            for (int y = 0; y < height; ++y) {
                int srcY = flipVertical ? (height - 1 - y) : y;
                // Explicit const_cast to satisfy libpng API without warnings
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
            int width,
            int height,
            int channels,
            bool flipVertical = false
        ) {
            int colorType = ChannelsToColorType(channels);
            if (colorType < 0) return false;

            output.clear();

            png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
            if (!png) return false;

            png_infop info = png_create_info_struct(png);
            if (!info) {
                png_destroy_write_struct(&png, nullptr);
                return false;
            }

            if (setjmp(png_jmpbuf(png))) {
                png_destroy_write_struct(&png, &info);
                return false;
            }

            PngMemoryWriter writer{ &output };
            png_set_write_fn(png, &writer, PngWriteCallback, PngFlushCallback);

            // --- MAX COMPRESSION SETTINGS ---
            png_set_compression_level(png, 9);
            png_set_filter(png, 0, PNG_ALL_FILTERS);
            png_set_compression_mem_level(png, 9);
            png_set_compression_window_bits(png, 15);
            // --------------------------------

            png_set_IHDR(
                png, info, width, height, 8, colorType,
                PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE
            );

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
