#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/texture_registrar.h>

#include "debug_viewport_window.h"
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
#include <unordered_map>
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
  int64_t Init(
      int canvas_width,
      int canvas_height,
      const std::string& assets,
      const std::string& docs);
  void Resize(int width, int height);
  void Shutdown();
  bool ResizeOutputTexture(int canvas_width, int canvas_height);
  flutter::EncodableValue ViewportDebugStateValue() const;
  void HandleDebugViewportResize(
      int width,
      int height,
      double device_pixel_ratio);
  void HandleDebugViewportFocusChanged(bool focused);
  void HandleDebugViewportClosed();
  void UpdateViewportInteractionState(
      const flutter::EncodableMap& args,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>* result);
  bool DebugViewportInputAllowed(const EnginePointerEvent& event) const;
  void CancelDebugViewportStroke();

  // GL context management
  bool CreateGLContext();
  void DestroyGLContext();

  // Render thread entry point
  void RenderLoop();
  void PostEngineTask(std::function<void()> task);
  // Fire-and-forget variant: queues the task and returns without
  // capturing a std::promise. Use for the playback path
  // (setPreviewFrame) where the MethodChannel promise resolution is
  // the signal the Dart side waits for, and the actual engine work
  // can complete asynchronously on the render thread. The task is
  // tagged as preview-related so the bounded queue in Phase 3.3
  // can drop oldest-preview-first when the queue overflows.
  void PostEngineTaskNoWait(std::function<void()> task);
  // Same as PostEngineTaskNoWait, with optional trace labels
  // surfaced in the playback trace log. Pass zero/empty labels to
  // suppress. No behavior change.
  void PostEngineTaskNoWaitWithTrace(
      std::function<void()> task,
      uint64_t request_id,
      uint32_t composition_id,
      int64_t frame_index);
  bool DrainEngineTasks();
  bool DrainInputEvents();
  void EnqueueInputEvent(const EnginePointerEvent& event);
  bool TryDropOldestMoveEventLocked();
  void RunEngineTaskSync(const std::function<void()>& task);
  void LogBridgeTransportMetricsIfNeeded();
  int DetectPreviewRefreshHz() const;
  std::chrono::steady_clock::duration PreviewPumpInterval() const;
  flutter::EncodableValue PresentationStatusValue();

  struct HostTextureRecord;

  // PixelBufferTexture callback — called on Flutter raster thread
  const FlutterDesktopPixelBuffer* CopyPixelBuffer(
      HostTextureRecord* record,
      size_t width,
      size_t height);

  // Flutter objects
  flutter::TextureRegistrar* texture_registrar_ = nullptr;

  struct HostTextureRecord {
    struct PresentationMetadata {
      uint64_t request_id = 0;
      uint32_t composition_id = 0;
      int64_t frame_index = 0;
      uint64_t render_time_us = 0;
      uint64_t readback_time_us = 0;
      uint64_t publish_time_us = 0;
    };

    EnginePlugin* owner = nullptr;
    std::unique_ptr<flutter::TextureVariant> texture_variant;
    FlutterDesktopPixelBuffer desktop_pixel_buffer{};
    int64_t texture_id = -1;
    int width = 0;
    int height = 0;
    int presented_width = 0;
    int presented_height = 0;
    std::vector<uint8_t> back_buf;
    std::vector<uint8_t> pres_buf;
    PresentationMetadata back_metadata{};
    PresentationMetadata presented_metadata{};
    int pres_buf_readers = 0;
    bool buf_ready = false;
    bool dirty = true;
    bool active = true;
    bool is_thumbnail = false;
    bool thumbnail_queued = false;
    bool thumbnail_dirty = false;
    std::chrono::steady_clock::time_point thumbnail_due_time{};
    int ref_count = 0;
    std::string cache_key;
    EngineThumbnailRequest thumbnail_request{};
  };

  void AllocateBuffers(
      HostTextureRecord& record,
      int width,
      int height,
      bool reset_presentation);
  HostTextureRecord* GetTextureRecordLocked();
  const HostTextureRecord* GetTextureRecordLocked() const;
  bool AllPresentationReadersReleasedLocked() const;
  int64_t RequestThumbnail(const flutter::EncodableMap& args, std::string* error);
  bool ReleaseThumbnail(int64_t texture_id);
  void QueueThumbnailGeneration(HostTextureRecord* record);
  void MarkLiveThumbnailsDirtyLocked(
      std::chrono::steady_clock::time_point due_time);
  int64_t GenerateDueThumbnailIfIdle(
      std::chrono::steady_clock::time_point now);
  bool GenerateThumbnail(HostTextureRecord* record);
  void ClearThumbnailTextures();
  static std::string ThumbnailCacheKey(const EngineThumbnailRequest& request);

  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      lifecycle_channel_;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      input_channel_;
  HWND flutter_hwnd_ = nullptr;
  bool viewport_debug_enabled_ = false;
  bool debug_viewport_focused_ = false;
  int debug_viewport_width_ = 0;
  int debug_viewport_height_ = 0;
  double debug_viewport_device_pixel_ratio_ = 1.0;
  EngineViewportCameraContext debug_viewport_camera_context_{};
  bool debug_viewport_camera_context_valid_ = false;
  std::unique_ptr<DebugViewportWindow> debug_viewport_window_;

  // WGL / OpenGL context (offscreen; no visible window)
  HWND  gl_hwnd_ = nullptr;
  HDC   gl_hdc_  = nullptr;
  HGLRC gl_ctx_  = nullptr;

  // Engine
  void* engine_ = nullptr;

  int64_t default_texture_id_ = -1;
  std::unique_ptr<HostTextureRecord> texture_record_;
  std::unordered_map<std::string, std::unique_ptr<HostTextureRecord>>
      thumbnail_records_by_key_;
  std::unordered_map<int64_t, HostTextureRecord*> thumbnail_records_by_texture_;

  // pres_buf_readers tracks Flutter-held pointers into per-record pres_buf.
  std::mutex           buffer_mutex_;
  std::condition_variable buffer_cv_;
  bool                 texture_record_rendering_ = false;

  // Render-thread command queue.
  std::mutex task_mutex_;
  std::condition_variable task_cv_;
  struct EngineTask {
    std::function<void()> task;
    // True for fire-and-forget preview tasks (setPreviewFrame path).
    // When the bounded queue overflows, the queue drops the oldest
    // preview task first; synchronous tasks (setActiveFrame, save,
    // load, composition settings) are never dropped because the
    // MethodChannel caller is already blocked waiting for them.
    bool is_preview;
    // Optional trace-only labels. Captured by the closure at the
    // call site so the drain log can correlate queued tasks with
    // the Dart side. The labels are not used for any control flow.
    uint64_t trace_request_id = 0u;
    uint32_t trace_composition_id = 0u;
    int64_t trace_frame_index = 0;
    // Wall-clock timestamp (steady_clock) when the task was posted.
    // Used by the drain log to surface "oldest age" so we can spot
    // queue pile-ups that exceed the playback frame budget.
    std::chrono::steady_clock::time_point trace_posted_at{};
  };
  std::deque<EngineTask> pending_tasks_;
  // Generous bound. 64 is enough headroom for a 240 Hz preview pump
  // with 4-frame bursts after a GC pause; the fire-and-forget path
  // keeps this from filling in normal use, and Phase 3.3's
  // drop-oldest-preview policy makes overflow a graceful
  // degradation rather than a hang.
  static constexpr size_t kMaxEngineTaskQueueDepth = 64u;
  std::mutex input_mutex_;
  std::condition_variable input_cv_;
  std::deque<EnginePointerEvent> input_events_;
  static constexpr size_t kMaxInputQueueDepth = 2048;

  // Render thread control
  std::thread       render_thread_;
  std::atomic<bool> running_{false};
  uint64_t          frame_id_ = 0;
  std::atomic<uint64_t> next_preview_request_id_{0};
  std::atomic<int> preview_target_hz_{60};
  std::chrono::steady_clock::time_point next_thumbnail_generation_time_{};
  std::atomic<int64_t> last_input_time_ms_{0};

  struct DebugViewportInteractionState {
    std::string selected_tool;
    int active_composition_id = 0;
    int active_layer_id = 0;
    bool active_layer_accepts_input = false;
    bool brush_tool_active = false;
    bool transform_tool_active = false;
    bool stroke_active = false;
    int64_t stroke_pointer_id = 0;
  };

  mutable std::mutex debug_viewport_mutex_;
  DebugViewportInteractionState debug_viewport_interaction_state_;

  struct PreviewRequest {
    uint64_t request_id = 0;
    uint32_t composition_id = 0;
    int64_t frame_index = 0;
  };

  struct PresentationStatus {
    HostTextureRecord::PresentationMetadata last_published{};
    HostTextureRecord::PresentationMetadata last_raster_copied{};
    PreviewRequest last_requested{};
  };

  std::mutex presentation_status_mutex_;
  PresentationStatus presentation_status_;

  // Bridge transport metrics (Phase 0 instrumentation).
  std::atomic<uint64_t> pointer_events_window_{0};
  std::atomic<uint64_t> pointer_move_coalesced_window_{0};
  std::atomic<uint64_t> pointer_move_dropped_window_{0};
  std::atomic<uint64_t> input_queue_depth_{0};
  std::atomic<uint64_t> input_queue_depth_peak_{0};
  std::atomic<uint64_t> state_command_request_bytes_window_{0};
  std::atomic<uint64_t> state_command_response_bytes_window_{0};
  std::atomic<uint64_t> undo_command_count_window_{0};
  std::atomic<uint64_t> undo_command_request_bytes_window_{0};
  std::atomic<uint64_t> undo_command_response_bytes_window_{0};
  std::atomic<uint64_t> undo_command_time_us_window_{0};
  std::atomic<uint64_t> readback_time_us_window_{0};
  std::atomic<uint64_t> readback_samples_window_{0};
  std::atomic<uint64_t> buffer_copy_bytes_window_{0};
  std::atomic<uint64_t> buffer_copy_time_us_window_{0};
  std::atomic<uint64_t> buffer_copy_samples_window_{0};
  std::atomic<uint64_t> engine_task_queue_depth_{0};
  std::atomic<uint64_t> engine_task_queue_depth_peak_{0};
  std::atomic<uint64_t> engine_task_queue_overflow_dropped_window_{0};
  std::atomic<uint64_t> engine_task_queue_overflow_skipped_window_{0};
  // Per-window playback trace counters. Surfaced in the bridge
  // transport log so the playback hot path is observable without
  // attaching a debugger. PBO ring outcomes are emitted by the
  // engine itself (same log channel), so we only track host-side
  // state here.
  std::atomic<uint64_t> engine_task_preview_drained_window_{0};
  std::atomic<uint64_t> engine_task_sync_drained_window_{0};
  std::atomic<uint64_t> engine_task_drain_wall_time_us_window_{0};
  std::atomic<uint64_t> engine_task_oldest_age_us_window_peak_{0};
  std::atomic<uint64_t> render_tick_count_window_{0};
  std::chrono::steady_clock::time_point metrics_window_start_ =
      std::chrono::steady_clock::now();
  std::mutex metrics_mutex_;
};
