#ifndef RUNNER_FILE_DROP_PLUGIN_H_
#define RUNNER_FILE_DROP_PLUGIN_H_

#include <flutter/event_channel.h>
#include <flutter/event_sink.h>
#include <flutter/plugin_registrar_windows.h>
#include <flutter/standard_method_codec.h>

#include <memory>
#include <string>
#include <vector>

class FileDropPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  static void PublishDrop(
      const std::vector<std::string>& paths,
      int x,
      int y);

  FileDropPlugin();
  ~FileDropPlugin() override;

 private:
  void SetEventSink(
      std::unique_ptr<flutter::EventSink<flutter::EncodableValue>> events);
  void ClearEventSink();

  static FileDropPlugin* instance_;
  std::unique_ptr<flutter::EventChannel<flutter::EncodableValue>> channel_;
  std::unique_ptr<flutter::EventSink<flutter::EncodableValue>> event_sink_;
};

#endif  // RUNNER_FILE_DROP_PLUGIN_H_
