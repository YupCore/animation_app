#pragma once

#include "project/effect_package.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AnimationAPP {

class EffectPackageIndex {
public:
  void rebuild(const std::filesystem::path& bundled_root,
               const std::filesystem::path& user_root);

  [[nodiscard]] const EffectPackage* find_by_id(std::string_view id) const;
  [[nodiscard]] const std::vector<EffectPackage>& packages() const {
    return m_packages;
  }
  [[nodiscard]] const std::vector<EffectDiagnostic>& diagnostics() const {
    return m_diagnostics;
  }
  [[nodiscard]] std::optional<std::string> package_list_json() const;
  [[nodiscard]] std::optional<std::string> diagnostics_json() const;

private:
  bool m_built = false;
  std::vector<EffectPackage> m_packages;
  std::vector<EffectDiagnostic> m_diagnostics;
};

}  // namespace AnimationAPP
