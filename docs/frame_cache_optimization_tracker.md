# Frame Cache And Effect Store Optimization Tracker

This tracker captures the frame cache/effect-store optimization work so it
survives context compaction. Keep the status table current when changing the
pipeline.

## Current Benchmark Baseline

Command shape:

```powershell
EngineCore\out\build\x64-bench-relwithdebinfo\benchmarks\frame_cache_bench.exe --group all --width 1920 --height 1080 --warmup 3 --iterations 20 --pattern gradient
```

Baseline from June 21, 2026, optimized `RelWithDebInfo` build:

| Case | Shuffle | Direct LZ4 | Shuffled LZ4 | Effect-store enqueue | Async write wait | Load wait | Frame cache store | Frame cache hit | Direct bytes | Shuffled/file bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1080p gradient | 5.734 ms | 4.974 ms | 3.213 ms | 7.724 ms | 22.519 ms | 19.625 ms | 4.112 ms | 0.001 ms | 1,141,567 | 49,103 |
| 1080p noise | 5.877 ms | 1.455 ms | 1.348 ms | 7.652 ms | 21.836 ms | 20.263 ms | 3.649 ms | 0.001 ms | 8,326,929 | 8,326,975 |
| 4K gradient byte prep | 23.294 ms | 15.155 ms | 12.866 ms | n/a | n/a | n/a | n/a | n/a | 2,345,768 | 153,161 |
| 4K noise byte prep | 24.013 ms | 5.942 ms | 5.824 ms | n/a | n/a | n/a | n/a | n/a | 33,307,710 | 33,307,710 |

Important read: channel-major shuffle is a large compression win for structured
frames, but it is pure overhead for high-entropy frames.

After the shared SSSE3 shuffle helper:

| Case | Shuffle | Direct LZ4 | Shuffled LZ4 | Notes |
| --- | ---: | ---: | ---: | --- |
| 1080p gradient | 3.151 ms | 4.783 ms | 3.087 ms | Same compressed size as baseline. |
| 1080p noise | 3.218 ms | 1.546 ms | 1.585 ms | Still no size win; adaptive layout remains important. |
| 4K gradient byte prep | 12.381 ms | 14.960 ms | 12.950 ms | Shuffle cost reduced by about 47%. |
| 4K noise byte prep | 12.419 ms | 6.233 ms | 6.054 ms | Still pure overhead for high-entropy content. |

After AVX2/OpenMP setup and dispatch tuning:

| Case | Shuffle | Direct LZ4 | Shuffled LZ4 | Notes |
| --- | ---: | ---: | ---: | --- |
| 1080p gradient byte prep | 3.246 ms | 4.994 ms | 3.136 ms | Default OpenMP env; 1080p stays single-threaded because parallel overhead loses. |
| 1080p gradient full pipeline | 3.221 ms | 4.785 ms | 3.105 ms | Effect-store enqueue 7.680 ms; async write wait 20.563 ms; load wait 18.969 ms. |
| 1080p noise full pipeline | 3.111 ms | 1.748 ms | 1.571 ms | Still no compressed-size win; adaptive layout remains the main next win. |
| 4K gradient byte prep | 11.993 ms | 14.940 ms | 12.648 ms | Uses capped 4-thread OpenMP path. |
| 4K noise byte prep | 11.933 ms | 5.521 ms | 5.258 ms | Pure shuffle overhead remains for high-entropy frames. |

## Status

