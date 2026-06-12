#include "file_drop_plugin.h"

#include <flutter/event_channel.h>
#include <flutter/event_stream_handler_functions.h>
#include <flutter/standard_method_codec.h>

FileDropPlugin* FileDropPlugin::instance_ = nullptr;

FileDropPlugin::FileDropPlugin() {
  instance_ = this;
}

FileDropPlugin::~FileDropPlugin() {
  if (instance_ == this) {
    instance_ = nullptr;
  }
}

void FileDropPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto plugin = std::make_unique<FileDropPlugin>();
  plugin->channel_ =
      std::make_unique<flutter::EventChannel<flutter::EncodableValue>>(
          registrar->messenger(),
          "app/file_drop_events",
          &flutter::StandardMethodCodec::GetInstance());
  FileDropPlugin* plugin_ptr = plugin.get();
  plugin->channel_->SetStreamHandler(
      std::make_unique<
          flutter::StreamHandlerFunctions<flutter::EncodableValue>>(
          [plugin_ptr](
              const flutter::EncodableValue*,
              std::unique_ptr<flutter::EventSink<flutter::EncodableValue>>&&
                  events)
              -> std::unique_ptr<
                  flutter::StreamHandlerError<flutter::EncodableValue>> {
            plugin_ptr->SetEventSink(std::move(events));
            return nullptr;
          },
          [plugin_ptr](const flutter::EncodableValue*)
              -> std::unique_ptr<
                  flutter::StreamHandlerError<flutter::EncodableValue>> {
            plugin_ptr->ClearEventSink();
            return nullptr;
          }));
  registrar->AddPlugin(std::move(plugin));
}

void FileDropPlugin::PublishDrop(
    const std::vector<std::string>& paths,
    int x,
    int y) {
  if (!instance_ || !instance_->event_sink_) {
    return;
  }
  flutter::EncodableList encoded_paths;
  encoded_paths.reserve(paths.size());
  for (const std::string& path : paths) {
    encoded_paths.push_back(flutter::EncodableValue(path));
  }
  instance_->event_sink_->Success(flutter::EncodableValue(
      flutter::EncodableMap{
          {flutter::EncodableValue("paths"),
           flutter::EncodableValue(encoded_paths)},
          {flutter::EncodableValue("x"), flutter::EncodableValue(x)},
          {flutter::EncodableValue("y"), flutter::EncodableValue(y)},
      }));
}

void FileDropPlugin::SetEventSink(
    std::unique_ptr<flutter::EventSink<flutter::EncodableValue>> events) {
  event_sink_ = std::move(events);
}

void FileDropPlugin::ClearEventSink() {
  event_sink_.reset();
}
