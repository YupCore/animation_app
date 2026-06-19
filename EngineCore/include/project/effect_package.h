#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <glm.hpp>
#include <nlohmann/json.hpp>

namespace AnimationAPP {

enum class EffectScratchFormat : std::uint8_t {
  Rgba8 = 0u,
  Rgba16f = 1u,
  R8 = 2u,
  R16f = 3u,
};

enum class EffectParameterType : std::uint8_t {
  Float = 0u,
  Int = 1u,
  Bool = 2u,
  Enum = 3u,
  Color = 4u,
  Vec2 = 5u,
  Angle = 6u,
  Percent = 7u,
};

enum class EffectConditionKind : std::uint8_t {
  Eq = 0u,
  Neq = 1u,
  In = 2u,
  NotIn = 3u,
  Gt = 4u,
  Gte = 5u,
  Lt = 6u,
  Lte = 7u,
  All = 8u,
  Any = 9u,
};

struct EffectEnumValue {
  std::int32_t value = 0;
};

struct EffectPercentValue {
  float value = 0.0f;
};

using EffectParameterValue = std::variant<
    bool,
    std::int32_t,
    float,
    std::string,
    glm::vec2,
    glm::vec4,
    EffectEnumValue,
    EffectPercentValue>;

struct EffectParameterReference {
  std::string parameter_id;
};

using EffectSettingValue = std::variant<
    bool,
    std::int32_t,
    float,
    std::string,
    glm::vec2,
    glm::vec4,
    EffectParameterReference>;

using EffectSpecializationValue = std::variant<
    bool,
    std::int32_t,
    float,
    EffectParameterReference>;

using EffectConditionValue =
    std::variant<bool, std::int32_t, float, std::string>;

struct EffectCondition {
  EffectConditionKind kind = EffectConditionKind::Eq;
  std::string param_id;
  std::vector<EffectConditionValue> values;
  std::vector<EffectCondition> children;
};

struct EffectEnumChoice {
  std::string label;
  std::string value;
};

struct EffectParameter {
  std::string id;
  EffectParameterType type = EffectParameterType::Float;
  std::string label;
  EffectParameterValue default_value = 0.0f;
  std::optional<float> min;
  std::optional<float> max;
  std::optional<float> step;
  std::vector<EffectEnumChoice> choices;
  bool animatable = true;
  std::string uniform;
  std::optional<EffectCondition> enabled_when;
};

struct EffectParameterGroup {
  std::optional<std::string> id;
  std::string label;
  std::vector<EffectParameter> parameters;
};

struct EffectAsset {
  std::string id;
  std::string type = "texture2d";
  std::filesystem::path file;
  std::string color_space = "linear";
  std::string wrap = "clamp";
  std::string filter = "linear";
  bool mipmaps = false;
};

struct EffectMesh {
  std::string id;
  std::filesystem::path file;
  std::vector<glm::vec2> positions;
  std::vector<glm::vec2> uv0;
  std::vector<std::uint32_t> indices;
};

struct EffectScratchBuffer {
  std::string id;
  EffectScratchFormat format = EffectScratchFormat::Rgba16f;
  float scale = 1.0f;
  std::string clear = "transparent";
};

struct EffectProgram {
  std::optional<std::filesystem::path> vertex;
  std::filesystem::path fragment;
};

struct EffectOperation {
  std::string id;
  std::string op;
  std::optional<std::string> program;
  std::optional<EffectCondition> enabled_when;
  std::string geometry = "builtin.fullscreen";
  std::map<std::string, EffectSettingValue, std::less<>> geometry_settings;
  std::map<std::string, std::string, std::less<>> samples;
  std::map<std::string, EffectSpecializationValue, std::less<>> specialization;
  std::map<std::string, EffectSettingValue, std::less<>> settings;
  std::string blend = "overwrite";
  std::string clear = "none";
  std::string output;
};

struct EffectImplementation {
  std::vector<EffectOperation> operations;
};

struct EffectDiagnostic {
  std::filesystem::path package_path;
  std::string effect_id;
  std::string category;
  std::string field_path;
  std::string message;
};

struct EffectPackage {
  std::int32_t schema_version = 0;
  std::string id;
  std::string version;
  std::string name;
  std::optional<std::string> description;
  std::optional<std::string> category;
  std::vector<std::string> tags;
  std::filesystem::path thumbnail;
  float bounds_expansion_px = 0.0f;
  bool time_dependent = false;
  std::vector<EffectParameterGroup> parameter_groups;
  std::vector<EffectAsset> assets;
  std::vector<EffectMesh> meshes;
  std::vector<EffectScratchBuffer> scratch_buffers;
  std::map<std::string, EffectProgram, std::less<>> programs;
  EffectImplementation implementation;
  std::filesystem::path package_root;
  std::string last_known_package_hash;

