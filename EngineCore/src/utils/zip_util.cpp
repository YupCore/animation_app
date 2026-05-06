#include "utils/zip_util.h"
#include <SDL3/SDL_iostream.h>

namespace AnimationAPP {

    zip_int64_t ZipUtil::sdl_zip_source_cb(void* userdata, void* data, zip_uint64_t len, zip_source_cmd_t cmd)
    {
        SDLZipSource* src = static_cast<SDLZipSource*>(userdata);

        switch (cmd) {
        case ZIP_SOURCE_SUPPORTS:
            // Return bitmap of supported commands for read+write source
            // IMPORTANT: ZIP_SOURCE_REMOVE is often required for ZIP_TRUNCATE operations
            return zip_source_make_command_bitmap(
                ZIP_SOURCE_OPEN,
                ZIP_SOURCE_READ,
                ZIP_SOURCE_CLOSE,
                ZIP_SOURCE_STAT,
                ZIP_SOURCE_ERROR,
                ZIP_SOURCE_FREE,
                ZIP_SOURCE_SEEK,
                ZIP_SOURCE_TELL,
                ZIP_SOURCE_BEGIN_WRITE,
                ZIP_SOURCE_WRITE,
                ZIP_SOURCE_SEEK_WRITE,
                ZIP_SOURCE_TELL_WRITE,
                ZIP_SOURCE_COMMIT_WRITE,
                ZIP_SOURCE_ROLLBACK_WRITE,
                ZIP_SOURCE_REMOVE,
                -1);

        case ZIP_SOURCE_OPEN:
            return 0;

        case ZIP_SOURCE_CLOSE:
            return 0;

        case ZIP_SOURCE_READ: {
            // SDL_ReadIO returns 0 on EOF or Error. 
            // Ideally we should distinguish, but 0 is generally treated as EOF by libzip unless len > 0 was expected.
            size_t read = SDL_ReadIO(src->io, data, len);
            return (zip_int64_t)read;
        }

        case ZIP_SOURCE_BEGIN_WRITE:
            // Seek to beginning for writing. 
            // Note: This assumes we are overwriting the stream entirely (ZIP_TRUNCATE).
            if (SDL_SeekIO(src->io, 0, SDL_IO_SEEK_SET) < 0) {
                return -1;
            }
            return 0;

        case ZIP_SOURCE_WRITE: {
            size_t written = SDL_WriteIO(src->io, data, len);
            if (written == 0 && len > 0) {
                return -1;
            }
            return (zip_int64_t)written;
        }

        case ZIP_SOURCE_SEEK: {
            zip_source_args_seek_t* args =
                static_cast<zip_source_args_seek_t*>(data);

            SDL_IOWhence base;
            switch (args->whence) {
            case SEEK_SET: base = SDL_IO_SEEK_SET; break;
            case SEEK_CUR: base = SDL_IO_SEEK_CUR; break;
            case SEEK_END: base = SDL_IO_SEEK_END; break;
            default: return -1;
            }

            return SDL_SeekIO(src->io, args->offset, base) >= 0 ? 0 : -1;
        }

        case ZIP_SOURCE_SEEK_WRITE: {
            zip_source_args_seek_t* args =
                static_cast<zip_source_args_seek_t*>(data);

            SDL_IOWhence base;
            switch (args->whence) {
            case SEEK_SET: base = SDL_IO_SEEK_SET; break;
            case SEEK_CUR: base = SDL_IO_SEEK_CUR; break;
            case SEEK_END: base = SDL_IO_SEEK_END; break;
            default: return -1;
            }

            return SDL_SeekIO(src->io, args->offset, base) >= 0 ? 0 : -1;
        }

        case ZIP_SOURCE_TELL:
        case ZIP_SOURCE_TELL_WRITE:
            return SDL_TellIO(src->io);

        case ZIP_SOURCE_STAT: {
            zip_stat_t* st = static_cast<zip_stat_t*>(data);
            zip_stat_init(st);

            Sint64 size = SDL_GetIOSize(src->io);
            if (size >= 0) {
                st->valid |= ZIP_STAT_SIZE;
                st->size = (zip_uint64_t)size;
            }
            // If size is -1 (e.g. unknown stream size), we just don't set ZIP_STAT_SIZE.
            return 0;
        }

        case ZIP_SOURCE_COMMIT_WRITE:
            // Flush logic if SDL IO requires it (SDL3 usually handles this on close/seek)
            return 0;

        case ZIP_SOURCE_ROLLBACK_WRITE:
            return 0;

        case ZIP_SOURCE_REMOVE:
            // We can't easily "delete" an IO Stream, but returning 0 tells libzip
            // "We successfully prepared the destination for replacement"
            return 0;

        case ZIP_SOURCE_FREE:
            delete src;
            return 0;

        case ZIP_SOURCE_ERROR:
            return 0;

        default:
            return -1;
        }
    }

