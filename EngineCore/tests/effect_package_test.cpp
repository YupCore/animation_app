#include "project/effect_package_loader.h"

#include "effect_test_packages.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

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
         (std::string("animation_app_effect_package_") + stem + "_" +
          std::to_string(
              static_cast<long long>(
                  std::chrono::steady_clock::now().time_since_epoch().count())));
}

void write_text(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << text;
}

struct TempPackageDir {
  explicit TempPackageDir(const char* stem) : root(unique_temp_root(stem)) {
    fs::remove_all(root);
    fs::create_directories(root);
  }

  ~TempPackageDir() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }

  fs::path root;
};

const std::vector<AnimationAPP::EffectDiagnostic>& expect_failure(
    const std::variant<
        AnimationAPP::EffectPackage,
        std::vector<AnimationAPP::EffectDiagnostic>>& result) {
  EXPECT_TRUE(std::holds_alternative<std::vector<AnimationAPP::EffectDiagnostic>>(result));
  return std::get<std::vector<AnimationAPP::EffectDiagnostic>>(result);
}

bool has_diagnostic(
    const std::vector<AnimationAPP::EffectDiagnostic>& diagnostics,
    const std::string& field_path_substr,
    const std::string& message_substr) {
  for (const AnimationAPP::EffectDiagnostic& diagnostic : diagnostics) {
    if (diagnostic.field_path.find(field_path_substr) != std::string::npos &&
        diagnostic.message.find(message_substr) != std::string::npos) {
      return true;
    }
  }
  return false;
}

std::string minimal_manifest_with_operations(const std::string& operations_json) {
  return "{\n"
         "  \"schemaVersion\": 1,\n"
         "  \"id\": \"app.effects.test\",\n"
         "  \"version\": \"1.0.0\",\n"
         "  \"name\": \"Test\",\n"
         "  \"parameterGroups\": [\n"
         "    {\n"
         "      \"label\": \"Main\",\n"
         "      \"parameters\": [\n"
         "        {\n"
         "          \"id\": \"amount\",\n"
         "          \"type\": \"percent\",\n"
         "          \"label\": \"Amount\",\n"
         "          \"default\": 1.0,\n"
         "          \"min\": 0.0,\n"
         "          \"max\": 1.0,\n"
         "          \"step\": 0.01\n"
         "        }\n"
         "      ]\n"
         "    }\n"
         "  ],\n"
         "  \"programs\": {\n"
         "    \"main\": {\n"
         "      \"fragment\": \"shaders/main.frag\"\n"
         "    }\n"
         "  },\n"
         "  \"implementation\": {\n"
         "    \"operations\": " +
         operations_json +
         "\n"
         "  }\n"
         "}\n";
}

void write_minimal_shader_package(
    const fs::path& root,
    const std::string& manifest_text,
    const std::string& shader_text = "void app_main() {}\n") {
  write_text(root / "effect.json", manifest_text);
  write_text(root / "shaders" / "main.frag", shader_text);
}

}  // namespace

TEST(EffectPackageTest, LoadValidGrungeSucceeds) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  const auto result =
      AnimationAPP::load_package_from_directory(fixture_root("valid_grunge"));
  ASSERT_TRUE(std::holds_alternative<AnimationAPP::EffectPackage>(result));

  const AnimationAPP::EffectPackage& package =
      std::get<AnimationAPP::EffectPackage>(result);
  EXPECT_EQ(package.id, "app.effects.grunge");
  EXPECT_EQ(package.name, "Grunge");
  ASSERT_EQ(package.assets.size(), 1u);
  EXPECT_EQ(package.assets[0].id, "grungeA");
  ASSERT_EQ(package.parameter_groups.size(), 2u);
  EXPECT_EQ(package.parameter_groups[1].parameters[0].id, "t1.scale");
}

TEST(EffectPackageTest, LoadMissingManifestFails) {
  TempPackageDir package("missing_manifest");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, "effect.json", "manifest is missing"));
}

TEST(EffectPackageTest, LoadBadSchemaVersionFails) {
  TempPackageDir package("bad_schema");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"samples\":{\"source\":\"input\"},"
          "\"output\":\"output\""
          "}]")
          .replace(
              minimal_manifest_with_operations("[]").find("\"schemaVersion\": 1"),
              std::string("\"schemaVersion\": 1").size(),
              "\"schemaVersion\": 2"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(
      has_diagnostic(diagnostics, "schemaVersion", "unsupported schemaVersion"));
}

