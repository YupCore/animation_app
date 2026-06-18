#include "project/effect_package_index.h"

#include "common/numeric_utils.h"
#include "project/effect_package_loader.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace AnimationAPP {
namespace {

using PackageLoadResult =
    std::variant<EffectPackage, std::vector<EffectDiagnostic>>;

void add_index_diagnostic(std::vector<EffectDiagnostic>& diagnostics,
                          const std::filesystem::path& package_path,
                          std::string effect_id,
                          std::string category,
                          std::string field_path,
                          std::string message) {
  diagnostics.push_back(EffectDiagnostic{
      package_path,
      std::move(effect_id),
      std::move(category),
      std::move(field_path),
      std::move(message),
  });
}

std::vector<std::filesystem::path>
collect_package_directories(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> directories;
  std::error_code ec;
  if (root.empty() || !std::filesystem::exists(root, ec) ||
      !std::filesystem::is_directory(root, ec)) {
    return directories;
  }

  for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
    if (ec) {
      break;
    }
    if (!entry.is_directory()) {
      continue;
    }
    const std::filesystem::path manifest_path = entry.path() / "effect.json";
    if (!std::filesystem::is_regular_file(manifest_path, ec)) {
      continue;
    }
    directories.push_back(entry.path());
  }

  std::sort(directories.begin(), directories.end(),
            [](const std::filesystem::path& left,
               const std::filesystem::path& right) {
              return left.generic_string() < right.generic_string();
            });
  return directories;
}

bool append_files_in_directory(const std::filesystem::path& package_root,
                               const std::filesystem::path& root,
                               std::vector<std::filesystem::path>& out_files) {
  std::error_code ec;
  if (!std::filesystem::exists(root, ec) ||
      !std::filesystem::is_directory(root, ec)) {
    return true;
  }

  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(root, ec)) {
    if (ec) {
      return false;
    }
    if (!entry.is_regular_file()) {
      continue;
    }
    out_files.push_back(std::filesystem::relative(entry.path(), package_root));
  }
  return true;
}