    bool ZipUtil::SaveZip(const std::string& filepath, const std::vector<FileDesc>& files)
    {
        SDL_IOStream* io = SDL_IOFromFile(filepath.c_str(), "wb");
        if (!io) return false;

        bool result = SaveZipToSDL_IO(io, files);
        SDL_CloseIO(io);
        return result;
    }

    bool ZipUtil::SaveZipToSDL_IO(
        SDL_IOStream* io,
        const std::vector<FileDesc>& files)
    {
        if (!io) return false;

        // --- Create SDL-backed zip source ---
        SDLZipSource* state = new SDLZipSource{ io };

        zip_error_t error;
        zip_error_init(&error);

        zip_source_t* zipSource = zip_source_function_create(
            &ZipUtil::sdl_zip_source_cb,
            state,
            &error);

        if (!zipSource) {
            delete state;
            zip_error_fini(&error);
            return false;
        }

        // Use ZIP_CREATE | ZIP_TRUNCATE to overwrite/create new
        zip_t* zip = zip_open_from_source(
            zipSource,
            ZIP_CREATE | ZIP_TRUNCATE,
            &error);

        if (!zip) {
            // If zip_open fails, it frees zipSource, which frees 'state'.
            // We just need to clean up the error object.
            zip_error_fini(&error);
            return false;
        }
        zip_error_fini(&error);

        for (const FileDesc& file : files) {
            // Allow empty files (size 0), but data ptr must be valid if size > 0
            if (file.filepath.empty() || (file.size > 0 && !file.data))
                continue;

            zip_source_t* fileSource = zip_source_buffer(
                zip,
                file.data,
                file.size,
                0); // 0 = Do not free buffer (Caller owns data)

            if (!fileSource) {
                zip_discard(zip);
                return false;
            }

            // ZIP_FL_OVERWRITE is deprecated in newer libzip but often safe. 
            // Ideally just use default flags (0) for a new archive.
            if (zip_file_add(
                zip,
                file.filepath.c_str(),
                fileSource,
                ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE) < 0)
            {
                zip_source_free(fileSource);
                zip_discard(zip);
                return false;
            }
        }

        // --- Finalize archive ---
        // zip_close is where the actual writing to the stream happens
        if (zip_close(zip) < 0) {
            zip_discard(zip);
            return false;
        }

        return true;
    }

    zip_t* ZipUtil::LoadZipFromSDL_IO(SDL_IOStream* io) {
        if (!io) return nullptr;

        SDLZipSource* state = new SDLZipSource{ io };

        zip_error_t error;
        zip_source_t* src = zip_source_function_create(
            &ZipUtil::sdl_zip_source_cb,
            state,
            &error);

        if (!src) {
            delete state;
            return nullptr;
        }

        zip_t* zip = zip_open_from_source(src, ZIP_RDONLY, &error);
        return zip;
    }

    void ZipUtil::CloseZip(zip_t* zip) {
        if (zip) {
            zip_close(zip);
        }
    }

    std::vector<FileDesc> ZipUtil::ListFiles(zip_t* zip) {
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

    bool ZipUtil::ReadFile(zip_t* zip, const std::string& filename, std::vector<uint8_t>& outData) {
        if (!zip) return false;

        zip_stat_t st;
        zip_stat_init(&st);
        if (zip_stat(zip, filename.c_str(), 0, &st) != 0) {
            return false;
        }

        zip_file_t* file = zip_fopen(zip, filename.c_str(), 0);
        if (!file) return false;

        outData.resize((size_t)st.size);
        zip_int64_t readBytes = zip_fread(file, outData.data(), st.size);
        zip_fclose(file);

        return readBytes == (zip_int64_t)st.size;
    }

}