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

  // GL context management
  bool CreateGLContext();
  void DestroyGLContext();

  // Render thread entry point
  void RenderLoop();
  void AllocateBuffers(int width, int height, bool reset_presentation);
  void PostEngineTask(std::function<void()> task);
  void DrainEngineTasks();
  void DrainInputEvents();
  void EnqueueInputEvent(const EnginePointerEvent& event);
  bool TryDropOldestMoveEventLocked();
  void RunEngineTaskSync(const std::function<void()>& task);
  void LogBridgeTransportMetricsIfNeeded();

  // PixelBufferTexture callback — called on Flutter raster thread
  const FlutterDesktopPixelBuffer* CopyPixelBuffer(size_t width, size_t height);

  // Flutter objects
  flutter::TextureRegistrar* texture_registrar_ = nullptr;
  std::unique_ptr<flutter::TextureVariant> texture_variant_;
  int64_t texture_id_ = -1;
  FlutterDesktopPixelBuffer desktop_pixel_buffer_{};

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

  // Buffer dimensions (set in Init/Resize)
  int buf_width_  = 0;
  int buf_height_ = 0;

  std::vector<uint8_t> back_buf_;   // back_buf_: render thread writes engine_read_pixels here.
  std::vector<uint8_t> pres_buf_;  // pres_buf_: presentation copy served to the Flutter raster thread.

  // pres_buf_readers_: count of Flutter-held pointers into pres_buf_.
  std::mutex           buffer_mutex_; 
  std::condition_variable buffer_cv_;
  int                  pres_buf_readers_ = 0;
  bool                 buf_ready_ = false;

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
  std::atomic<int>  resize_w_{0};
  std::atomic<int>  resize_h_{0};
  std::atomic<bool> resize_pending_{false};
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
