#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <flutter/encodable_value.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

class FileDialogPlugin : public flutter::Plugin {
public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows *registrar);

  explicit FileDialogPlugin(flutter::PluginRegistrarWindows *registrar);
  ~FileDialogPlugin() override;

  FileDialogPlugin(const FileDialogPlugin &) = delete;
  FileDialogPlugin &operator=(const FileDialogPlugin &) = delete;

private:
  struct OpenFileRequest {
    std::string title;
    std::string initial_directory;
    std::string filter_label;
    std::vector<std::string> allowed_extensions;
  };

  struct SaveFileRequest {
    std::string title;
    std::string initial_directory;
    std::string suggested_name;
    std::string filter_label;
    std::vector<std::string> allowed_extensions;
    std::string default_extension;
  };

  struct DirectoryRequest {
    std::string title;
    std::string initial_directory;
  };

  void HandleMethodCall(
      const flutter::MethodCall<flutter::EncodableValue> &call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);

  HWND ResolveOwnerWindow();
  bool TryBeginDialog();
  void EndDialog();

  bool ParseOpenFileRequest(const flutter::EncodableMap *args,
                            OpenFileRequest *request, std::string *error) const;
  bool ParseSaveFileRequest(const flutter::EncodableMap *args,
                            SaveFileRequest *request, std::string *error) const;
  bool ParseDirectoryRequest(const flutter::EncodableMap *args,
                             DirectoryRequest *request,
                             std::string *error) const;

  bool PickOpenFile(const OpenFileRequest &request, std::string *selected_path);
  bool PickOpenFiles(const OpenFileRequest &request,
                     std::vector<std::string> *selected_paths);
  bool PickSaveFile(const SaveFileRequest &request, std::string *selected_path);
  bool PickDirectory(const DirectoryRequest &request,
                     std::string *selected_path);

  flutter::PluginRegistrarWindows *registrar_ = nullptr;
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>> channel_;
  HWND flutter_view_hwnd_ = nullptr;
  std::mutex state_mutex_;
  bool dialog_active_ = false;
  std::string last_error_;
};
