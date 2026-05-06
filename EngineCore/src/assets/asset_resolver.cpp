#include "assets/asset_resolver.h"
#include "utils/utilities.h"
#include <SDL3/SDL_log.h>
#include <filesystem>

namespace fs = std::filesystem;

namespace AnimationAPP {

AssetResolver& AssetResolver::instance() {
    static AssetResolver s_instance;
    return s_instance;
}

AssetResolver::AssetResolver() {
    // Initialize cache directory
    m_cacheDir = Utilities::getPrefDir("brush_cache/");
    
    // Build initial cache index from disk
    refreshCacheIndex();
    
    SDL_Log("AssetResolver initialized. Cache dir: %s", m_cacheDir.c_str());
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
        SDL_Log("AssetResolver: Found %zu cached assets", m_cachedUIDs.size());
    } catch (const std::exception& e) {
        SDL_Log("AssetResolver: Failed to scan cache dir: %s", e.what());
    }
}

std::string AssetResolver::getResourcePath(const std::string& relativePath) const {
    // assets:// maps to assets/ on disk directly
    return "assets/" + relativePath;
}

std::string AssetResolver::getCachePath(const std::string& uid) const {
    // Cached assets are stored as {cacheDir}/{uid}.bin
    return m_cacheDir + uid + ".bin";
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
            SDL_Log("AssetResolver: uid://%s not cached", uri.path.c_str());
            return "";
        }
        
        default:
            SDL_Log("AssetResolver: Invalid URI scheme");
            return "";
    }
}

std::string AssetResolver::resolve(const std::string& uriString) {
    return resolve(AssetURI::parse(uriString));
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
    // PLACEHOLDER: Server download not implemented
    // In the future, this would:
    // 1. Download from CDN: https://cdn.yourapp.com/assets/{uid}
    // 2. Save to cache directory
    // 3. Update m_cachedUIDs
    // 4. Return local cache path
    
    return std::async(std::launch::async, [this, uri]() -> std::string {
        SDL_Log("AssetResolver: Server download not implemented for uid://%s", uri.path.c_str());
        
        // When implemented, would look like:
        // auto data = downloadFromCDN(uri.path);
        // if (data.empty()) return "";
        // std::string cachePath = getCachePath(uri.path);
        // writeFile(cachePath, data);
        // m_cachedUIDs.insert(uri.path);
        // return cachePath;
        
        return "";  // Placeholder: always fails
    });
}

std::future<std::string> AssetResolver::uploadAsset(const std::string& localPath) {
    // PLACEHOLDER: Server upload not implemented
    // In the future, this would:
    // 1. Compute content hash of asset
    // 2. Check if already exists on server (by hash)
    // 3. If not, upload binary data
    // 4. Return uid:// URI string
    
    return std::async(std::launch::async, [localPath]() -> std::string {
        SDL_Log("AssetResolver: Server upload not implemented for: %s", localPath.c_str());
        
        // When implemented, would return: "uid://sha256-abc123..."
        return "";  // Placeholder: always fails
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
        SDL_Log("AssetResolver: Cache cleared");
    } catch (const std::exception& e) {
        SDL_Log("AssetResolver: Failed to clear cache: %s", e.what());
    }
}

} // namespace AnimationAPP