| Item | Status | Files | Notes |
| --- | --- | --- | --- |
| Benchmark harness | Done | `EngineCore/benchmarks/frame_cache_bench.cpp`, `EngineCore/benchmarks/CMakeLists.txt` | Measures byte prep, effect-store store/load, and in-memory frame cache hit/store. Uses unique effect-store run ids so parallel runs do not collide. |
| Remove repeated shuffle zero-fill | Done | `EngineCore/src/common/rgba8_shuffle.cpp`, `EngineCore/include/common/rgba8_shuffle.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp`, `EngineCore/benchmarks/frame_cache_bench.cpp` | Local effect-store/benchmark loops now call shared helper. Helper resizes/reuses output instead of `assign(..., 0)` on every call. Fresh vector growth can still initialize bytes; worker scratch reuse is a later item. |
| Split scalar channel loop | Done | same as above | Scalar fallback writes explicit R/G/B/A stores per pixel. |
| SIMD de-interleave | Done | `EngineCore/src/common/rgba8_shuffle.cpp`, `EngineCore/CMakeLists.txt` | Added SSSE3/AVX2 paths with runtime CPU checks and scalar fallback. MSVC builds `rgba8_shuffle.cpp` with `/arch:AVX2` and `ANIMATIONAPP_RGBA8_SHUFFLE_ENABLE_MSVC_AVX2`. Output format stays channel-major RGBA8. |
| OpenMP dispatch setup | Done | `EngineCore/src/common/rgba8_shuffle.cpp`, `EngineCore/CMakeLists.txt` | Desktop builds link `OpenMP::OpenMP_CXX` when available. Dispatch only parallelizes at 4 MP and above and caps at 4 threads; default max-thread OpenMP was slower on Ryzen 7 3700X. |
| Direct shuffle tests | Done | `EngineCore/tests/rgba8_shuffle_test.cpp`, `EngineCore/tests/CMakeLists.txt` | Covers channel-major byte order, vector tail sizes, invalid dimensions, and same-vector input/output rejection. Direct-source render/GL test targets now compile `rgba8_shuffle.cpp` with the same AVX2/OpenMP flags as the DLL. |
| Adaptive shuffle/interleaved layout | Done | `EngineCore/src/rendering/composition/effect_result_store.cpp`, effect-store header format, load path, tests, benchmark | Store format is v2 only. Header records `compression_layout` as channel-major RGBA8 or interleaved RGBA8. Store samples up to 128x128 and skips the shuffle path unless the shuffled sample compresses at least 5% or 256 bytes smaller. Load rejects non-v2 headers and restores both v2 layouts. |
| Constant alpha storage | Done | effect-store header format, store/load path, tests, benchmark | Header records stored alpha, constant 255, or constant 0. Constant-alpha entries omit the alpha plane/channel from the compressed payload and reconstruct full RGBA8 on load. |
| Remove readback-to-job copy | Done | `EngineCore/include/rendering/composition/effect_result_store.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp` | Readback now writes into a pooled vector that is moved into the store job instead of copying a persistent render-thread scratch vector. |
| Reuse worker scratch buffers | Done | `EngineCore/include/rendering/composition/effect_result_store.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp` | Worker owns reusable shuffled, compressed, sample, and decompressed vectors across jobs to reduce allocation churn. |
| Async PBO effect-store readback | Done | `EngineCore/src/rendering/composition/effect_result_store.cpp`, `EngineCore/include/gpu/readback_pbo_ring.h`, tests/benchmark | Effect-store `store` now queues a PBO readback through `ReadbackPboRing` and later pumps completed readbacks into store jobs. The old synchronous `GlHelpers::readFramebufferRgba8TopToBottom` store path was removed. |
| Store admission policy | Done | composition renderer/effect-store call sites, frame cache admission logic | Layer post-processing persists post-effect results only when frame-cache history marks them repeated or measured effect time marks them expensive. Live edit paths still bypass persistence and now count live-edit bypasses. Effect store also rejects interaction-active writes and caps outstanding readback/write jobs. |
| Move budget cleanup off hot write path | Done | `EngineCore/src/rendering/composition/effect_result_store.cpp` | Store jobs no longer scan/delete before writing. Writes update approximate byte totals and enqueue a trim job only after a write pushes the store over budget; explicit trim still scans/deletes on its own job. |

## Optimization Details

### Byte Shuffle

Files:

- `EngineCore/src/common/rgba8_shuffle.cpp`
- `EngineCore/include/common/rgba8_shuffle.h`
- `EngineCore/src/rendering/composition/effect_result_store.cpp`
- `EngineCore/benchmarks/frame_cache_bench.cpp`

Required behavior:

- Input is top-to-bottom interleaved RGBA8.
- Output is top-to-bottom channel-major RGBA8:
  `RRR...GGG...BBB...AAA...`
- Load path must invert the format exactly.
- Keep scalar fallback for non-x86 or no-SSSE3 CPUs.
- Benchmark must call the same helper as production so timings do not drift.

### Expensive Effect-Store Path

Current path:

```text
GPU framebuffer
  -> synchronous top-to-bottom readback
  -> copy full frame into Job::pixels_top_to_bottom
  -> worker
  -> shuffle
  -> LZ4 compress
  -> budget cleanup
  -> file write
```

Optimization direction:

- First remove avoidable CPU memory passes.
- Then avoid doing disk persistence for cache entries unlikely to pay back.
- Then move readback to async PBO so cache persistence does not stall the render
  thread.
