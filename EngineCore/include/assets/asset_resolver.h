#pragma once
#include <string>
#include <unordered_set>
#include <future>
#include <memory>
#include "assets/asset_uri.h"

/**
 * @file asset_resolver.h
 * @brief Generic asset resolution system with caching
 * 
 * Resolves asset URIs to local filesystem paths.
 * - assets:// maps to assets/ folder
 * - file:// uses direct path
 * - uid:// checks cache, downloads if missing (placeholder)
 * 
 * This resolver is designed to be generic and can be extended
 * for any asset type (textures, audio, etc.)
 */

namespace AnimationAPP {

class AssetResolver {
public:
    /**
     * @brief Get the singleton instance
     */
    static AssetResolver& instance();

    // Delete copy/move
    AssetResolver(const AssetResolver&) = delete;
    AssetResolver& operator=(const AssetResolver&) = delete;

    /**
     * @brief Resolve a URI to a local filesystem path
     * 
     * For assets:// and file://, returns path immediately.
     * For uid://, checks cache first. If not cached, returns empty
     * and caller should use fetchAsync() to download.
     * 
     * @param uri Parsed asset URI
     * @return Local filesystem path, or empty string if unavailable
     */
    std::string resolve(const AssetURI& uri);

    /**
     * @brief Convenience overload that parses URI string first
     */
    std::string resolve(const std::string& uriString);

    /**
     * @brief Check if an asset is cached locally (for uid:// scheme)
     * @param uri Parsed asset URI
     * @return true if available without network access
     */
    bool isCached(const AssetURI& uri) const;

    /**
     * @brief Async fetch for uid:// assets
     * 
     * Downloads asset from CDN and stores in cache.
     * Returns future with local path on success or empty on failure.
     * 
     * @param uri Parsed asset URI (must be uid:// scheme)
     * @return Future containing local path when download completes
     */
    std::future<std::string> fetchAsync(const AssetURI& uri);

    /**
     * @brief Upload a local asset to get a uid://
     * 
     * PLACEHOLDER: Currently logs a message and returns empty future.
     * To be implemented when server integration is added.
     * 
     * @param localPath Path to local asset file
     * @return Future containing uid:// URI string
     */
    std::future<std::string> uploadAsset(const std::string& localPath);

    /**
     * @brief Get the cache directory path
     */
    std::string getCacheDir() const { return m_cacheDir; }

    /**
     * @brief Clear all cached assets
     */
    void clearCache();

    /**
     * @brief Refresh the in-memory cache index from disk
     */
    void refreshCacheIndex();

private:
    AssetResolver();
    
    // Cache directory
    std::string m_cacheDir;
    
    // In-memory index of cached UIDs (for fast lookup)
    std::unordered_set<std::string> m_cachedUIDs;
    
    // Build path for cached asset
    std::string getCachePath(const std::string& uid) const;
    
    // Build path for assets:// asset
    std::string getResourcePath(const std::string& relativePath) const;
};

} // namespace AnimationAPP
