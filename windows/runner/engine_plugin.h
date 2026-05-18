#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/texture_registrar.h>

#include "engine_api.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <deque>
#include <queue>
#include <string>
#include <thread>
#include <vector>

class EnginePlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  explicit EnginePlugin(flutter::PluginRegistrarWindows* registrar);
  ~EnginePlugin() override;

  EnginePlugin(const EnginePlugin&)            = delete;
  EnginePlugin& operator=(const EnginePlugin&) = delete;

 private:
  // Method channel handlers
  void HandleLifecycleCall(
      const flutter::MethodCall<flutter::EncodableValue>& call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);

  void HandleInputCall(
      const flutter::MethodCall<flutter::EncodableValue>& call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);

  // Lifecycle implementation
  int64_t Init(int width, int height,
               const std::string& assets, const std::string& docs);
  void Resize(int width, int height);
  void Shutdown();
  int64_t CreateViewportTexture(
      int width,
      int height,
      uint32_t composition_id,
      int64_t timeline_frame,
      uint32_t* out_viewport_id);
  bool ResizeViewportTexture(int64_t texture_id, int width, int height);
  bool SetViewportComposition(
      uint32_t viewport_id,
      uint32_t composition_id,
      int64_t timeline_frame);
  bool DestroyViewportTexture(int64_t texture_id);

  // GL context management
  bool CreateGLContext();
  void DestroyGLContext();

  // Render thread entry point
  void RenderLoop();
  void PostEngineTask(std::function<void()> task);
  void DrainEngineTasks();
  void DrainInputEvents();
  void EnqueueInputEvent(const EnginePointerEvent& event);
  bool TryDropOldestMoveEventLocked();
  void RunEngineTaskSync(const std::function<void()>& task);
  void LogBridgeTransportMetricsIfNeeded();

  // PixelBufferTexture callback — called on Flutter raster thread
  const FlutterDesktopPixelBuffer* CopyPixelBuffer(size_t width, size_t height);
  const FlutterDesktopPixelBuffer* CopyPixelBufferForViewport(
      uint32_t viewport_id,
      size_t width,
      size_t height);

  // Flutter objects
  flutter::TextureRegistrar* texture_registrar_ = nullptr;

  struct HostTextureRecord {
    EnginePlugin* owner = nullptr;
    std::unique_ptr<flutter::TextureVariant> texture_variant;
    FlutterDesktopPixelBuffer desktop_pixel_buffer{};
    int64_t texture_id = -1;
    uint32_t viewport_id = 0u;
    uint32_t composition_id = 0u;
    int64_t timeline_frame = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> back_buf;
    std::vector<uint8_t> pres_buf;
    int pres_buf_readers = 0;
    bool buf_ready = false;
    bool dirty = true;
    bool active = true;
  };

  void AllocateBuffers(
      HostTextureRecord& record,
      int width,
      int height,
      bool reset_presentation);
  HostTextureRecord* FindTextureRecordByTextureIdLocked(int64_t texture_id);
  HostTextureRecord* FindTextureRecordByViewportIdLocked(uint32_t viewport_id);
  bool AllPresentationReadersReleasedLocked() const;
  void BeginTextureRecordMutationLocked(std::unique_lock<std::mutex>& lock);
  void EndTextureRecordMutationLocked();

  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      lifecycle_channel_;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      input_channel_;

  // WGL / OpenGL context (offscreen; no visible window)
  HWND  gl_hwnd_ = nullptr;
  HDC   gl_hdc_  = nullptr;
  HGLRC gl_ctx_  = nullptr;

  // Engine
  void* engine_ = nullptr;

  int64_t default_texture_id_ = -1;
  std::vector<HostTextureRecord> texture_records_;

  // pres_buf_readers tracks Flutter-held pointers into per-record pres_buf.
  std::mutex           buffer_mutex_;
  std::condition_variable buffer_cv_;
  bool                 texture_records_rendering_ = false;
  bool                 texture_records_mutating_ = false;

  // Render-thread command queue.
  std::mutex task_mutex_;
  std::condition_variable task_cv_;
  std::queue<std::function<void()>> pending_tasks_;
  std::mutex input_mutex_;
  std::condition_variable input_cv_;
  std::deque<EnginePointerEvent> input_events_;
  static constexpr size_t kMaxInputQueueDepth = 2048;

  // Render thread control
  std::thread       render_thread_;
  std::atomic<bool> running_{false};
  uint64_t          frame_id_ = 0;

  // Bridge transport metrics (Phase 0 instrumentation).
  std::atomic<uint64_t> pointer_events_window_{0};
  std::atomic<uint64_t> pointer_move_coalesced_window_{0};
  std::atomic<uint64_t> pointer_move_dropped_window_{0};
  std::atomic<uint64_t> input_queue_depth_{0};
  std::atomic<uint64_t> input_queue_depth_peak_{0};
  std::atomic<uint64_t> state_command_bytes_window_{0};
  std::atomic<uint64_t> readback_time_us_window_{0};
  std::atomic<uint64_t> readback_samples_window_{0};
  std::atomic<uint64_t> buffer_copy_bytes_window_{0};
  std::atomic<uint64_t> buffer_copy_time_us_window_{0};
  std::atomic<uint64_t> buffer_copy_samples_window_{0};
  std::chrono::steady_clock::time_point metrics_window_start_ =
      std::chrono::steady_clock::now();
  std::mutex metrics_mutex_;
};
