#pragma once
#include <zip.h>
#include <vector>
#include <string>
#include <cstdint>

namespace AnimationAPP {

struct FileDesc {
    std::string filepath;
    const void* data;
    uint64_t    size;
};

class ZipUtil {
public:
    // Save files into a ZIP archive at the given filesystem path.
    static bool SaveZip(const std::string& filepath, const std::vector<FileDesc>& files);

    // Open a ZIP archive from a filesystem path for reading.
    static zip_t* LoadZip(const std::string& filepath);

    static void CloseZip(zip_t* zip);

    static std::vector<FileDesc> ListFiles(zip_t* zip);
    static bool ReadFile(zip_t* zip, const std::string& filename, std::vector<uint8_t>& outData);
};

} // namespace AnimationAPP
