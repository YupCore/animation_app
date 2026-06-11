#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <flutter/encodable_value.h>
#include <flutter/event_channel.h>
#include <flutter/event_sink.h>
#include <flutter/event_stream_handler_functions.h>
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
#include <optional>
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
  struct HostTextureRecord;

  void RenderLoop();
  void PostEngineTask(std::function<void()> task);
  void PostEngineTaskNoWait(std::function<void()> task);
  bool DrainEngineTasks();
  bool DrainInputEvents();
  bool DrainViewportPreviewCommands();
  void EnqueueViewportPan(double output_dx, double output_dy);
  void EnqueueViewportZoom(
      double anchor_output_x,
      double anchor_output_y,
      double zoom_factor);
  void EnqueuePreviewFrameRequest(
      uint32_t composition_id,
      int64_t frame_index,
      uint64_t generation);
  void EnqueueInputEvent(const EnginePointerEvent& event);
  bool TryDropOldestMoveEventLocked();
  void RunEngineTaskSync(const std::function<void()>& task);
  void LogBridgeTransportMetricsIfNeeded();
  std::chrono::steady_clock::duration CompositionFrameInterval() const;

  // PixelBufferTexture callback — called on Flutter raster thread
  const FlutterDesktopPixelBuffer* CopyPixelBuffer(
      HostTextureRecord* record,
      size_t width,
      size_t height);

  // Flutter objects
  flutter::PluginRegistrarWindows* plugin_registrar_ = nullptr;
  flutter::TextureRegistrar* texture_registrar_ = nullptr;

  struct HostTextureRecord {
    struct PresentationMetadata {
      uint32_t composition_id = 0;
      int64_t frame_index = 0;
      uint64_t render_time_us = 0;
      uint64_t readback_time_us = 0;
      uint64_t publish_time_us = 0;
      bool content_rendered = false;
      std::string reason = "published";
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
    bool active = true;
  };

  bool DrainPreviewFrameRequest(HostTextureRecord::PresentationMetadata* metadata);
  void EmitPresentationEvent(const HostTextureRecord::PresentationMetadata& metadata);
  void DrainPresentationEvents();
  struct ExportEventMetadata {
    std::string type;
    uint32_t composition_id = 0u;
    std::string output_path;
    int64_t total_frames = 0;
    int64_t completed_frames = 0;
    std::string resolved_encoder_id;
    std::string resolved_encoder_name;
    std::string error_text;
  };
  void EmitExportEvent(const ExportEventMetadata& metadata);
  void DrainExportEvents();
  struct HardwareCapsProbeCompletion {
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result;
    EngineStatus status = ENGINE_STATUS_ENGINE_FAILURE;
    EngineHardwareCapsReprobeResult probe_result{};
    std::string capabilities_json;
  };
  void DrainHardwareCapsProbeResults();

  void AllocateBuffers(
      HostTextureRecord& record,
      int width,
      int height,
      bool reset_presentation);
  HostTextureRecord* GetTextureRecordLocked();
  const HostTextureRecord* GetTextureRecordLocked() const;
  bool AllPresentationReadersReleasedLocked() const;
  int64_t RequestRasterPayloadThumbnail(
      const flutter::EncodableMap& args,
      std::string* error);
  bool ReleaseRasterPayloadThumbnail(int64_t texture_id);
  void ClearThumbnailTextures();

  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      lifecycle_channel_;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>>
      input_channel_;
  std::unique_ptr<flutter::EventChannel<flutter::EncodableValue>>
      presentation_event_channel_;
  std::unique_ptr<flutter::EventSink<flutter::EncodableValue>>
      presentation_event_sink_;
  std::deque<HostTextureRecord::PresentationMetadata>
      pending_presentation_events_;
  std::mutex presentation_event_mutex_;
  std::unique_ptr<flutter::EventChannel<flutter::EncodableValue>>
      export_event_channel_;
  std::unique_ptr<flutter::EventSink<flutter::EncodableValue>>
      export_event_sink_;
  std::deque<ExportEventMetadata> pending_export_events_;
  std::mutex export_event_mutex_;
  std::deque<HardwareCapsProbeCompletion> pending_hardware_caps_probe_results_;
  std::mutex hardware_caps_probe_result_mutex_;

  struct ExportJobState {
    bool active = false;
    uint32_t composition_id = 0u;
    std::string output_path;
  };
  std::mutex export_job_mutex_;
  ExportJobState export_job_state_;
  int window_proc_delegate_id_ = 0;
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
  std::unordered_map<int64_t, std::unique_ptr<HostTextureRecord>>
      thumbnail_records_by_texture_;

  // pres_buf_readers tracks Flutter-held pointers into per-record pres_buf.
  std::mutex           buffer_mutex_;
  std::condition_variable buffer_cv_;
  bool                 texture_record_rendering_ = false;

  // Render-thread command queue.
  std::mutex task_mutex_;
  std::condition_variable task_cv_;
  struct EngineTask {
    std::function<void()> task;
    // True for queued preview/playback tasks. Preview tasks are
    // tagged only for diagnostics.
    bool is_preview;
    std::chrono::steady_clock::time_point trace_posted_at{};
  };
  std::deque<EngineTask> pending_tasks_;
  // Generous bound for user commands and playback toggles.
  static constexpr size_t kMaxEngineTaskQueueDepth = 64u;
  std::mutex input_mutex_;
  std::condition_variable input_cv_;
  std::deque<EnginePointerEvent> input_events_;
  static constexpr size_t kMaxInputQueueDepth = 2048;

  // Render thread control
  std::thread       render_thread_;
  std::atomic<bool> running_{false};
  std::atomic<bool> preview_playback_active_{false};
  std::atomic<uint32_t> preview_playback_composition_id_{0};
  std::atomic<bool> preview_frame_drop_allowed_{true};
  std::atomic<int64_t> last_input_time_ms_{0};

  struct PreviewFrameRequest {
    uint32_t composition_id = 0u;
    int64_t frame_index = 0;
    uint64_t generation = 0u;
    std::chrono::steady_clock::time_point posted_at{};
  };

  std::mutex preview_mutex_;
  std::optional<PreviewFrameRequest> latest_preview_frame_;
  std::atomic<uint64_t> preview_frame_queue_depth_{0};
  std::atomic<uint64_t> preview_frame_dropped_window_{0};
  std::atomic<uint64_t> preview_frame_drained_window_{0};

  std::mutex preview_camera_mutex_;
  bool preview_pan_pending_ = false;
  double preview_pan_dx_ = 0.0;
  double preview_pan_dy_ = 0.0;
  bool preview_zoom_pending_ = false;
  double preview_zoom_anchor_x_ = 0.0;
  double preview_zoom_anchor_y_ = 0.0;
  double preview_zoom_factor_ = 1.0;
  std::atomic<uint64_t> preview_camera_queue_depth_{0};
  std::atomic<uint64_t> preview_camera_coalesced_window_{0};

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
