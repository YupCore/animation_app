#include "assets/asset_resolver.h"
#include "utils/utilities.h"
#include "platform/log.h"
#include "rendering/render_debug.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

constexpr char kMediaCacheSubdir[] = "media_cache/";
constexpr char kDiskFrameCacheSubdir[] = "frame_cache/";

bool isHexCharOnly(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        const bool digit = c >= '0' && c <= '9';
        const bool lower = c >= 'a' && c <= 'f';
        const bool upper = c >= 'A' && c <= 'F';
        if (!digit && !lower && !upper) return false;
    }
    return true;
}

}  // namespace

std::string AssetFileRevision::fingerprint() const {
    if (!valid) {
        return std::string("0:0:0");
    }
    char buf[64];
    std::snprintf(buf,
                  sizeof(buf),
                  "1:%llu:%lld",
                  static_cast<unsigned long long>(size_bytes),
                  static_cast<long long>(mtime_ns));
    return std::string(buf);
}

AssetResolver& AssetResolver::instance() {
    static AssetResolver s_instance;
    return s_instance;
}

AssetResolver::AssetResolver() {
    // Initialize brush UID cache directory; media cache and disk frame cache
    // roots resolve on demand so test fixtures can swap docs base path between
    // calls without needing to rebuild the singleton.
    m_cacheDir = Utilities::getPrefDir("brush_cache/");

    // Build initial cache index from disk
    refreshCacheIndex();

    if (render_debug_enabled()) {
        ENGINE_LOG("AssetResolver initialized. Cache dir: %s", m_cacheDir.c_str());
    }
}

void AssetResolver::refreshCacheIndex() {
    m_cachedUIDs.clear();
    
    if (m_cacheDir.empty()) return;
    
    try {
        if (fs::exists(m_cacheDir)) {
            for (const auto& entry : fs::directory_iterator(m_cacheDir)) {
                if (entry.is_regular_file()) {
                    // Extract UID from filename (remove extension)
                    std::string filename = entry.path().stem().string();
                    m_cachedUIDs.insert(filename);
                }
            }
        }
        if (render_debug_enabled()) {
            ENGINE_LOG("AssetResolver: Found %zu cached assets", m_cachedUIDs.size());
        }
    } catch (const std::exception& e) {
        if (render_debug_enabled()) {
            ENGINE_LOG("AssetResolver: Failed to scan cache dir: %s", e.what());
        }
    }
}

std::string AssetResolver::getResourcePath(const std::string& relativePath) const {
    return Utilities::getAssetsBasePath() + relativePath;
}

std::string AssetResolver::getCachePath(const std::string& uid) const {
    // Cached assets are stored as {cacheDir}/{uid}.bin
    return m_cacheDir + uid + ".bin";
}

std::string AssetResolver::getMediaCacheRoot() const {
    return Utilities::getPrefDir(kMediaCacheSubdir);
}

std::string AssetResolver::getDiskFrameCacheRoot() const {
    return Utilities::getPrefDir(kDiskFrameCacheSubdir);
}

std::string AssetResolver::makeDisposableCachePath(
    const std::string& cacheRoot,
    const std::string& hashHex,
    const std::string& extension) const {
    if (cacheRoot.empty() || !isHexCharOnly(hashHex)) {
        return std::string();
    }
    std::string normalizedRoot = cacheRoot;
    const char last = normalizedRoot.back();
    if (last != '/' && last != '\\') {
        normalizedRoot += '/';
    }
    return normalizedRoot + hashHex + extension;
}

AssetFileRevision AssetResolver::sourceFileRevision(const AssetURI& uri) const {
    if (!uri.isValid() || !uri.isLocal()) {
        return AssetFileRevision{};
    }
    if (uri.scheme == AssetScheme::File) {
        return sourceFileRevision(uri.path);
    }
    if (uri.scheme == AssetScheme::Resources) {
        return sourceFileRevision(getResourcePath(uri.path));
    }
    return AssetFileRevision{};
}

AssetFileRevision AssetResolver::sourceFileRevision(const std::string& localPath) const {
    AssetFileRevision rev;
    if (localPath.empty()) return rev;

    std::error_code ec;
    const fs::path p(localPath);
    if (!fs::is_regular_file(p, ec) || ec) {
        return rev;
    }

    const auto size = fs::file_size(p, ec);
    if (ec) {
        return rev;
    }

    const auto mtime = fs::last_write_time(p, ec);
    if (ec) {
        return rev;
    }

    rev.valid = true;
    rev.size_bytes = static_cast<std::uint64_t>(size);
    rev.mtime_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                       mtime.time_since_epoch())
                       .count();
    return rev;
}

std::string AssetResolver::resolve(const AssetURI& uri) {
    switch (uri.scheme) {
        case AssetScheme::Resources: {
            std::string path = getResourcePath(uri.path);
            return path;
        }
        
        case AssetScheme::File: {
            // Direct filesystem path
            return uri.path;
        }
        
        case AssetScheme::UID: {
            // Check if cached
            if (isCached(uri)) {
                return getCachePath(uri.path);
            }
            // Not cached - caller should use fetchAsync()
            if (render_debug_enabled()) {
                ENGINE_LOG("AssetResolver: uid://%s not cached", uri.path.c_str());
            }
            return "";
        }
        
        default:
            if (render_debug_enabled()) {
                ENGINE_LOG("AssetResolver: Invalid URI scheme");
            }
            return "";
    }
}

bool AssetResolver::isCached(const AssetURI& uri) const {
    if (uri.scheme != AssetScheme::UID) {
        // assets:// and file:// are always "cached" locally
        return uri.isLocal();
    }
    
    // Check in-memory index first (fast path)
    if (m_cachedUIDs.find(uri.path) != m_cachedUIDs.end()) {
        return true;
    }
    
    // Double-check filesystem in case index is stale
    std::string cachePath = getCachePath(uri.path);
    return fs::exists(cachePath);
}

std::future<std::string> AssetResolver::fetchAsync(const AssetURI& uri) {
    return std::async(std::launch::async, [this, uri]() -> std::string {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "AssetResolver: uid remote fetch deferred; cache-only mode for uid://%s",
                uri.path.c_str());
        }
        return "";
    });
}

std::future<std::string> AssetResolver::uploadAsset(const std::string& localPath) {
    return std::async(std::launch::async, [localPath]() -> std::string {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "AssetResolver: uid upload deferred; cache-only mode for: %s",
                localPath.c_str());
        }
        return "";
    });
}

void AssetResolver::clearCache() {
    if (m_cacheDir.empty()) return;
    
    try {
        for (const auto& entry : fs::directory_iterator(m_cacheDir)) {
            if (entry.is_regular_file()) {
                fs::remove(entry.path());
            }
        }
        m_cachedUIDs.clear();
        if (render_debug_enabled()) {
            ENGINE_LOG("AssetResolver: Cache cleared");
        }
    } catch (const std::exception& e) {
        if (render_debug_enabled()) {
            ENGINE_LOG("AssetResolver: Failed to clear cache: %s", e.what());
        }
    }
}

} // namespace AnimationAPP
