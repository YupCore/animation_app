#pragma once
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <unordered_set>
#include "assets/asset_uri.h"

/**
 * @file asset_resolver.h
 * @brief Generic asset resolution system with caching
 *
 * Resolves local asset URIs to local filesystem paths.
 * - assets:// maps to assets/ folder
 * - file:// uses direct path
 * - uid:// checks local cache only (remote fetch/upload deferred)
 *
 * The resolver also owns the app-support cache roots used by media import:
 * brush UID cache, media metadata cache, and raw RGBA disk frame cache.
 * Roots are kept distinct so cleanup of one cannot scrub the others.
 */

namespace AnimationAPP {

/**
 * @brief Lightweight source-file revision fingerprint.
 *
 * Captures file size and last-modified time so callers can detect that an
 * underlying source media file changed between sessions without hashing the
 * full file. Cache keys can embed `fingerprint()` to invalidate stale entries.
 * Optional content hashing is left to callers that need stronger validation.
 */
struct AssetFileRevision {
    bool valid = false;
    std::uint64_t size_bytes = 0;
    std::int64_t mtime_ns = 0;

    bool operator==(const AssetFileRevision& other) const noexcept {
        return valid == other.valid &&
               size_bytes == other.size_bytes &&
               mtime_ns == other.mtime_ns;
    }
    bool operator!=(const AssetFileRevision& other) const noexcept {
        return !(*this == other);
    }

    /**
     * @brief Stable fingerprint string suitable for cache keys.
     *
     * Returns "0:0:0" when revision is invalid so cache key formatting can
     * include it unconditionally.
     */
    std::string fingerprint() const;
};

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
     * For uid://, checks local cache only. If not cached, returns empty.
     *
     * @param uri Parsed asset URI
     * @return Local filesystem path, or empty string if unavailable
     */
    std::string resolve(const AssetURI& uri);

    /**
     * @brief Check if an asset is cached locally (for uid:// scheme)
     * @param uri Parsed asset URI
     * @return true if available without network access
     */
    bool isCached(const AssetURI& uri) const;

    /**
     * @brief Async fetch for uid:// assets (deferred)
     *
     * Current behavior: returns empty string and logs deferred status.
     *
     * @param uri Parsed asset URI (must be uid:// scheme)
     * @return Future containing local path when download completes
     */
    std::future<std::string> fetchAsync(const AssetURI& uri);

    /**
     * @brief Upload a local asset to get a uid:// (deferred)
     *
     * Current behavior: returns empty string and logs deferred status.
     *
     * @param localPath Path to local asset file
     * @return Future containing uid:// URI string
     */
    std::future<std::string> uploadAsset(const std::string& localPath);

    /**
     * @brief Get the brush UID cache directory path.
     *
     * Used exclusively by the brush asset uid:// scheme. The media cache and
     * disk frame cache live under their own roots and never reuse this dir.
     */
    std::string getCacheDir() const { return m_cacheDir; }

    /**
     * @brief Root directory for media-specific disposable cache content.
     *
     * Always under the app support area; never reuses the brush UID cache
     * directory. Callers name files inside this root through
     * `makeDisposableCachePath` so contents stay scrubbable.
     */
    std::string getMediaCacheRoot() const;

    /**
     * @brief Root directory for raw RGBA post-effect disk frame cache.
     *
     * Separate from the media cache so disk frame cleanup can scrub only
     * frame data without touching media metadata. Always under the app
     * support area; never reuses the brush UID cache directory.
     */
    std::string getDiskFrameCacheRoot() const;

    /**
     * @brief Build a disposable cache file path under the given cache root.
     *
     * `hashHex` must be a non-empty hex string (0-9, a-f, A-F). Non-hex input
     * returns an empty string so callers cannot accidentally escape the cache
     * root through path traversal. `extension` is appended verbatim (a leading
     * dot is expected, e.g. ".rgba"). The cache root directory is created by
     * the underlying `getPrefDir` helper; the cache file itself is not.
     */
    std::string makeDisposableCachePath(
        const std::string& cacheRoot,
        const std::string& hashHex,
        const std::string& extension) const;

    /**
     * @brief Read source-file revision (size + last modified time).
     *
     * Returns an invalid revision for non-local URIs, missing files, or
     * filesystem errors. Callers should include `fingerprint()` in cache keys
     * that depend on source media content remaining stable.
     */
    AssetFileRevision sourceFileRevision(const AssetURI& uri) const;
    AssetFileRevision sourceFileRevision(const std::string& localPath) const;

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
