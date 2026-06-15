#pragma once

#include "project/effect_package.h"

#include <filesystem>
#include <variant>
#include <vector>

namespace AnimationAPP {

[[nodiscard]] std::variant<EffectPackage, std::vector<EffectDiagnostic>>
load_package_from_directory(const std::filesystem::path& package_root);

}  // namespace AnimationAPP
