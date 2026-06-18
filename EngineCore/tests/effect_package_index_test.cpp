#include "project/effect_package_index.h"

#include "effect_test_packages.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

fs::path engine_core_root() {
  return fs::path(__FILE__).parent_path().parent_path();
}

fs::path fixture_root(const char* name) {
  return engine_core_root() / "tests" / "test_assets" / "effect_packages" / name;
}

fs::path unique_temp_root(const char* stem) {
  return fs::temp_directory_path() /
         (std::string("animation_app_effect_package_index_") + stem + "_" +
          std::to_string(
              static_cast<long long>(
                  std::chrono::steady_clock::now().time_since_epoch().count())));
}

struct TempRoot {
  explicit TempRoot(const char* stem) : root(unique_temp_root(stem)) {
    fs::remove_all(root);
    fs::create_directories(root);
  }

  ~TempRoot() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }

  fs::path root;
};

void copy_package(const fs::path& source_root, const fs::path& target_root) {
  fs::create_directories(target_root.parent_path());
  fs::copy(source_root, target_root,
           fs::copy_options::recursive | fs::copy_options::overwrite_existing);
}

void write_text(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

std::string read_text(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
}

}  // namespace

TEST(EffectPackageIndexTest, BundledOnly) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("bundled_only");
  copy_package(fixture_root("valid_grunge"), temp.root / "bundled" / "grunge");

  AnimationAPP::EffectPackageIndex index;
  index.rebuild(temp.root / "bundled", temp.root / "user");

  ASSERT_EQ(index.packages().size(), 1u);
  ASSERT_TRUE(index.diagnostics().empty());
  const AnimationAPP::EffectPackage* package =
      index.find_by_id("app.effects.grunge");
  ASSERT_NE(package, nullptr);
  EXPECT_EQ(package->name, "Grunge");
  EXPECT_EQ(package->package_root, (temp.root / "bundled" / "grunge"));
  EXPECT_FALSE(package->last_known_package_hash.empty());
}

TEST(EffectPackageIndexTest, UserShadowsBundled) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("user_shadows");
  const fs::path bundled_dir = temp.root / "bundled" / "invert";
  const fs::path user_dir = temp.root / "user" / "invert_override";
  copy_package(fixture_root("valid_minimal"), bundled_dir);
  copy_package(fixture_root("valid_minimal"), user_dir);

  const fs::path user_manifest = user_dir / "effect.json";
  std::string manifest = read_text(user_manifest);
  const std::string old_name = "\"name\": \"Invert\"";
  const std::string new_name = "\"name\": \"Invert Override\"";
  const std::size_t name_pos = manifest.find(old_name);
  ASSERT_NE(name_pos, std::string::npos);
  manifest.replace(name_pos, old_name.size(), new_name);
  const std::string old_version = "\"version\": \"1.0.0\"";
  const std::string new_version = "\"version\": \"1.1.0\"";
  const std::size_t version_pos = manifest.find(old_version);
  ASSERT_NE(version_pos, std::string::npos);
  manifest.replace(version_pos, old_version.size(), new_version);
  write_text(user_manifest, manifest);

  AnimationAPP::EffectPackageIndex index;
  index.rebuild(temp.root / "bundled", temp.root / "user");

  const AnimationAPP::EffectPackage* package =
      index.find_by_id("app.effects.invert");
  ASSERT_NE(package, nullptr);
  EXPECT_EQ(package->name, "Invert Override");
  EXPECT_EQ(package->version, "1.1.0");
  EXPECT_EQ(package->package_root, user_dir);
}

TEST(EffectPackageIndexTest, UserValidationFailureKeepsBundled) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("user_invalid");
  const fs::path bundled_dir = temp.root / "bundled" / "invert";
  const fs::path user_dir = temp.root / "user" / "invert_override";
  copy_package(fixture_root("valid_minimal"), bundled_dir);
  copy_package(fixture_root("valid_minimal"), user_dir);

  write_text(user_dir / "shaders" / "main.frag",
             "#include \"../escape.glsl\"\nvoid app_main() {}\n");

  AnimationAPP::EffectPackageIndex index;
  index.rebuild(temp.root / "bundled", temp.root / "user");

  const AnimationAPP::EffectPackage* package =
      index.find_by_id("app.effects.invert");
  ASSERT_NE(package, nullptr);
  EXPECT_EQ(package->package_root, bundled_dir);
  ASSERT_FALSE(index.diagnostics().empty());
}

