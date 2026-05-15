#include "assets/asset_resolver.h"
#include "utils/utilities.h"
#include "platform/log.h"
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
    
    ENGINE_LOG("AssetResolver initialized. Cache dir: %s", m_cacheDir.c_str());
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
        ENGINE_LOG("AssetResolver: Found %zu cached assets", m_cachedUIDs.size());
    } catch (const std::exception& e) {
        ENGINE_LOG("AssetResolver: Failed to scan cache dir: %s", e.what());
    }
}

std::string AssetResolver::getResourcePath(const std::string& relativePath) const {
    return Utilities::getAssetsBasePath() + relativePath;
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
            ENGINE_LOG("AssetResolver: uid://%s not cached", uri.path.c_str());
            return "";
        }
        
        default:
            ENGINE_LOG("AssetResolver: Invalid URI scheme");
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
    return std::async(std::launch::async, [this, uri]() -> std::string {
        ENGINE_LOG("AssetResolver: uid remote fetch deferred; cache-only mode for uid://%s",
                   uri.path.c_str());
        return "";
    });
}

std::future<std::string> AssetResolver::uploadAsset(const std::string& localPath) {
    return std::async(std::launch::async, [localPath]() -> std::string {
        ENGINE_LOG("AssetResolver: uid upload deferred; cache-only mode for: %s",
                   localPath.c_str());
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
        ENGINE_LOG("AssetResolver: Cache cleared");
    } catch (const std::exception& e) {
        ENGINE_LOG("AssetResolver: Failed to clear cache: %s", e.what());
    }
}

} // namespace AnimationAPP
