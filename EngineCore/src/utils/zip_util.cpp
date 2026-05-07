#include "utils/zip_util.h"
#include "platform/log.h"

namespace AnimationAPP {

bool ZipUtil::SaveZip(const std::string& filepath, const std::vector<FileDesc>& files)
{
    int err = 0;
    zip_t* zip = zip_open(filepath.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &err);
    if (!zip) {
        ENGINE_LOG("ZipUtil::SaveZip - failed to open '%s' (err %d)", filepath.c_str(), err);
        return false;
    }

    for (const FileDesc& file : files) {
        if (file.filepath.empty() || (file.size > 0 && !file.data))
            continue;

        zip_source_t* src = zip_source_buffer(zip, file.data, file.size, 0);
        if (!src) {
            zip_discard(zip);
            return false;
        }

        if (zip_file_add(zip, file.filepath.c_str(), src,
                         ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE) < 0)
        {
            zip_source_free(src);
            zip_discard(zip);
            return false;
        }
    }

    if (zip_close(zip) < 0) {
        zip_discard(zip);
        return false;
    }

    return true;
}

zip_t* ZipUtil::LoadZip(const std::string& filepath)
{
    int err = 0;
    zip_t* zip = zip_open(filepath.c_str(), ZIP_RDONLY, &err);
    if (!zip) {
        ENGINE_LOG("ZipUtil::LoadZip - failed to open '%s' (err %d)", filepath.c_str(), err);
    }
    return zip;
}

void ZipUtil::CloseZip(zip_t* zip)
{
    if (zip) zip_close(zip);
}

std::vector<FileDesc> ZipUtil::ListFiles(zip_t* zip)
{
    std::vector<FileDesc> fileList;
    if (!zip) return fileList;

    zip_stat_t st;
    zip_stat_init(&st);

    zip_int64_t numEntries = zip_get_num_entries(zip, 0);
    for (zip_int64_t i = 0; i < numEntries; ++i) {
        const char* name = zip_get_name(zip, i, 0);
        if (name && zip_stat_index(zip, i, 0, &st) == 0) {
            fileList.push_back({ name, nullptr, st.size });
        }
    }
    return fileList;
}

bool ZipUtil::ReadFile(zip_t* zip, const std::string& filename, std::vector<uint8_t>& outData)
{
    if (!zip) return false;

    zip_stat_t st;
    zip_stat_init(&st);
    if (zip_stat(zip, filename.c_str(), 0, &st) != 0) return false;

    zip_file_t* file = zip_fopen(zip, filename.c_str(), 0);
    if (!file) return false;

    outData.resize(static_cast<size_t>(st.size));
    zip_int64_t readBytes = zip_fread(file, outData.data(), st.size);
    zip_fclose(file);

    return readBytes == static_cast<zip_int64_t>(st.size);
}

} // namespace AnimationAPP