TEST(EffectPackageTest, LoadDuplicateParameterIdFails) {
  TempPackageDir package("duplicate_param");
  write_minimal_shader_package(
      package.root,
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.test\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Test\",\n"
      "  \"parameterGroups\": [\n"
      "    {\n"
      "      \"label\": \"Main\",\n"
      "      \"parameters\": [\n"
      "        {\"id\":\"amount\",\"type\":\"float\",\"label\":\"Amount\",\"default\":1.0},\n"
      "        {\"id\":\"amount\",\"type\":\"float\",\"label\":\"Amount 2\",\"default\":2.0}\n"
      "      ]\n"
      "    }\n"
      "  ],\n"
      "  \"programs\": {\"main\": {\"fragment\": \"shaders/main.frag\"}},\n"
      "  \"implementation\": {\"operations\": [\n"
      "    {\"id\":\"main\",\"op\":\"draw\",\"program\":\"main\",\"samples\":{\"source\":\"input\"},\"output\":\"output\"}\n"
      "  ]}\n"
      "}\n");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".id", "duplicate parameter id"));
}

TEST(EffectPackageTest, LoadPathEscapeFails) {
  TempPackageDir package("path_escape");
  write_text(
      package.root / "effect.json",
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.test\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Test\",\n"
      "  \"parameterGroups\": [],\n"
      "  \"programs\": {\"main\": {\"fragment\": \"../escape.frag\"}},\n"
      "  \"implementation\": {\"operations\": [\n"
      "    {\"id\":\"main\",\"op\":\"draw\",\"program\":\"main\",\"samples\":{\"source\":\"input\"},\"output\":\"output\"}\n"
      "  ]}\n"
      "}\n");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".fragment", "escapes the package root"));
}

TEST(EffectPackageTest, LoadIncludeCycleFails) {
  const animationapp_test::ScopedSourceAssetsPath assets_path;
  TempPackageDir package("include_cycle");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"samples\":{\"source\":\"input\"},"
          "\"output\":\"output\""
          "}]"),
      "#include \"include/a.glsl\"\nvoid app_main() {}\n");
  write_text(package.root / "include" / "a.glsl", "#include \"include/b.glsl\"\n");
  write_text(package.root / "include" / "b.glsl", "#include \"include/a.glsl\"\n");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".fragment", "include cycle detected"));
}

TEST(EffectPackageTest, LoadMissingShaderFileFails) {
  TempPackageDir package("missing_shader");
  write_text(
      package.root / "effect.json",
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"samples\":{\"source\":\"input\"},"
          "\"output\":\"output\""
          "}]"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".fragment", "file does not exist"));
}

TEST(EffectPackageTest, LoadEnumDefaultMismatchFails) {
  TempPackageDir package("enum_default");
  write_minimal_shader_package(
      package.root,
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.test\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Test\",\n"
      "  \"parameterGroups\": [\n"
      "    {\n"
      "      \"label\": \"Main\",\n"
      "      \"parameters\": [\n"
      "        {\n"
      "          \"id\": \"mode\",\n"
      "          \"type\": \"enum\",\n"
      "          \"label\": \"Mode\",\n"
      "          \"default\": \"missing\",\n"
      "          \"choices\": [{\"label\":\"A\",\"value\":\"a\"}]\n"
      "        }\n"
      "      ]\n"
      "    }\n"
      "  ],\n"
      "  \"programs\": {\"main\": {\"fragment\": \"shaders/main.frag\"}},\n"
      "  \"implementation\": {\"operations\": [\n"
      "    {\"id\":\"main\",\"op\":\"draw\",\"program\":\"main\",\"samples\":{\"source\":\"input\"},\"output\":\"output\"}\n"
      "  ]}\n"
      "}\n");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(
      has_diagnostic(diagnostics, "default", "does not match any enum choice"));
}

TEST(EffectPackageTest, LoadUnknownParamRefFails) {
  TempPackageDir package("unknown_param_ref");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "["
          "  {"
          "    \"id\":\"blur\","
          "    \"op\":\"draw\","
          "    \"program\":\"main\","
          "    \"samples\":{\"source\":\"input\"},"
          "    \"settings\":{\"radius\":\"$missing\"},"
          "    \"output\":\"output\""
          "  }"
          "]"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(
      has_diagnostic(diagnostics, ".settings.radius", "unknown parameter"));
}

TEST(EffectPackageTest, LoadUnknownAssetRefFails) {
  TempPackageDir package("unknown_asset_ref");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"samples\":{\"source\":\"input\",\"grunge\":\"asset.nope\"},"
          "\"output\":\"output\""
          "}]"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".samples.grunge", "unknown image"));
}

TEST(EffectPackageTest, LoadUnknownScratchRefFails) {
  TempPackageDir package("unknown_scratch_ref");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"samples\":{\"source\":\"scratch.nope\"},"
          "\"output\":\"output\""
          "}]"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".samples.source", "unknown image"));
}

TEST(EffectPackageTest, LoadUnknownOperationRefFails) {
  TempPackageDir package("unknown_operation");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"builtin.unknown\","
          "\"samples\":{\"source\":\"input\"},"
          "\"output\":\"output\""
          "}]"));
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".op", "unsupported operation"));
}

