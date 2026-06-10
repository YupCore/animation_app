Yes, your design is the right direction. But the correct mental model is:

**static checks only eliminate impossible candidates; dynamic frame tests are the source of truth.**

A hardware encoder/decoder can appear in FFmpeg and still fail because of GPU generation, driver version, OS path, pixel format, bit depth, resolution, profile, broken driver, missing runtime DLL, or FFmpeg wrapper limitations.

## 1. Recommended prober pipeline

Use a three-stage probe:

```text
Stage 1: FFmpeg build capability
  ↓
Stage 2: hardware device creation / adapter identity
  ↓
Stage 3: real decode / encode frame test
```

### Static FFmpeg checks

For each candidate, check:

```cpp
avcodec_find_decoder(...)
avcodec_find_decoder_by_name(...)
avcodec_find_encoder_by_name(...)
av_hwdevice_iterate_types(...)
avcodec_get_hw_config(...)
avcodec_get_supported_config(...)
```

`avcodec_get_hw_config()` is the main static API for checking whether a codec advertises hardware configurations; FFmpeg documents that it returns indexed hardware configuration descriptors and returns `NULL` when none are available. ([FFmpeg][1])

For decode, look for:

```cpp
config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX
config->device_type == wanted_device_type
```

FFmpeg documents that `AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX` means the codec supports that format through `AVCodecContext.hw_device_ctx`, which must be set before `avcodec_open2()`. ([FFmpeg][1])

For encode, check the encoder exists, then inspect supported pixel formats using:

```cpp
avcodec_get_supported_config(
    ctx,
    encoder,
    AV_CODEC_CONFIG_PIX_FORMAT,
    0,
    reinterpret_cast<const void**>(&pix_fmts),
    &num_pix_fmts);
```

FFmpeg added `avcodec_get_supported_config()` to retrieve supported values for configuration types, including pixel formats. ([FFmpeg][2])

Do **not** stop here. These checks only mean “worth testing.”

---

## 2. Hardware device creation

For every backend you care about, attempt:

```cpp
AVBufferRef* device = nullptr;

int ret = av_hwdevice_ctx_create(
    &device,
    device_type,
    device_name_or_index,
    nullptr,
    0);
```

FFmpeg documents `av_hwdevice_ctx_create()` as opening a device of a specified hardware type and creating an `AVHWDeviceContext`. ([FFmpeg][3])

Candidate device types on your Windows build:

```cpp
AV_HWDEVICE_TYPE_D3D11VA
AV_HWDEVICE_TYPE_DXVA2
AV_HWDEVICE_TYPE_CUDA
AV_HWDEVICE_TYPE_QSV
AV_HWDEVICE_TYPE_VULKAN
```

For your app, likely priority:

```text
Decode:
  1. cuda / nvdec, when NVIDIA
  2. d3d11va, generic Windows path
  3. qsv, Intel-specific
  4. dxva2, legacy fallback
  5. software

Encode:
  1. nvenc, if NVIDIA
  2. qsv, if Intel
  3. amf, if AMD
  4. mediafoundation, if you want generic Windows fallback
  5. software
```

NVIDIA’s current Video Codec SDK page says NVENC supports H.264, HEVC, and AV1 encoding, and NVDEC supports MPEG-2, VC-1, H.264, HEVC, VP8, VP9, and AV1 decoding, but it also points users to the GPU support matrix because exact support is hardware-dependent. ([NVIDIA Developer][4])

---

## 3. Decode prober design

For every pair:

```text
(codec, backend)
```

Example matrix:

```text
H.264 + d3d11va
H.264 + cuda
H.264 + qsv

HEVC Main 8 + d3d11va
HEVC Main 10 + d3d11va
HEVC Main 8 + cuda
HEVC Main 10 + cuda
HEVC Main 8 + qsv
HEVC Main 10 + qsv

VP8 + cuda
VP8 + d3d11va   // test, do not assume
VP9 Profile 0 + cuda
VP9 Profile 0 + d3d11va
VP9 Profile 2 / 10-bit + d3d11va/cuda if you care

AV1 Main 8 + cuda/d3d11va/qsv
AV1 Main 10 + cuda/d3d11va/qsv if you care
```

Use tiny checked-in test videos, not generated at runtime.

Recommended asset set:

```text
probe_h264_8bit_420.mp4
probe_hevc_main_8bit_420.mp4
probe_hevc_main10_10bit_420.mp4
probe_vp8_8bit_420.webm
probe_vp9_profile0_8bit_420.webm
probe_vp9_profile2_10bit_420.webm
probe_av1_main_8bit_420.mkv
probe_av1_main10_10bit_420.mkv
```