std::optional<std::string>
compute_package_hash(const EffectPackage& package,
                     std::vector<EffectDiagnostic>* diagnostics,
                     const std::string& effect_id) {
  const std::filesystem::path& package_root = package.package_root;
  std::vector<std::filesystem::path> files = {std::filesystem::path("effect.json")};
  if (!append_files_in_directory(package_root, package_root / "shaders", files) ||
      !append_files_in_directory(package_root, package_root / "include", files)) {
    if (diagnostics != nullptr) {
      add_index_diagnostic(*diagnostics, package_root, effect_id, "io", "hash",
                           "failed to enumerate package files for hashing");
    }
    return std::nullopt;
  }
  for (const EffectAsset& asset : package.assets) {
    files.push_back(asset.file);
  }
  for (const EffectMesh& mesh : package.meshes) {
    files.push_back(mesh.file);
  }
  if (!package.thumbnail.empty()) {
    files.push_back(package.thumbnail);
  }

  std::sort(files.begin(), files.end(),
            [](const std::filesystem::path& left,
               const std::filesystem::path& right) {
              return left.generic_string() < right.generic_string();
            });
  files.erase(std::unique(files.begin(), files.end()), files.end());

  std::uint64_t hash = kHashSeed64;
  for (const std::filesystem::path& relative_path : files) {
    const std::filesystem::path absolute_path = package_root / relative_path;
    std::ifstream input(absolute_path, std::ios::binary);
    if (!input) {
      if (diagnostics != nullptr) {
        add_index_diagnostic(
            *diagnostics, package_root, effect_id, "io",
            std::string("hash.") + relative_path.generic_string(),
            "failed to open file for hashing");
      }
      return std::nullopt;
    }

    hash = hash_combine_string(hash, relative_path.generic_string());
    const std::string file_bytes((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
    hash = hash_bytes(file_bytes.data(), file_bytes.size(), hash);
  }

  std::ostringstream output;
  output << std::hex << std::nouppercase << std::setfill('0') << std::setw(16)
         << hash;
  return output.str();
}

}  // namespace

void EffectPackageIndex::rebuild(const std::filesystem::path& bundled_root,
                                 const std::filesystem::path& user_root) {
  m_built = true;
  m_packages.clear();
  m_diagnostics.clear();

  std::map<std::string, std::size_t, std::less<>> package_indices;

  const auto ingest_root = [this, &package_indices](
                               const std::filesystem::path& root,
                               const bool create_root) {
    if (root.empty()) {
      return;
    }

    std::error_code ec;
    if (create_root) {
      std::filesystem::create_directories(root, ec);
      if (ec) {
        add_index_diagnostic(
            m_diagnostics, root, "", "io", "userEffectsPath",
            "failed to create user effects root: " + ec.message());
        return;
      }
    }

    for (const std::filesystem::path& package_root :
         collect_package_directories(root)) {
      PackageLoadResult load_result = load_package_from_directory(package_root);
      if (std::holds_alternative<std::vector<EffectDiagnostic>>(load_result)) {
        const auto& diagnostics =
            std::get<std::vector<EffectDiagnostic>>(load_result);
        m_diagnostics.insert(m_diagnostics.end(), diagnostics.begin(),
                             diagnostics.end());
        continue;
      }

      EffectPackage package = std::get<EffectPackage>(std::move(load_result));
      package.package_root = package_root;
      const std::optional<std::string> package_hash =
          compute_package_hash(package, &m_diagnostics, package.id);
      if (!package_hash.has_value()) {
        continue;
      }
      package.last_known_package_hash = *package_hash;

      const auto existing = package_indices.find(package.id);
      if (existing == package_indices.end()) {
        package_indices.emplace(package.id, m_packages.size());
        m_packages.push_back(std::move(package));
        continue;
      }

      m_packages[existing->second] = std::move(package);
    }
  };

  ingest_root(bundled_root, false);
  ingest_root(user_root, true);
}

const EffectPackage* EffectPackageIndex::find_by_id(std::string_view id) const {
  for (const EffectPackage& package : m_packages) {
    if (package.id == id) {
      return &package;
    }
  }
  return nullptr;
}

std::optional<std::string> EffectPackageIndex::package_list_json() const {
  if (!m_built) {
    return std::nullopt;
  }

  nlohmann::json payload = nlohmann::json::array();
  for (const EffectPackage& package : m_packages) {
    nlohmann::json entry = {
        {"id", package.id},
        {"version", package.version},
        {"name", package.name},
        {"description",
         package.description.has_value() ? nlohmann::json(*package.description)
                                         : nlohmann::json(nullptr)},
        {"tags", package.tags},
        {"boundsExpansionPx", package.bounds_expansion_px},
        {"timeDependent", package.time_dependent},
        {"parameterGroups", package.parameter_groups},
        {"parameterGroupCount",
         static_cast<std::uint32_t>(package.parameter_groups.size())},
        {"meshCount", static_cast<std::uint32_t>(package.meshes.size())},
        {"programCount", static_cast<std::uint32_t>(package.programs.size())},
        {"operationCount",
         static_cast<std::uint32_t>(package.implementation.operations.size())},
    };
    entry["category"] =
        package.category.has_value() ? nlohmann::json(*package.category)
                                     : nlohmann::json(nullptr);
    entry["thumbnailRef"] =
        package.thumbnail.empty()
            ? nlohmann::json(nullptr)
            : nlohmann::json(
                  (package.package_root / package.thumbnail).lexically_normal()
                      .string());
    payload.push_back(std::move(entry));
  }
  return payload.dump();
}

std::optional<std::string> EffectPackageIndex::diagnostics_json() const {
  if (!m_built) {
    return std::nullopt;
  }

  nlohmann::json payload = nlohmann::json::array();
  for (const EffectDiagnostic& diagnostic : m_diagnostics) {
    payload.push_back({
        {"packagePath", diagnostic.package_path.string()},
        {"effectId", diagnostic.effect_id},
        {"category", diagnostic.category},
        {"fieldPath", diagnostic.field_path},
        {"message", diagnostic.message},
    });
  }
  return payload.dump();
}

}  // namespace AnimationAPP