TEST(EffectPackageTest, LoadUniformNameCollisionFails) {
  TempPackageDir package("uniform_collision");
  write_minimal_shader_package(
      package.root,
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.test\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Test\",\n"
      "  \"parameterGroups\": [\n"
      "    {\n"
      "      \"label\": \"Main\",\n"
      "      \"parameters\": [\n"
      "        {\"id\":\"a.b\",\"type\":\"float\",\"label\":\"A\",\"default\":1.0},\n"
      "        {\"id\":\"a_b\",\"type\":\"float\",\"label\":\"B\",\"default\":2.0}\n"
      "      ]\n"
      "    }\n"
      "  ],\n"
      "  \"programs\": {\"main\": {\"fragment\": \"shaders/main.frag\"}},\n"
      "  \"implementation\": {\"operations\": [\n"
      "    {\"id\":\"main\",\"op\":\"draw\",\"program\":\"main\",\"samples\":{\"source\":\"input\"},\"output\":\"output\"}\n"
      "  ]}\n"
      "}\n");
  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(diagnostics, ".uniform", "uniform name collision"));
}

TEST(EffectPackageTest, LoadOperationConditionSpecializationAndBuiltinGrid) {
  TempPackageDir package("operation_features");
  write_minimal_shader_package(
      package.root,
      "{\n"
      "  \"schemaVersion\": 1,\n"
      "  \"id\": \"app.effects.test\",\n"
      "  \"version\": \"1.0.0\",\n"
      "  \"name\": \"Test\",\n"
      "  \"parameterGroups\": [\n"
      "    {\n"
      "      \"label\": \"Main\",\n"
      "      \"parameters\": [\n"
      "        {\"id\":\"enabled\",\"type\":\"bool\",\"label\":\"Enabled\",\"default\":true},\n"
      "        {\"id\":\"taps\",\"type\":\"int\",\"label\":\"Taps\",\"default\":8}\n"
      "      ]\n"
      "    }\n"
      "  ],\n"
      "  \"programs\": {\"main\": {\"fragment\": \"shaders/main.frag\"}},\n"
      "  \"implementation\": {\"operations\": [\n"
      "    {\n"
      "      \"id\":\"main\",\n"
      "      \"op\":\"draw\",\n"
      "      \"program\":\"main\",\n"
      "      \"enabledWhen\":{\"param\":\"enabled\",\"eq\":true},\n"
      "      \"geometry\":\"builtin.grid\",\n"
      "      \"geometrySettings\":{\"columns\":4,\"rows\":3},\n"
      "      \"specialization\":{\"APP_TAPS\":\"$taps\"},\n"
      "      \"samples\":{\"source\":\"input\"},\n"
      "      \"output\":\"output\"\n"
      "    }\n"
      "  ]}\n"
      "}\n");

  const auto result = AnimationAPP::load_package_from_directory(package.root);
  ASSERT_TRUE(std::holds_alternative<AnimationAPP::EffectPackage>(result));
  const AnimationAPP::EffectPackage& loaded =
      std::get<AnimationAPP::EffectPackage>(result);
  ASSERT_EQ(loaded.implementation.operations.size(), 1u);
  const AnimationAPP::EffectOperation& operation =
      loaded.implementation.operations.front();
  ASSERT_TRUE(operation.enabled_when.has_value());
  EXPECT_EQ(operation.geometry, "builtin.grid");
  EXPECT_EQ(
      std::get<std::int32_t>(operation.geometry_settings.at("columns")),
      4);
  EXPECT_EQ(std::get<std::int32_t>(operation.geometry_settings.at("rows")), 3);
  ASSERT_EQ(operation.specialization.size(), 1u);
  const auto* parameter_ref = std::get_if<AnimationAPP::EffectParameterReference>(
      &operation.specialization.at("APP_TAPS"));
  ASSERT_NE(parameter_ref, nullptr);
  EXPECT_EQ(parameter_ref->parameter_id, "taps");
}

TEST(EffectPackageTest, LoadBuiltinGridRejectsNonIntegerGeometrySetting) {
  TempPackageDir package("grid_bad_setting");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"main\","
          "\"op\":\"draw\","
          "\"program\":\"main\","
          "\"geometry\":\"builtin.grid\","
          "\"geometrySettings\":{\"columns\":1.5},"
          "\"samples\":{\"source\":\"input\"},"
          "\"output\":\"output\""
          "}]"));

  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(
      diagnostics,
      ".geometrySettings.columns",
      "positive integers"));
}

TEST(EffectPackageTest, LoadCopyOperationWithoutSourceSampleFails) {
  TempPackageDir package("copy_missing_source");
  write_minimal_shader_package(
      package.root,
      minimal_manifest_with_operations(
          "[{"
          "\"id\":\"copy\","
          "\"op\":\"copy\","
          "\"samples\":{\"mask\":\"input\"},"
          "\"output\":\"output\""
          "}]"));

  const auto diagnostics =
      expect_failure(AnimationAPP::load_package_from_directory(package.root));
  EXPECT_TRUE(has_diagnostic(
      diagnostics,
      ".samples",
      "require samples.source"));
}