Use 320×180 or 256×144, 2 seconds, 30 fps. Keep them deterministic and version/hash them.

### Decode success condition

Do not count “decoded frame received” as hardware success.

Count success only if:

```cpp
frame->format == expected_hw_pix_fmt
```

Examples:

```text
D3D11VA → AV_PIX_FMT_D3D11
CUDA    → AV_PIX_FMT_CUDA
QSV     → AV_PIX_FMT_QSV
VAAPI   → AV_PIX_FMT_VAAPI
Vulkan  → AV_PIX_FMT_VULKAN
DXVA2   → AV_PIX_FMT_DXVA2_VLD
```

If FFmpeg silently falls back to `AV_PIX_FMT_YUV420P`, that is **software decode**, not hardware decode.

### Decode skeleton

```cpp
struct DecodeProbeResult {
    bool ffmpeg_decoder_exists = false;
    bool ffmpeg_hw_config_exists = false;
    bool device_created = false;
    bool codec_opened = false;
    bool received_hw_frame = false;
    AVPixelFormat hw_pix_fmt = AV_PIX_FMT_NONE;
    std::string error;
};

static AVPixelFormat g_wanted_hw_pix_fmt = AV_PIX_FMT_NONE;

static AVPixelFormat get_hw_format(
    AVCodecContext* ctx,
    const AVPixelFormat* pix_fmts)
{
    for (const AVPixelFormat* p = pix_fmts; *p != AV_PIX_FMT_NONE; ++p) {
        if (*p == g_wanted_hw_pix_fmt) {
            return *p;
        }
    }

    return AV_PIX_FMT_NONE;
}

DecodeProbeResult probe_decode(
    AVCodecID codec_id,
    AVHWDeviceType device_type,
    const uint8_t* sample_bytes,
    size_t sample_size)
{
    DecodeProbeResult result;

    const AVCodec* decoder = avcodec_find_decoder(codec_id);
    if (!decoder) {
        result.error = "decoder missing";
        return result;
    }

    result.ffmpeg_decoder_exists = true;

    const AVCodecHWConfig* selected_config = nullptr;

    for (int i = 0;; ++i) {
        const AVCodecHWConfig* config = avcodec_get_hw_config(decoder, i);
        if (!config) {
            break;
        }

        if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
            config->device_type == device_type) {
            selected_config = config;
            break;
        }
    }

    if (!selected_config) {
        result.error = "no matching FFmpeg hardware config";
        return result;
    }

    result.ffmpeg_hw_config_exists = true;
    result.hw_pix_fmt = selected_config->pix_fmt;
    g_wanted_hw_pix_fmt = selected_config->pix_fmt;

    AVBufferRef* hw_device = nullptr;
    int ret = av_hwdevice_ctx_create(&hw_device, device_type, nullptr, nullptr, 0);
    if (ret < 0) {
        result.error = "failed to create hardware device";
        return result;
    }

    result.device_created = true;

    // Open sample from memory using your AVIOContext wrapper.
    AVFormatContext* fmt = open_format_from_memory(sample_bytes, sample_size);
    if (!fmt) {
        av_buffer_unref(&hw_device);
        result.error = "failed to open sample";
        return result;
    }

    int stream_index = av_find_best_stream(
        fmt,
        AVMEDIA_TYPE_VIDEO,
        -1,
        -1,
        nullptr,
        0);

    if (stream_index < 0) {
        avformat_close_input(&fmt);
        av_buffer_unref(&hw_device);
        result.error = "no video stream";
        return result;
    }

    AVStream* stream = fmt->streams[stream_index];

    AVCodecContext* ctx = avcodec_alloc_context3(decoder);
    if (!ctx) {
        avformat_close_input(&fmt);
        av_buffer_unref(&hw_device);
        result.error = "avcodec_alloc_context3 failed";
        return result;
    }

    ret = avcodec_parameters_to_context(ctx, stream->codecpar);
    if (ret < 0) {
        avcodec_free_context(&ctx);
        avformat_close_input(&fmt);
        av_buffer_unref(&hw_device);
        result.error = "avcodec_parameters_to_context failed";
        return result;
    }

    ctx->get_format = get_hw_format;
    ctx->hw_device_ctx = av_buffer_ref(hw_device);

    ret = avcodec_open2(ctx, decoder, nullptr);
    if (ret < 0) {
        avcodec_free_context(&ctx);
        avformat_close_input(&fmt);
        av_buffer_unref(&hw_device);
        result.error = "avcodec_open2 failed";
        return result;
    }

    result.codec_opened = true;

    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();

    int packets_read = 0;
    int frames_seen = 0;

    while (av_read_frame(fmt, pkt) >= 0 && packets_read < 64) {
        if (pkt->stream_index != stream_index) {
            av_packet_unref(pkt);
            continue;
        }

        ++packets_read;

        ret = avcodec_send_packet(ctx, pkt);
        av_packet_unref(pkt);

        if (ret < 0) {
            break;
        }

        while ((ret = avcodec_receive_frame(ctx, frame)) >= 0) {
            ++frames_seen;

            if (frame->format == result.hw_pix_fmt) {
                result.received_hw_frame = true;
                break;
            }

            av_frame_unref(frame);
        }

        if (result.received_hw_frame) {
            break;
        }
    }

    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
    av_buffer_unref(&hw_device);

    if (!result.received_hw_frame) {
        result.error = "decoded, but did not receive hardware frame";
    }

    return result;
}
```