TEST(EffectPackageIndexTest, PackageHashStable) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("hash_stable");
  copy_package(fixture_root("valid_grunge"), temp.root / "bundled" / "grunge");

  AnimationAPP::EffectPackageIndex first;
  AnimationAPP::EffectPackageIndex second;
  first.rebuild(temp.root / "bundled", temp.root / "user");
  second.rebuild(temp.root / "bundled", temp.root / "user");

  const AnimationAPP::EffectPackage* first_package =
      first.find_by_id("app.effects.grunge");
  const AnimationAPP::EffectPackage* second_package =
      second.find_by_id("app.effects.grunge");
  ASSERT_NE(first_package, nullptr);
  ASSERT_NE(second_package, nullptr);
  EXPECT_EQ(first_package->last_known_package_hash,
            second_package->last_known_package_hash);
}

TEST(EffectPackageIndexTest, PackageHashChangesOnEdit) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("hash_changes");
  const fs::path package_dir = temp.root / "bundled" / "grunge";
  copy_package(fixture_root("valid_grunge"), package_dir);

  AnimationAPP::EffectPackageIndex before;
  before.rebuild(temp.root / "bundled", temp.root / "user");
  const AnimationAPP::EffectPackage* before_package =
      before.find_by_id("app.effects.grunge");
  ASSERT_NE(before_package, nullptr);
  const std::string before_hash = before_package->last_known_package_hash;

  write_text(package_dir / "shaders" / "main.frag",
             read_text(package_dir / "shaders" / "main.frag") +
                 "\n// hash edit\n");

  AnimationAPP::EffectPackageIndex after;
  after.rebuild(temp.root / "bundled", temp.root / "user");
  const AnimationAPP::EffectPackage* after_package =
      after.find_by_id("app.effects.grunge");
  ASSERT_NE(after_package, nullptr);
  EXPECT_NE(before_hash, after_package->last_known_package_hash);
}

TEST(EffectPackageIndexTest, PackageHashChangesOnMeshEdit) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("mesh_hash_changes");
  const fs::path package_dir = temp.root / "bundled" / "mesh_warp";
  copy_package(fixture_root("app.effects.mesh_warp"), package_dir);

  AnimationAPP::EffectPackageIndex before;
  before.rebuild(temp.root / "bundled", temp.root / "user");
  const AnimationAPP::EffectPackage* before_package =
      before.find_by_id("app.effects.mesh_warp");
  ASSERT_NE(before_package, nullptr);
  ASSERT_EQ(before_package->meshes.size(), 1u);
  const std::string before_hash = before_package->last_known_package_hash;

  std::string mesh_json = read_text(package_dir / "meshes" / "grid.json");
  const std::size_t center_pos = mesh_json.find("[0.5, 0.15]");
  ASSERT_NE(center_pos, std::string::npos);
  mesh_json.replace(center_pos, std::string("[0.5, 0.15]").size(), "[0.5, 0.2]");
  write_text(package_dir / "meshes" / "grid.json", mesh_json);

  AnimationAPP::EffectPackageIndex after;
  after.rebuild(temp.root / "bundled", temp.root / "user");
  const AnimationAPP::EffectPackage* after_package =
      after.find_by_id("app.effects.mesh_warp");
  ASSERT_NE(after_package, nullptr);
  EXPECT_NE(before_hash, after_package->last_known_package_hash);
}

TEST(EffectPackageIndexTest, EmptyDirsIgnored) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempRoot temp("empty_dirs");
  fs::create_directories(temp.root / "bundled" / "empty");
  fs::create_directories(temp.root / "user" / "also_empty");

  AnimationAPP::EffectPackageIndex index;
  index.rebuild(temp.root / "bundled", temp.root / "user");

  EXPECT_TRUE(index.packages().empty());
  EXPECT_TRUE(index.diagnostics().empty());
}
