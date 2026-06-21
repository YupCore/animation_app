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

## Status

| Item | Status | Files | Notes |
| --- | --- | --- | --- |
| Benchmark harness | Done | `EngineCore/benchmarks/frame_cache_bench.cpp`, `EngineCore/benchmarks/CMakeLists.txt` | Measures byte prep, effect-store store/load, and in-memory frame cache hit/store. Uses unique effect-store run ids so parallel runs do not collide. |
| Remove repeated shuffle zero-fill | Done | `EngineCore/src/common/rgba8_shuffle.cpp`, `EngineCore/include/common/rgba8_shuffle.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp`, `EngineCore/benchmarks/frame_cache_bench.cpp` | Local effect-store/benchmark loops now call shared helper. Helper resizes/reuses output instead of `assign(..., 0)` on every call. Fresh vector growth can still initialize bytes; worker scratch reuse is a later item. |
| Split scalar channel loop | Done | same as above | Scalar fallback writes explicit R/G/B/A stores per pixel. |
| SIMD de-interleave | Done | `EngineCore/src/common/rgba8_shuffle.cpp` | Added SSSE3 path with runtime CPU check and scalar fallback. Output format stays channel-major RGBA8. |
| Adaptive shuffle/interleaved layout | Not started | `EngineCore/src/rendering/composition/effect_result_store.cpp`, effect-store header format, load path, tests, benchmark | Add `compression_layout = channel_major_rgba8` and `compression_layout = interleaved_rgba8`. Sample a small region; skip shuffle when shuffled sample does not compress meaningfully smaller. Requires versioned header/layout field and load support for both layouts. |
| Constant alpha storage | Not started | effect-store header format, store/load path, tests, benchmark | Detect alpha all 255 or all 0. Store alpha mode in header and omit full alpha plane when constant. Must reconstruct RGBA8 on load. |
| Remove readback-to-job copy | Not started | `EngineCore/include/rendering/composition/effect_result_store.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp` | Move a readback vector into the store job instead of copying `m_readback_byte_scratch`. Add small reusable vector pool/scratch replacement. |
| Reuse worker scratch buffers | Not started | `EngineCore/include/rendering/composition/effect_result_store.h`, `EngineCore/src/rendering/composition/effect_result_store.cpp` | Keep shuffled/compressed vectors owned by the worker to reduce allocation churn. |
| Async PBO effect-store readback | Not started | `EngineCore/src/rendering/composition/effect_result_store.cpp`, likely `EngineCore/include/gpu/readback_pbo_ring.h`, tests/benchmark | Replace synchronous `GlHelpers::readFramebufferRgba8TopToBottom` in `EffectResultStore::store` with queued PBO readback consumed later. This should reduce render-thread stalls. |
| Store admission policy | Not started | composition renderer/effect-store call sites, frame cache admission logic | Persist only expensive/repeated post-effect results; skip during live edit or high interaction pressure; cap outstanding store jobs. |
| Move budget cleanup off hot write path | Not started | `EngineCore/src/rendering/composition/effect_result_store.cpp` | Avoid directory scan/delete in the same worker job as compression/write. Run low-priority trim after writes or when over budget. |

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
