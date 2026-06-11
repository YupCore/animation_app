#pragma once

#include "io/media/hardware_caps_types.h"

#include <string>
#include <vector>

// Static-pass capability scan plus JSON serialization for the hardware
// capabilities snapshot. The static pass is non-destructive: it only
// looks up codecs and hardware configs; it never opens a device or
// reads a frame. Each `DecodeCapability` / `EncodeCapability` leaves
// `supported` as `std::nullopt` and `last_successful_stage` set to the
// furthest stage the static pass reached. Phase 3 fills in the
// verdict.

namespace AnimationAPP::media {

// Decode matrix coverage: at least one row per (codec_id, backend)
// combination called out in docs/ffmpeg_prober_guidance.md §2:
//   H.264 × D3D11VA, CUDA, QSV, DXVA2
//   HEVC 8-bit × D3D11VA, CUDA, QSV, DXVA2
//   HEVC 10-bit × D3D11VA, CUDA, QSV, DXVA2
//   VP8 × D3D11VA, CUDA
//   VP9 profile 0 × D3D11VA, CUDA, QSV
//   VP9 profile 2 × D3D11VA, CUDA
//   AV1 8-bit × D3D11VA, CUDA, QSV
//   AV1 10-bit × D3D11VA, CUDA
std::vector<DecodeCapability> run_decode_static_pass();

// Encode candidate list per docs/ffmpeg_prober_guidance.md §4.
//   h264_nvenc, h264_qsv, h264_amf, h264_mf, libopenh264
//   hevc_nvenc, hevc_qsv, hevc_amf, hevc_mf
//   av1_nvenc, av1_qsv, av1_amf, libsvtav1, libaom-av1
//   vp8_mf, libvpx
//   vp9_qsv, libvpx-vp9
// `chosen_pix_fmt` is the first entry of the candidate's preferred
// format list. Phase 3 verifies that the encoder actually accepts it.
std::vector<EncodeCapability> run_encode_static_pass();

}  // namespace AnimationAPP::media
