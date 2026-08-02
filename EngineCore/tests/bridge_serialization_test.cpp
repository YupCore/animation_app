#include "brush_engine/brush.h"
#include "engine_api.h"

#include <gtest/gtest.h>
#include <serializer.h>
#include <array>
#include <cstring>
#include <type_traits>
#include <utility>

using AnimationAPP::AccumulationMode;
using AnimationAPP::AirbrushSettings;
using AnimationAPP::BlendMode;
using AnimationAPP::BrushSettings;
using AnimationAPP::BrushTipColorMode;
using AnimationAPP::BrushType;
using AnimationAPP::DabShape;
using AnimationAPP::InputSource;
using AnimationAPP::MaskingBrushSettings;
using AnimationAPP::ParameterSettings;
using AnimationAPP::RotationMode;
using AnimationAPP::SmudgeMode;

namespace {

template <typename TValue>
bool Encode(const TValue& value,
            std::vector<std::uint8_t>& out_payload,
            std::string* error) {
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_payload.assign(buffer.begin(), buffer.end());
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

template <typename TValue>
bool Decode(const std::uint8_t* payload,
            std::size_t payload_size,
            TValue& out_value,
            std::string* error) {
    try {
        const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
        zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
        archive(out_value);
        if (archive.offset() != payload_size) {
            if (error) {
                *error = "payload has trailing bytes";
            }
            return false;
        }
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

template <typename T, typename = void>
struct HasBrushTextureField : std::false_type {};

template <typename T>
struct HasBrushTextureField<
    T,
    std::void_t<decltype(std::declval<T&>().brushTexture)>> : std::true_type {};

template <typename T, typename = void>
struct HasBrushTextureArrayField : std::false_type {};

template <typename T>
struct HasBrushTextureArrayField<
    T,
    std::void_t<decltype(std::declval<T&>().brushTextureArray)>> : std::true_type {};

template <typename T, typename = void>
struct HasMaskTextureField : std::false_type {};

template <typename T>
struct HasMaskTextureField<
    T,
    std::void_t<decltype(std::declval<T&>().maskTexture)>> : std::true_type {};

template <typename T, typename = void>
struct HasMaskTextureArrayField : std::false_type {};

template <typename T>
struct HasMaskTextureArrayField<
    T,
    std::void_t<decltype(std::declval<T&>().maskTextureArray)>> : std::true_type {};

} // namespace

TEST(BridgeSerializationTest, BrushSettingsRoundTripUsesExplicitFieldSet) {
    EXPECT_EQ(static_cast<int>(BrushType::Standard), 0);
    EXPECT_EQ(static_cast<int>(BrushType::Texture), 1);
    EXPECT_EQ(static_cast<int>(BrushType::Smudge), 2);
    EXPECT_EQ(static_cast<int>(BrushType::Blur), 3);
    EXPECT_EQ(static_cast<int>(BrushType::Eraser), 4);
    EXPECT_EQ(static_cast<int>(BrushTipColorMode::BrushColor), 0);
    EXPECT_EQ(static_cast<int>(BrushTipColorMode::SourceImage), 1);
    EXPECT_EQ(static_cast<int>(SmudgeMode::Smear), 0);
    EXPECT_EQ(static_cast<int>(SmudgeMode::Blender), 2);
    EXPECT_EQ(static_cast<int>(SmudgeMode::KritaSmear), 3);
    EXPECT_EQ(static_cast<int>(SmudgeMode::KritaDull), 4);
    EXPECT_EQ(static_cast<int>(AccumulationMode::Normal), 0);
    EXPECT_EQ(static_cast<int>(AccumulationMode::SmoothAdditive), 1);
    EXPECT_EQ(static_cast<int>(AccumulationMode::SweptSoftMask), 2);

    BrushSettings source;
    source.name = "RoundTrip";
    source.blendMode = BlendMode::Overlay;
    source.type = BrushType::Smudge;
    source.textureScale = 1.75f;
    source.brushTipURI = "assets://brush_resources/graphite_grain.gih";
    source.maskURI = "assets://brush_resources/mask.png";
    source.tipColorMode = BrushTipColorMode::SourceImage;
    source.size = ParameterSettings(42.5f, InputSource::Pressure);
    source.size.minFactor = 0.25f;
    source.size.curve.clear();
    source.size.curve.addPoint(0.0f, 0.0f);
    source.size.curve.addPoint(0.5f, 0.75f);
    source.size.curve.addPoint(1.0f, 1.0f);
    source.opacity = ParameterSettings(0.8f, InputSource::Constant);
    source.rotationMode = RotationMode::Ascension;
    source.rotationSmoothingSeconds = 0.12f;
    source.dabShape = DabShape::Superellipse;
    source.hfade = 0.7f;
    source.vfade = 0.8f;
    source.density = 0.9f;
    source.randomness = 0.15f;
    source.superellipsePower = 3.0f;
    source.spikeCount = 7.0f;
    source.spikeDepth = 0.35f;
    source.dabsPerBasicRadius = 2.5f;
    source.dabsPerActualRadius = 1.25f;
    source.dabsPerSecond = 8.0f;
    source.accumulationMode = AccumulationMode::SweptSoftMask;
    source.airbrush = AirbrushSettings{};
    source.airbrush.enabled = true;
    source.airbrush.rate = 37.0f;
    source.airbrush.ignoreSpacing = true;
    source.maskingBrush.enabled = true;
    source.maskingBrush.useMasterSize = false;
    source.maskingBrush.pressureRotation = true;
    source.smudge.mode = SmudgeMode::KritaDull;
    source.smudge.pickup = ParameterSettings(0.8f, InputSource::Pressure);
    source.smudge.length = ParameterSettings(0.45f, InputSource::Pressure);
    source.smudge.radius = ParameterSettings(0.35f, InputSource::Constant);
    source.smudge.colorBlend = ParameterSettings(0.9f, InputSource::Constant);
    source.blur.strength = ParameterSettings(0.75f, InputSource::Pressure);
    source.blur.radius = ParameterSettings(0.5f, InputSource::Speed);
    source.color = {0.2f, 0.4f, 0.6f, 0.9f};
    source.smoothing = 0.33f;
    source.sizeFade.forceFadeOut = true;

    std::vector<std::uint8_t> payload;
    std::string error;
    ASSERT_TRUE(Encode(source, payload, &error)) << error;
    ASSERT_FALSE(payload.empty());

    BrushSettings decoded;
    ASSERT_TRUE(Decode(payload.data(), payload.size(), decoded, &error))
        << error;

    EXPECT_EQ(decoded.name, source.name);
    EXPECT_EQ(decoded.blendMode, source.blendMode);
    EXPECT_EQ(decoded.type, source.type);
    EXPECT_EQ(decoded.brushTipURI, source.brushTipURI);
    EXPECT_EQ(decoded.maskURI, source.maskURI);
    EXPECT_EQ(decoded.tipColorMode, source.tipColorMode);
    EXPECT_FLOAT_EQ(decoded.textureScale, source.textureScale);
    EXPECT_FLOAT_EQ(decoded.size.baseValue, source.size.baseValue);
    EXPECT_EQ(decoded.size.source, source.size.source);
    EXPECT_FLOAT_EQ(decoded.size.minFactor, source.size.minFactor);
    EXPECT_EQ(decoded.size.curve.getPoints().size(), 3u);
    EXPECT_EQ(decoded.rotationMode, source.rotationMode);
    EXPECT_EQ(decoded.dabShape, source.dabShape);
    EXPECT_FLOAT_EQ(decoded.hfade, source.hfade);
    EXPECT_FLOAT_EQ(decoded.vfade, source.vfade);
    EXPECT_FLOAT_EQ(decoded.density, source.density);
    EXPECT_FLOAT_EQ(decoded.randomness, source.randomness);
    EXPECT_FLOAT_EQ(decoded.superellipsePower, source.superellipsePower);
    EXPECT_FLOAT_EQ(decoded.spikeCount, source.spikeCount);
    EXPECT_FLOAT_EQ(decoded.spikeDepth, source.spikeDepth);
    EXPECT_FLOAT_EQ(decoded.dabsPerBasicRadius, source.dabsPerBasicRadius);
    EXPECT_FLOAT_EQ(decoded.dabsPerActualRadius, source.dabsPerActualRadius);
    EXPECT_FLOAT_EQ(decoded.dabsPerSecond, source.dabsPerSecond);
    EXPECT_FLOAT_EQ(decoded.rotationSmoothingSeconds, source.rotationSmoothingSeconds);
    EXPECT_EQ(decoded.accumulationMode, source.accumulationMode);
    EXPECT_TRUE(decoded.airbrush.enabled);
    EXPECT_FLOAT_EQ(decoded.airbrush.rate, 37.0f);
    EXPECT_TRUE(decoded.airbrush.ignoreSpacing);
    EXPECT_TRUE(decoded.maskingBrush.enabled);
    EXPECT_FALSE(decoded.maskingBrush.useMasterSize);
    EXPECT_TRUE(decoded.maskingBrush.pressureRotation);
    EXPECT_EQ(decoded.smudge.mode, source.smudge.mode);
    EXPECT_FLOAT_EQ(decoded.smudge.pickup.baseValue, source.smudge.pickup.baseValue);
    EXPECT_FLOAT_EQ(decoded.smudge.length.baseValue, source.smudge.length.baseValue);
    EXPECT_FLOAT_EQ(decoded.smudge.radius.baseValue, source.smudge.radius.baseValue);
    EXPECT_FLOAT_EQ(decoded.smudge.colorBlend.baseValue, source.smudge.colorBlend.baseValue);
    EXPECT_FLOAT_EQ(decoded.blur.strength.baseValue, source.blur.strength.baseValue);
    EXPECT_EQ(decoded.blur.strength.source, source.blur.strength.source);
    EXPECT_FLOAT_EQ(decoded.blur.radius.baseValue, source.blur.radius.baseValue);
    EXPECT_EQ(decoded.blur.radius.source, source.blur.radius.source);
    EXPECT_FLOAT_EQ(decoded.color.x, source.color.x);
    EXPECT_FLOAT_EQ(decoded.color.y, source.color.y);
    EXPECT_FLOAT_EQ(decoded.color.z, source.color.z);
    EXPECT_FLOAT_EQ(decoded.color.w, source.color.w);
    EXPECT_FLOAT_EQ(decoded.smoothing, source.smoothing);
    EXPECT_TRUE(decoded.sizeFade.forceFadeOut);
}

TEST(BridgeSerializationTest, BrushSettingsContainOnlyDurableDataFields) {
    EXPECT_FALSE((HasBrushTextureField<BrushSettings>::value));
    EXPECT_FALSE((HasBrushTextureArrayField<BrushSettings>::value));
    EXPECT_FALSE((HasMaskTextureField<MaskingBrushSettings>::value));
    EXPECT_FALSE((HasMaskTextureArrayField<MaskingBrushSettings>::value));
}

TEST(BridgeSerializationTest, BrushSettingsPayloadMatchesDartWriteToByteOrder) {
    // Regression for the permanent-black-brush bug. The Dart side
    // (lib/shared/engine/brush_settings/brush_settings.dart BrushSettings.writeTo)
    // emits fields in this order: ... precision, color, smoothing, sizeFade,
    // opacityFade, fill. The native BrushSettings::serialize must read/write
    // fields in the same byte order so the brush color survives the
    // Dart -> native round-trip.
    //
    // Previously the native serializer read `fill` BEFORE `color`, so on
    // decode the 16-byte color block landed in `fill` (5 bytes consumed,
    // garbage trailing bytes) and the next 16 bytes landed in `color`. The
    // `smoothing` slot defaulted to 0, so decoded.color.x/y/z typically read
    // as 0 and the brush painted permanently black regardless of swatch.
    //
    // The native round-trip test above cannot catch this bug because both
    // encode and decode use the same broken order. This test pins the wire
    // order to match Dart: the color block must occupy the 16 bytes
    // immediately before the trailing 35 bytes
    // (smoothing + sizeFade + opacityFade + fill).
    BrushSettings source;
    source.color = {0.25f, 0.5f, 0.75f, 0.875f};
    source.smoothing = 0.33f;

    std::vector<std::uint8_t> payload;
    std::string error;
    ASSERT_TRUE(Encode(source, payload, &error)) << error;

    // Trailing layout after the fix:
    //   color (16) + smoothing (4) + sizeFade (13) + opacityFade (13) + fill (5)
    // = 51 bytes. FadeSettings = 3 f32 + 1 u8 = 13 bytes. FillSettings =
    // 1 f32 + 1 u8 = 5 bytes.
    constexpr std::size_t kSmoothingBytes = 4;
    constexpr std::size_t kFadeBytes = 13;
    constexpr std::size_t kFillBytes = 5;
    constexpr std::size_t kColorBytes = 16;
    constexpr std::size_t kTrailingBytes =
        kColorBytes + kSmoothingBytes + 2 * kFadeBytes + kFillBytes;
    ASSERT_GE(payload.size(), kTrailingBytes);

    // The color block must sit at the start of the trailing region.
    const std::uint8_t* trailing = payload.data() + payload.size() - kTrailingBytes;
    std::array<std::uint8_t, kColorBytes> expected_color_bytes{};
    std::memcpy(&expected_color_bytes[0], &source.color.x, 4);
    std::memcpy(&expected_color_bytes[4], &source.color.y, 4);
    std::memcpy(&expected_color_bytes[8], &source.color.z, 4);
    std::memcpy(&expected_color_bytes[12], &source.color.w, 4);
    EXPECT_EQ(std::memcmp(trailing, expected_color_bytes.data(), kColorBytes), 0)
        << "color block is not at the position Dart writeTo expects "
           "(just before smoothing/sizeFade/opacityFade/fill). "
           "This is the permanent-black-brush byte-order bug.";

    // And the field after color must be smoothing (a f32 in little-endian
    // matching source.smoothing).
    std::array<std::uint8_t, kSmoothingBytes> expected_smoothing{};
    std::memcpy(&expected_smoothing[0], &source.smoothing, 4);
    EXPECT_EQ(std::memcmp(trailing + kColorBytes, expected_smoothing.data(), kSmoothingBytes), 0)
        << "smoothing is not immediately after color in the payload.";
}

TEST(BridgeSerializationTest, DecodeFailsOnTruncatedPayload) {
    BrushSettings source;
    source.name = "Truncate";

    std::vector<std::uint8_t> payload;
    std::string error;
    ASSERT_TRUE(Encode(source, payload, &error)) << error;
    ASSERT_GT(payload.size(), 4u);

    BrushSettings decoded;
    ASSERT_FALSE(
        Decode(payload.data(), payload.size() - 4, decoded, &error));
    EXPECT_FALSE(error.empty());
}

TEST(BridgeSerializationTest, DecodeFailsOnTrailingPayloadBytes) {
    BrushSettings source;
    source.name = "Trailing";

    std::vector<std::uint8_t> payload;
    std::string error;
    ASSERT_TRUE(Encode(source, payload, &error)) << error;
    payload.push_back(0xAB);

    BrushSettings decoded;
    ASSERT_FALSE(Decode(payload.data(), payload.size(), decoded, &error));
    EXPECT_NE(error.find("trailing"), std::string::npos);
}

TEST(BridgeSerializationTest, ProjectCreateParamsExposeSizeAndVersionFields) {
    const EngineCompositionSettingsParams params =
        engine_composition_settings_params_defaults_v1();
    EXPECT_EQ(params.struct_size, sizeof(EngineCompositionSettingsParams));
    EXPECT_EQ(params.version, ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1);
    EXPECT_GT(params.width, 0u);
    EXPECT_GT(params.height, 0u);
}
