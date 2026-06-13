#include "common/utilities.h"

namespace AnimationAPP::Utilities {

std::string& assetsBasePathStorage() {
    static std::string path = "assets/";
    return path;
}

std::string& docsBasePathStorage() {
    static std::string path;
    return path;
}

}  // namespace AnimationAPP::Utilities
