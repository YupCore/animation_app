#pragma once

#include "common/utilities.h"
#include "project/effect_package_index.h"

#include <filesystem>
#include <string>

namespace animationapp_test {

inline std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

inline std::filesystem::path source_assets_root() {
    return engine_core_root() / "assets";
}

inline void configure_source_assets_path() {
    std::string assets_path = source_assets_root().generic_string();
    if (!assets_path.empty() && assets_path.back() != '/') {
        assets_path.push_back('/');
    }
    AnimationAPP::Utilities::getAssetsBasePath() = assets_path;
}

struct ScopedSourceAssetsPath {
    ScopedSourceAssetsPath()
        : previous_assets(AnimationAPP::Utilities::getAssetsBasePath()) {
        configure_source_assets_path();
    }

    ~ScopedSourceAssetsPath() {
        AnimationAPP::Utilities::getAssetsBasePath() = previous_assets;
    }

    std::string previous_assets;
};

inline std::filesystem::path effect_package_test_root() {
    return std::filesystem::path(__FILE__).parent_path() / "test_assets" /
           "effect_packages";
}

inline AnimationAPP::EffectPackageIndex make_effect_package_index() {
    configure_source_assets_path();
    AnimationAPP::EffectPackageIndex index;
    index.rebuild(effect_package_test_root(), {});
    return index;
}

}  // namespace animationapp_test