The structure follows FFmpeg’s official `hw_decode.c` example: find a decoder, enumerate `avcodec_get_hw_config()`, set `get_format`, create a hardware device, assign `hw_device_ctx`, open the decoder, then receive frames. ([FFmpeg][3])

---

## 4. Encode prober design

For encoding, you do **not** need an input media file. Generate synthetic frames in memory.

Test:

```text
h264_nvenc
hevc_nvenc
av1_nvenc

h264_qsv
hevc_qsv
vp9_qsv
av1_qsv

h264_amf
hevc_amf
av1_amf

h264_mf
hevc_mf
av1_mf, if your build exposes it

h264_vulkan / av1_vulkan, only if your FFmpeg build exposes them and you actually want that backend
```

FFmpeg’s codec docs list Intel QSV encoders as a family covering MPEG-2, H.264, HEVC, JPEG/MJPEG, VP9, and AV1, and note that `av1_qsv` requires libvpl. ([FFmpeg][5])

For AMD, AMF added AV1 encoding support in AMF 1.4.28, and AMD’s AMF AV1 page specifically mentions RX 7900-series hardware AV1 encoding. ([GPUOpen][6])

### Encode success condition

Count success only if:

```text
encoder found
device created if required
avcodec_open2 succeeded
at least N frames accepted
at least one packet received
flush completed without fatal error
```

Do not require muxing. A valid `AVPacket` from the encoder is enough for capability probing.

### Encode skeleton

```cpp
struct EncodeProbeResult {
    bool encoder_exists = false;
    bool device_created = false;
    bool codec_opened = false;
    bool accepted_frames = false;
    bool produced_packet = false;
    AVPixelFormat chosen_pix_fmt = AV_PIX_FMT_NONE;
    std::string error;
};

EncodeProbeResult probe_encode_software_input(
    const char* encoder_name,
    int width,
    int height,
    AVRational fps)
{
    EncodeProbeResult result;

    const AVCodec* encoder = avcodec_find_encoder_by_name(encoder_name);
    if (!encoder) {
        result.error = "encoder missing";
        return result;
    }

    result.encoder_exists = true;

    AVCodecContext* ctx = avcodec_alloc_context3(encoder);
    if (!ctx) {
        result.error = "avcodec_alloc_context3 failed";
        return result;
    }

    ctx->width = width;
    ctx->height = height;
    ctx->time_base = av_inv_q(fps);
    ctx->framerate = fps;
    ctx->gop_size = 30;
    ctx->max_b_frames = 0;
    ctx->bit_rate = 2'000'000;

    // Conservative startup-probe format.
    // Later you can probe P010 / 10-bit / RGBA / CUDA / D3D11 separately.
    ctx->pix_fmt = AV_PIX_FMT_NV12;
    result.chosen_pix_fmt = ctx->pix_fmt;

    AVDictionary* opts = nullptr;

    // Keep the prober simple. Avoid exotic presets/features here.
    av_dict_set(&opts, "preset", "fast", 0);

    int ret = avcodec_open2(ctx, encoder, &opts);
    av_dict_free(&opts);

    if (ret < 0) {
        avcodec_free_context(&ctx);
        result.error = "avcodec_open2 failed";
        return result;
    }

    result.codec_opened = true;

    AVFrame* frame = av_frame_alloc();
    AVPacket* pkt = av_packet_alloc();

    frame->format = ctx->pix_fmt;
    frame->width = ctx->width;
    frame->height = ctx->height;

    ret = av_frame_get_buffer(frame, 32);
    if (ret < 0) {
        av_packet_free(&pkt);
        av_frame_free(&frame);
        avcodec_free_context(&ctx);
        result.error = "av_frame_get_buffer failed";
        return result;
    }

    for (int i = 0; i < 8; ++i) {
        ret = av_frame_make_writable(frame);
        if (ret < 0) {
            break;
        }

        fill_nv12_test_pattern(frame, i);

        frame->pts = i;

        ret = avcodec_send_frame(ctx, frame);
        if (ret < 0) {
            break;
        }

        result.accepted_frames = true;

        while ((ret = avcodec_receive_packet(ctx, pkt)) >= 0) {
            result.produced_packet = true;
            av_packet_unref(pkt);
        }

        if (result.produced_packet) {
            break;
        }
    }

    avcodec_send_frame(ctx, nullptr);

    while (avcodec_receive_packet(ctx, pkt) >= 0) {
        result.produced_packet = true;
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    av_frame_free(&frame);
    avcodec_free_context(&ctx);

    if (!result.produced_packet) {
        result.error = "encoder opened but produced no packets";
    }

    return result;
}
```