  [[nodiscard]] static EffectPackage from_json(const nlohmann::json& json);
};

[[nodiscard]] std::string to_string(EffectScratchFormat format);
[[nodiscard]] bool from_string(
    std::string_view text,
    EffectScratchFormat* out_format);
[[nodiscard]] std::string to_string(EffectParameterType type);
[[nodiscard]] bool from_string(
    std::string_view text,
    EffectParameterType* out_type);
[[nodiscard]] std::string to_string(EffectConditionKind kind);
[[nodiscard]] bool from_string(
    std::string_view text,
    EffectConditionKind* out_kind);
[[nodiscard]] std::string make_effect_uniform_name(std::string_view id);
[[nodiscard]] std::string make_effect_setting_uniform_name(std::string_view id);
[[nodiscard]] bool is_valid_effect_identifier(std::string_view text);
[[nodiscard]] bool is_valid_glsl_identifier(std::string_view text);
[[nodiscard]] bool is_numeric_effect_parameter_type(EffectParameterType type);
[[nodiscard]] bool is_numeric_condition_kind(EffectConditionKind kind);

void to_json(nlohmann::json& json, const EffectEnumValue& value);
void from_json(const nlohmann::json& json, EffectEnumValue& value);
void to_json(nlohmann::json& json, const EffectPercentValue& value);
void from_json(const nlohmann::json& json, EffectPercentValue& value);
void to_json(nlohmann::json& json, const EffectParameterReference& ref);
void from_json(const nlohmann::json& json, EffectParameterReference& ref);
void to_json(nlohmann::json& json, const EffectCondition& condition);
void from_json(const nlohmann::json& json, EffectCondition& condition);
void to_json(nlohmann::json& json, const EffectEnumChoice& choice);
void from_json(const nlohmann::json& json, EffectEnumChoice& choice);
void to_json(nlohmann::json& json, const EffectParameter& parameter);
void from_json(const nlohmann::json& json, EffectParameter& parameter);
void to_json(nlohmann::json& json, const EffectParameterGroup& group);
void from_json(const nlohmann::json& json, EffectParameterGroup& group);
void to_json(nlohmann::json& json, const EffectAsset& asset);
void from_json(const nlohmann::json& json, EffectAsset& asset);
void to_json(nlohmann::json& json, const EffectMesh& mesh);
void from_json(const nlohmann::json& json, EffectMesh& mesh);
void to_json(nlohmann::json& json, const EffectScratchBuffer& scratch);
void from_json(const nlohmann::json& json, EffectScratchBuffer& scratch);
void to_json(nlohmann::json& json, const EffectProgram& program);
void from_json(const nlohmann::json& json, EffectProgram& program);
void to_json(nlohmann::json& json, const EffectOperation& operation);
void from_json(const nlohmann::json& json, EffectOperation& operation);
void to_json(nlohmann::json& json, const EffectImplementation& implementation);
void from_json(
    const nlohmann::json& json,
    EffectImplementation& implementation);
void to_json(nlohmann::json& json, const EffectDiagnostic& diagnostic);
void from_json(const nlohmann::json& json, EffectDiagnostic& diagnostic);
void to_json(nlohmann::json& json, const EffectPackage& package);
void from_json(const nlohmann::json& json, EffectPackage& package);

}  // namespace AnimationAPP
