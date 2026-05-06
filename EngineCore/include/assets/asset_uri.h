#pragma once
#include <string>
#include <cstdint>
#include <algorithm>
#include <cctype>

/**
 * @file asset_uri.h
 * @brief URI system for asset resolution
 * 
 * Supports three schemes:
 * - assets:// - Built-in assets in assets/ folder
 * - file://      - Absolute filesystem paths
 * - uid://       - Cloud-hosted assets (resolved via cache or download)
 */

namespace AnimationAPP {

/**
 * @brief Asset URI scheme types
 */
enum class AssetScheme : uint8_t {
    Resources,  // assets://path/to/asset - Built-in assets
    File,       // file:///C:/path/to/asset  - Filesystem path
    UID,        // uid://uuid-string         - Cloud-hosted, cached locally
    Invalid     // Parse failure
};

/**
 * @brief Parsed asset URI
 * 
 * Examples:
 *   "assets://brush_tips/circle" -> {Resources, "brush_tips/circle"}
 *   "file:///C:/textures/my.png"    -> {File, "C:/textures/my.png"}
 *   "uid://a1b2c3d4-e5f6-7890"      -> {UID, "a1b2c3d4-e5f6-7890"}
 */
struct AssetURI {
    AssetScheme scheme = AssetScheme::Invalid;
    std::string path;  // Relative path for assets://, UUID for uid://, absolute for file://

    /**
     * @brief Parse a URI string into an AssetURI
     * @param rawUri Full URI string
     * @return Parsed AssetURI (check scheme != Invalid for success)
     */
    static AssetURI parse(const std::string& rawUri) {
        AssetURI result;
        if (rawUri.empty()) return result;

        // 1. Trim whitespace
        std::string uri = rawUri;
        uri.erase(0, uri.find_first_not_of(" \t\n\r"));
        size_t end = uri.find_last_not_of(" \t\n\r");
        if (end != std::string::npos) uri.erase(end + 1);
        
        if (uri.empty()) return result;

        // Helper: Case-insensitive prefix check
        auto startsWith = [&](const std::string& s, const std::string& prefix) {
            if (s.size() < prefix.size()) return false;
            return std::equal(prefix.begin(), prefix.end(), s.begin(), 
                [](char a, char b) { return std::tolower(a) == std::tolower(b); });
        };

        // Helper: URL Decode
        auto urlDecode = [](const std::string& str) -> std::string {
            std::string ret;
            ret.reserve(str.size());
            for (size_t i = 0; i < str.size(); ++i) {
                if (str[i] == '%' && i + 2 < str.size()) {
                    auto hexValue = [](char c) -> int {
                        if (c >= '0' && c <= '9') return c - '0';
                        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                        return -1;
                    };
                    int h1 = hexValue(str[i+1]);
                    int h2 = hexValue(str[i+2]);
                    if (h1 >= 0 && h2 >= 0) {
                        ret += static_cast<char>((h1 << 4) | h2);
                        i += 2;
                    } else {
                        ret += str[i];
                    }
                } else if (str[i] == '+') {
                    ret += ' ';
                } else {
                    ret += str[i];
                }
            }
            return ret;
        };

        // 2. Identify Scheme and Parse
        if (startsWith(uri, "assets://")) {
            result.scheme = AssetScheme::Resources;
            std::string p = urlDecode(uri.substr(9));
            // Sanitize: prevent directory traversal
            if (p.find("..") != std::string::npos) {
                result.scheme = AssetScheme::Invalid; 
            } else {
                result.path = p;
            }
        }
        else if (startsWith(uri, "file://")) {
            result.scheme = AssetScheme::File;
            std::string remain = uri.substr(7);
            
            // Check for file:/// (Local file starting with slash)
            if (remain.size() >= 1 && (remain[0] == '/' || remain[0] == '\\')) {
                // file:///C:/path or file:///path
                std::string temp = urlDecode(remain);
                // Strip leading slash if it looks like /C:/
                if (temp.size() >= 3 && (temp[0] == '/' || temp[0] == '\\') &&
                    std::isalpha(static_cast<unsigned char>(temp[1])) && 
                    (temp[2] == ':' || temp[2] == '|')) {
                    result.path = temp.substr(1);
                } else {
                    result.path = temp;
                }
            }
            // Check for file://C:/ (Non-standard)
            else if (remain.size() >= 2 && 
                     std::isalpha(static_cast<unsigned char>(remain[0])) && 
                     (remain[1] == ':' || remain[1] == '|')) {
                result.path = urlDecode(remain);
            }
            // Fallback: UNC path file://server/share
            else {
                result.path = "//" + urlDecode(remain);
            }
        }
        else if (startsWith(uri, "uid://")) {
            result.scheme = AssetScheme::UID;
            result.path = uri.substr(6); 
        }
        // Implicit paths
        else {
            std::string decoded = urlDecode(uri);
            if ((decoded.size() >= 2 && std::isalpha(static_cast<unsigned char>(decoded[0])) && decoded[1] == ':') || 
                (decoded.size() >= 1 && (decoded[0] == '/' || decoded[0] == '\\'))) {
                result.scheme = AssetScheme::File;
                result.path = decoded;
            } else {
                result.scheme = AssetScheme::Invalid;
                result.path = uri;
            }
        }
        
        // Final normalization
        if (!result.path.empty()) {
            std::replace(result.path.begin(), result.path.end(), '\\', '/');
            if (result.path.size() >= 2 && std::isalpha(static_cast<unsigned char>(result.path[0])) && result.path[1] == '|') {
                result.path[1] = ':';
            }
        }
        
        return result;
    }

    /**
     * @brief Convert AssetURI back to string representation
     */
    std::string toString() const {
        switch (scheme) {
            case AssetScheme::Resources:
                return "assets://" + path;
            case AssetScheme::File:
                if (path.length() >= 2 && path[1] == ':') { 
                    return "file:///" + path; 
                }
                if (!path.empty() && path[0] == '/') {
                    return "file://" + path;
                }
                return "file:///" + path;
            case AssetScheme::UID:
                return "uid://" + path;
            default:
                return path;
        }
    }

    /**
     * @brief Check if asset can be resolved without network
     */
    bool isLocal() const {
        return scheme == AssetScheme::Resources || scheme == AssetScheme::File;
    }

    /**
     * @brief Check if asset may require network download
     */
    bool isRemote() const {
        return scheme == AssetScheme::UID;
    }

    /**
     * @brief Check if URI was parsed successfully
     */
    bool isValid() const {
        return scheme != AssetScheme::Invalid && !path.empty();
    }

    /**
     * @brief Equality comparison
     */
    bool operator==(const AssetURI& other) const {
        return scheme == other.scheme && path == other.path;
    }
    
    bool operator!=(const AssetURI& other) const {
        return !(*this == other);
    }
};

} // namespace AnimationAPP
