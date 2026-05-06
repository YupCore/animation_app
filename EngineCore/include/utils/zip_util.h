#pragma once
#include <SDL3/SDL_iostream.h>
#include <zip.h>
#include <vector>
#include <string>

namespace AnimationAPP {

    struct FileDesc
    {
		std::string filepath;
        const void* data;
		const uint64_t size;
    };

    class ZipUtil
    {
        struct SDLZipSource {
            SDL_IOStream* io;
        };

        static zip_int64_t sdl_zip_source_cb(
            void* userdata,
            void* data,
            zip_uint64_t len,
            zip_source_cmd_t cmd);

    public:
		static bool SaveZip(const std::string& filepath, const std::vector<FileDesc>& files);
		static bool SaveZipToSDL_IO(SDL_IOStream* io, const std::vector<FileDesc>& files);

        static zip_t* LoadZipFromSDL_IO(SDL_IOStream* io);
        static void CloseZip(zip_t* zip);

        static std::vector<FileDesc> ListFiles(zip_t* zip);
        static bool ReadFile(zip_t* zip, const std::string& filename, std::vector<uint8_t>& outData);
    };
}