For hardware-frame input, you need `AVHWFramesContext`. FFmpeg documents that `AVCodecContext.hw_frames_ctx` describes input frames for encoding and must be set before `avcodec_open2()` when hardware pixel formats are used. ([FFmpeg][7])

---

## 5. What to persist

Persist results per physical GPU, not just per backend.

Example JSON shape:

```json
{
  "schema_version": 3,
  "app_version": "0.4.0",
  "ffmpeg": {
    "avcodec_version": 4020836,
    "avformat_version": 3994212,
    "avutil_version": 3868004,
    "configuration_hash": "..."
  },
  "system": {
    "os": "windows",
    "arch": "x86_64"
  },
  "gpu": {
    "adapter_luid": "00000000:00013abc",
    "description": "NVIDIA GeForce RTX 4060 Ti",
    "vendor_id": "0x10de",
    "device_id": "0x2803",
    "subsys_id": "...",
    "revision": "...",
    "dedicated_vram": 17171480576,
    "driver_version": "32.0.15.xxxx"
  },
  "probe_assets_hash": "...",
  "results": {
    "decode": {
      "h264.cuda": { "supported": true, "hw_pix_fmt": "cuda" },
      "h264.d3d11va": { "supported": true, "hw_pix_fmt": "d3d11" },
      "vp8.d3d11va": { "supported": false, "reason": "no hw frame" }
    },
    "encode": {
      "h264_nvenc": { "supported": true, "pix_fmt": "nv12" },
      "hevc_nvenc": { "supported": true, "pix_fmt": "nv12" },
      "av1_nvenc": { "supported": true, "pix_fmt": "nv12" }
    }
  }
}
```

### Re-probe key

Hash these:

```text
probe_schema_version
app_version, if your media pipeline changed
FFmpeg library versions
FFmpeg configuration string/hash
OS name/version/build
CPU arch
GPU adapter LUID
GPU vendor ID
GPU device ID
GPU subsystem ID
GPU revision
GPU dedicated VRAM
GPU driver version
probe asset hash
```

On Windows, `DXGI_ADAPTER_DESC1/2` gives you adapter description, vendor ID, device ID, subsystem ID, revision, dedicated VRAM, and adapter LUID. Microsoft documents these fields directly. ([Microsoft Learn][8])

For driver version, `IDXGIAdapter::CheckInterfaceSupport(__uuidof(IDXGIDevice), &umdVersion)` can return the user-mode driver version; Microsoft notes that since WDDM 2.3, driver components in a package are required to share one version number. Use it as a version fingerprint, not as an interface-support test. ([Microsoft Learn][9])

---

## 6. Startup behavior

Do this:

```text
1. Load persisted hardware_caps.json.
2. Compute current system hash.
3. If hash matches:
     use cached results.
4. If hash mismatches or file missing:
     show “Testing system video capabilities…”
     run static pass first.
     run dynamic decode tests.
     run dynamic encode tests.
     save results atomically.
5. Manual UI button:
     delete hardware_caps.json
     rerun prober.
```

Use atomic save:

```text
hardware_caps.json.tmp
fsync/flush
rename to hardware_caps.json
```

Also save failed attempts. A failure is useful data.

Example:

```json
"av1_nvenc": {
  "supported": false,
  "stage": "avcodec_open2",
  "ffmpeg_error": "Function not implemented",
  "details": "encoder exists, device exists, open failed"
}
```

---

## 7. Practical priority rules for your app

Use this ordering:

### Decode priority

```text
NVIDIA:
  cuda/nvdec first
  d3d11va second
  software fallback

Intel:
  qsv first if you specifically want QSV interop
  d3d11va second
  software fallback

AMD:
  d3d11va first on Windows
  vulkan/vaapi where relevant
  software fallback
```

### Encode priority

```text
NVIDIA:
  av1_nvenc
  hevc_nvenc
  h264_nvenc

Intel:
  av1_qsv
  hevc_qsv
  h264_qsv

AMD:
  av1_amf
  hevc_amf
  h264_amf

Generic Windows fallback:
  h264_mf / hevc_mf if acceptable

Software fallback:
  libsvtav1 / libaom-av1 / libopenh264 / libvpx / etc.
```

---

## 9. Big implementation trap

Do not test only “codec family.”

Test the exact feature level you will use:

```text
H.264 8-bit 4:2:0
HEVC Main 8-bit
HEVC Main10 10-bit
VP9 profile 0
VP9 profile 2
AV1 Main 8-bit
AV1 Main10 10-bit
NV12 encode
P010 encode
target resolution class, if relevant
```

A GPU may support:

```text
HEVC 8-bit decode: yes
HEVC 10-bit decode: no

AV1 decode: yes
AV1 encode: no

H.264 encode: yes
B-frames: weird/limited

VP9 8-bit: yes
VP9 10-bit: no
```

This is exactly why a real frame test is better than capability tables.

## Bottom line

Your prober should be:

```text
static FFmpeg wrapper exists
+ hardware device can be created
+ codec opens with chosen format/profile
+ real frames decode/encode through hardware
+ result cached against GPU + driver + FFmpeg + probe schema hash
```

That is the robust version. Anything less will eventually lie to you on someone’s machine.


For your hardware capability cache, the clean path is:

```text id="ieysl2"
Create DXGI factory
→ enumerate adapters
→ get adapter desc: vendor/device/LUID/VRAM/name
→ optionally create a dummy D3D11 device on that adapter
→ query driver/runtime info
→ hash that with FFmpeg version/config/probe schema
```

## You do not need a D3D11 device just to list GPUs

For identity, this is enough:

```cpp id="wxtvsc"
CreateDXGIFactory1(...)
IDXGIFactory6::EnumAdapterByGpuPreference(...)
IDXGIAdapter1::GetDesc1(...)
```

`IDXGIFactory6::EnumAdapterByGpuPreference` is specifically meant to enumerate adapters ordered by a GPU preference, for example high-performance GPU first. Microsoft notes it is intended to be used with the D3D device creation functions that take an `IDXGIAdapter`. ([Microsoft Learn][1])

The adapter desc gives you the useful stable-ish identity fields:

```cpp id="wo79ik"
DXGI_ADAPTER_DESC1 desc{};
adapter->GetDesc1(&desc);

// desc.Description
// desc.VendorId
// desc.DeviceId
// desc.SubSysId
// desc.Revision
// desc.DedicatedVideoMemory
// desc.AdapterLuid
```

Use those for your cache key.

## You probably should create a dummy D3D11 device anyway

Not because DXGI enumeration requires it, but because your prober benefits from knowing:

```text id="odzl7t"
Can D3D11 actually create a device on this adapter?
What feature level is exposed?
Can FFmpeg D3D11VA likely bind to this adapter?
```

Use:

```cpp id="m3gxq7"
D3D11CreateDevice(
    adapter.Get(),
    D3D_DRIVER_TYPE_UNKNOWN,
    nullptr,
    flags,
    feature_levels,
    feature_level_count,
    D3D11_SDK_VERSION,
    &device,
    &created_feature_level,
    &context);
```

Important: when you pass a concrete `IDXGIAdapter*`, use:

```cpp id="a3q163"
D3D_DRIVER_TYPE_UNKNOWN
```

not `D3D_DRIVER_TYPE_HARDWARE`.

## Do not rely on `CheckInterfaceSupport` for D3D11 support

Microsoft’s docs explicitly warn that `IDXGIAdapter::CheckInterfaceSupport` should not be used to check Direct3D 11.x+ interfaces; for D3D11 and later, you should try creating the interface/device instead. ([Microsoft Learn][2])

So:

