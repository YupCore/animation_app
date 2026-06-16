#pragma once

#include "project/effect_package_index.h"

#include <filesystem>

namespace animationapp_test {

inline std::filesystem::path effect_package_test_root() {
    return std::filesystem::path(__FILE__).parent_path() /
           "test_assets" / "effect_packages";
}

inline AnimationAPP::EffectPackageIndex make_effect_package_index() {
    AnimationAPP::EffectPackageIndex index;
    index.rebuild(effect_package_test_root(), {});
    return index;
}

}  // namespace animationapp_test