```text id="zden6q"
Bad:
  adapter->CheckInterfaceSupport(__uuidof(ID3D11Device), ...)

Good:
  D3D11CreateDevice(adapter, ...)
```

You *can* still use adapter desc + device creation result as your practical fingerprint/probe input.

## Minimal adapter enumeration skeleton

```cpp id="77bode"
#include <windows.h>
#include <dxgi1_6.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <string>

#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")

using Microsoft::WRL::ComPtr;

struct GpuInfo {
    std::wstring name;
    UINT vendor_id = 0;
    UINT device_id = 0;
    UINT subsys_id = 0;
    UINT revision = 0;
    SIZE_T dedicated_vram = 0;
    LUID luid{};
    bool d3d11_device_created = false;
    D3D_FEATURE_LEVEL feature_level{};
};

std::vector<GpuInfo> enumerate_gpus()
{
    std::vector<GpuInfo> out;

    UINT flags = 0;

#if defined(_DEBUG)
    // Only if you have the debug layer installed.
    // flags |= DXGI_CREATE_FACTORY_DEBUG;
#endif

    ComPtr<IDXGIFactory6> factory6;
    HRESULT hr = CreateDXGIFactory2(
        flags,
        IID_PPV_ARGS(&factory6));

    if (FAILED(hr)) {
        ComPtr<IDXGIFactory1> factory1;
        hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory1));
        if (FAILED(hr)) {
            return out;
        }

        for (UINT i = 0;; ++i) {
            ComPtr<IDXGIAdapter1> adapter;
            if (factory1->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) {
                break;
            }

            DXGI_ADAPTER_DESC1 desc{};
            adapter->GetDesc1(&desc);

            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                continue;
            }

            GpuInfo info{};
            info.name = desc.Description;
            info.vendor_id = desc.VendorId;
            info.device_id = desc.DeviceId;
            info.subsys_id = desc.SubSysId;
            info.revision = desc.Revision;
            info.dedicated_vram = desc.DedicatedVideoMemory;
            info.luid = desc.AdapterLuid;

            out.push_back(info);
        }

        return out;
    }

    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> adapter;

        hr = factory6->EnumAdapterByGpuPreference(
            i,
            DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
            IID_PPV_ARGS(&adapter));

        if (hr == DXGI_ERROR_NOT_FOUND) {
            break;
        }

        if (FAILED(hr)) {
            continue;
        }

        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);

        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            continue;
        }

        GpuInfo info{};
        info.name = desc.Description;
        info.vendor_id = desc.VendorId;
        info.device_id = desc.DeviceId;
        info.subsys_id = desc.SubSysId;
        info.revision = desc.Revision;
        info.dedicated_vram = desc.DedicatedVideoMemory;
        info.luid = desc.AdapterLuid;

        D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_12_1,
            D3D_FEATURE_LEVEL_12_0,
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
        };

        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        D3D_FEATURE_LEVEL created_level{};

        UINT device_flags = 0;

        HRESULT d3d_hr = D3D11CreateDevice(
            adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            device_flags,
            levels,
            ARRAYSIZE(levels),
            D3D11_SDK_VERSION,
            &device,
            &created_level,
            &context);

        if (SUCCEEDED(d3d_hr)) {
            info.d3d11_device_created = true;
            info.feature_level = created_level;
        }

        out.push_back(info);
    }

    return out;
}
```

## Threading / COM

DXGI/D3D11 usage itself does not need you to render with D3D. In practice, call COM init on the thread that runs this probe:

```cpp id="du6b2u"
CoInitializeEx(nullptr, COINIT_MULTITHREADED);
```

If your host already initialized COM differently, handle `RPC_E_CHANGED_MODE` as non-fatal for this use case.

## How this ties into FFmpeg

Use DXGI identity only for the cache key and UI display.

Do **not** infer capability purely from DXGI. DXGI tells you:

```text id="zxyqo8"
which GPU exists
which driver-ish identity exists
whether D3D11 device creation works
```

FFmpeg hardware capability still requires real tests:

```text id="ktrycy"
av_hwdevice_ctx_create(D3D11VA/CUDA/QSV/...)
avcodec_open2(...)
decode/encode actual frames
```

So the final cache key should include:

```text id="1dxz95"
DXGI adapter LUID
vendor ID
device ID
subsystem ID
revision
dedicated VRAM
driver/runtime version if you query it
FFmpeg avcodec/avformat/avutil versions
FFmpeg configuration hash
probe asset hash
your probe schema version
```