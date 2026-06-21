#include "file_dialog_plugin.h"

#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

#include <objbase.h>
#include <shobjidl.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "utils.h"

namespace {

template <typename T> void SafeRelease(T **value) {
  if (value != nullptr && *value != nullptr) {
    (*value)->Release();
    *value = nullptr;
  }
}

std::wstring Utf16FromUtf8(const std::string &utf8) {
  if (utf8.empty()) {
    return std::wstring();
  }
  const int required =
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(),
                          static_cast<int>(utf8.size()), nullptr, 0);
  if (required <= 0) {
    return std::wstring();
  }
  std::wstring wide(required, L'\0');
  const int converted =
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.c_str(),
                          static_cast<int>(utf8.size()), wide.data(), required);
  if (converted != required) {
    return std::wstring();
  }
  return wide;
}

bool IsCancelResult(HRESULT hr) {
  return hr == HRESULT_FROM_WIN32(ERROR_CANCELLED);
}

std::vector<std::wstring>
NormalizeExtensions(const std::vector<std::string> &extensions) {
  std::vector<std::wstring> normalized;
  normalized.reserve(extensions.size());
  for (const std::string &raw : extensions) {
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (char ch : raw) {
      if (!std::isspace(static_cast<unsigned char>(ch))) {
        cleaned.push_back(
            static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
      }
    }
    while (!cleaned.empty() && cleaned.front() == '.') {
      cleaned.erase(cleaned.begin());
    }
    if (cleaned.empty()) {
      continue;
    }
    normalized.push_back(Utf16FromUtf8(cleaned));
  }
  return normalized;
}

std::wstring BuildFilterPattern(const std::vector<std::wstring> &extensions) {
  std::wstring pattern;
  for (size_t i = 0; i < extensions.size(); ++i) {
    if (i > 0) {
      pattern += L';';
    }
    pattern += L"*.";
    pattern += extensions[i];
  }
  return pattern;
}

HRESULT MaybeSetInitialFolder(IFileDialog *dialog, const std::string &path) {
  if (dialog == nullptr || path.empty()) {
    return S_OK;
  }
  const std::wstring folder = Utf16FromUtf8(path);
  if (folder.empty()) {
    return E_INVALIDARG;
  }

  IShellItem *folder_item = nullptr;
  const HRESULT hr = SHCreateItemFromParsingName(folder.c_str(), nullptr,
                                                 IID_PPV_ARGS(&folder_item));
  if (FAILED(hr) || folder_item == nullptr) {
    SafeRelease(&folder_item);
    return hr;
  }

  const HRESULT set_folder_hr = dialog->SetFolder(folder_item);
  SafeRelease(&folder_item);
  return set_folder_hr;
}

HRESULT ExtractDialogResultPath(IFileDialog *dialog, std::string *path_out) {
  if (dialog == nullptr || path_out == nullptr) {
    return E_INVALIDARG;
  }

  IShellItem *result_item = nullptr;
  HRESULT hr = dialog->GetResult(&result_item);
  if (FAILED(hr) || result_item == nullptr) {
    SafeRelease(&result_item);
    return hr;
  }

  PWSTR wide_path = nullptr;
  hr = result_item->GetDisplayName(SIGDN_FILESYSPATH, &wide_path);
  if (SUCCEEDED(hr) && wide_path != nullptr) {
    *path_out = Utf8FromUtf16(wide_path);
    CoTaskMemFree(wide_path);
  }
  SafeRelease(&result_item);
  return hr;
}

HRESULT ExtractDialogResultPaths(IFileOpenDialog *dialog,
                                 std::vector<std::string> *paths_out) {
  if (dialog == nullptr || paths_out == nullptr) {
    return E_INVALIDARG;
  }
  paths_out->clear();

  IShellItemArray *results = nullptr;
  HRESULT hr = dialog->GetResults(&results);
  if (FAILED(hr) || results == nullptr) {
    SafeRelease(&results);
    return hr;
  }

  DWORD count = 0u;
  hr = results->GetCount(&count);
  if (FAILED(hr)) {
    SafeRelease(&results);
    return hr;
  }
  paths_out->reserve(count);
  for (DWORD i = 0u; i < count; ++i) {
    IShellItem *item = nullptr;
    HRESULT get_hr = results->GetItemAt(i, &item);
    if (FAILED(get_hr) || item == nullptr) {
      SafeRelease(&item);
      continue;
    }
    PWSTR wide_path = nullptr;
    HRESULT name_hr = item->GetDisplayName(SIGDN_FILESYSPATH, &wide_path);
    if (SUCCEEDED(name_hr) && wide_path != nullptr) {
      paths_out->push_back(Utf8FromUtf16(wide_path));
      CoTaskMemFree(wide_path);
    }
    SafeRelease(&item);
  }
  SafeRelease(&results);
  return S_OK;
}

HRESULT
ConfigureDialogCommon(IFileDialog *dialog, const std::string &title,
                      const std::string &initial_directory,
                      const std::string &filter_label,
                      const std::vector<std::string> &allowed_extensions) {
  if (dialog == nullptr) {
    return E_INVALIDARG;
  }

  if (!title.empty()) {
    const std::wstring wide_title = Utf16FromUtf8(title);
    if (!wide_title.empty()) {
      const HRESULT hr = dialog->SetTitle(wide_title.c_str());
      if (FAILED(hr)) {
        return hr;
      }
    }
  }

  const std::vector<std::wstring> extensions =
      NormalizeExtensions(allowed_extensions);
  if (!extensions.empty()) {
    const std::wstring label = Utf16FromUtf8(filter_label);
    const std::wstring pattern = BuildFilterPattern(extensions);
    if (!label.empty() && !pattern.empty()) {
      const COMDLG_FILTERSPEC filter[] = {
          {label.c_str(), pattern.c_str()},
      };
      HRESULT hr = dialog->SetFileTypes(1, filter);
      if (FAILED(hr)) {
        return hr;
      }
      hr = dialog->SetFileTypeIndex(1);
      if (FAILED(hr)) {
        return hr;
      }
    }
  }

  MaybeSetInitialFolder(dialog, initial_directory);
  return S_OK;
}

bool ReadOptionalString(const flutter::EncodableMap &args, const char *key,
                        std::string *out, std::string *error) {
  const auto it = args.find(flutter::EncodableValue(key));
  if (it == args.end() || it->second.IsNull()) {
    out->clear();
    return true;
  }
  if (const auto *value = std::get_if<std::string>(&it->second)) {
    *out = *value;
    return true;
  }
  *error = std::string("Field '") + key + "' must be a string.";
  return false;
}

bool ReadRequiredString(const flutter::EncodableMap &args, const char *key,
                        std::string *out, std::string *error) {
  const auto it = args.find(flutter::EncodableValue(key));
  if (it == args.end()) {
    *error = std::string("Missing field: ") + key;
    return false;
  }
  if (const auto *value = std::get_if<std::string>(&it->second)) {
    if (value->empty()) {
      *error = std::string("Field '") + key + "' must not be empty.";
      return false;
    }
    *out = *value;
    return true;
  }
  *error = std::string("Field '") + key + "' must be a string.";
  return false;
}

bool ReadRequiredExtensions(const flutter::EncodableMap &args, const char *key,
                            std::vector<std::string> *out, std::string *error) {
  const auto it = args.find(flutter::EncodableValue(key));
  if (it == args.end()) {
    *error = std::string("Missing field: ") + key;
    return false;
  }
  const auto *list = std::get_if<flutter::EncodableList>(&it->second);
  if (list == nullptr || list->empty()) {
    *error =
        std::string("Field '") + key + "' must be a non-empty string list.";
    return false;
  }

  out->clear();
  out->reserve(list->size());
  for (const flutter::EncodableValue &value : *list) {
    const auto *extension = std::get_if<std::string>(&value);
    if (extension == nullptr || extension->empty()) {
      *error = std::string("Field '") + key +
               "' must contain only non-empty strings.";
      out->clear();
      return false;
    }
    out->push_back(*extension);
  }
  return true;
}

} // namespace

void FileDialogPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows *registrar) {
  auto plugin = std::make_unique<FileDialogPlugin>(registrar);
  registrar->AddPlugin(std::move(plugin));
}

FileDialogPlugin::FileDialogPlugin(flutter::PluginRegistrarWindows *registrar)
    : registrar_(registrar) {
  if (registrar_ != nullptr && registrar_->GetView() != nullptr) {
    flutter_view_hwnd_ = registrar_->GetView()->GetNativeWindow();
  }
  channel_ = std::make_unique<flutter::MethodChannel<flutter::EncodableValue>>(
      registrar_->messenger(), "platform/file_dialogs",
      &flutter::StandardMethodCodec::GetInstance());
  channel_->SetMethodCallHandler(
      [this](const flutter::MethodCall<flutter::EncodableValue> &call,
             std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>
                 result) { HandleMethodCall(call, std::move(result)); });
}

FileDialogPlugin::~FileDialogPlugin() { channel_ = nullptr; }

void FileDialogPlugin::HandleMethodCall(
    const flutter::MethodCall<flutter::EncodableValue> &call,
    std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result) {
  if (!TryBeginDialog()) {
    result->Error("DIALOG_BUSY", "A file dialog is already active.");
    return;
  }
  const auto dialog_guard =
      std::unique_ptr<FileDialogPlugin, void (*)(FileDialogPlugin *)>(
          this, [](FileDialogPlugin *plugin) {
            if (plugin != nullptr) {
              plugin->EndDialog();
            }
          });

  const auto *args = std::get_if<flutter::EncodableMap>(call.arguments());
  if (args == nullptr) {
    result->Error("INVALID_ARGS", "Dialog request arguments must be a map.");
    return;
  }

  std::string selected_path;
  std::string parse_error;
  const std::string &method = call.method_name();

  if (method == "pickOpenFile") {
    OpenFileRequest request;
    if (!ParseOpenFileRequest(args, &request, &parse_error)) {
      result->Error("INVALID_ARGS", parse_error);
      return;
    }
    if (!PickOpenFile(request, &selected_path)) {
      if (last_error_.empty()) {
        result->Success(flutter::EncodableValue());
      } else {
        result->Error("DIALOG_FAILED", last_error_);
      }
      return;
    }
    result->Success(flutter::EncodableValue(selected_path));
    return;
  }

  if (method == "pickOpenFiles") {
    OpenFileRequest request;
    if (!ParseOpenFileRequest(args, &request, &parse_error)) {
      result->Error("INVALID_ARGS", parse_error);
      return;
    }
    std::vector<std::string> selected_paths;
    if (!PickOpenFiles(request, &selected_paths)) {
      if (last_error_.empty()) {
        result->Success(flutter::EncodableValue(flutter::EncodableList{}));
      } else {
        result->Error("DIALOG_FAILED", last_error_);
      }
      return;
    }
    flutter::EncodableList path_list;
    path_list.reserve(selected_paths.size());
    for (const std::string &p : selected_paths) {
      path_list.push_back(flutter::EncodableValue(p));
    }
    result->Success(flutter::EncodableValue(std::move(path_list)));
    return;
  }

  if (method == "pickSaveFile") {
    SaveFileRequest request;
    if (!ParseSaveFileRequest(args, &request, &parse_error)) {
      result->Error("INVALID_ARGS", parse_error);
      return;
    }
    if (!PickSaveFile(request, &selected_path)) {
      if (last_error_.empty()) {
        result->Success(flutter::EncodableValue());
      } else {
        result->Error("DIALOG_FAILED", last_error_);
      }
      return;
    }
    result->Success(flutter::EncodableValue(selected_path));
    return;
  }

  if (method == "pickDirectory") {
    DirectoryRequest request;
    if (!ParseDirectoryRequest(args, &request, &parse_error)) {
      result->Error("INVALID_ARGS", parse_error);
      return;
    }
    if (!PickDirectory(request, &selected_path)) {
      if (last_error_.empty()) {
        result->Success(flutter::EncodableValue());
      } else {
        result->Error("DIALOG_FAILED", last_error_);
      }
      return;
    }
    result->Success(flutter::EncodableValue(selected_path));
    return;
  }

  result->NotImplemented();
}

HWND FileDialogPlugin::ResolveOwnerWindow() {
  if (registrar_ != nullptr && registrar_->GetView() != nullptr) {
    flutter_view_hwnd_ = registrar_->GetView()->GetNativeWindow();
  }
  if (flutter_view_hwnd_ == nullptr || !IsWindow(flutter_view_hwnd_)) {
    return nullptr;
  }
  HWND owner = GetAncestor(flutter_view_hwnd_, GA_ROOT);
  return owner != nullptr ? owner : flutter_view_hwnd_;
}

bool FileDialogPlugin::TryBeginDialog() {
  std::lock_guard<std::mutex> lock(state_mutex_);
  if (dialog_active_) {
    return false;
  }
  dialog_active_ = true;
  last_error_.clear();
  return true;
}

void FileDialogPlugin::EndDialog() {
  std::lock_guard<std::mutex> lock(state_mutex_);
  dialog_active_ = false;
}

bool FileDialogPlugin::ParseOpenFileRequest(const flutter::EncodableMap *args,
                                            OpenFileRequest *request,
                                            std::string *error) const {
  return args != nullptr && request != nullptr && error != nullptr &&
         ReadOptionalString(*args, "title", &request->title, error) &&
         ReadOptionalString(*args, "initialDirectory",
                            &request->initial_directory, error) &&
         ReadRequiredString(*args, "filterLabel", &request->filter_label,
                            error) &&
         ReadRequiredExtensions(*args, "allowedExtensions",
                                &request->allowed_extensions, error);
}

bool FileDialogPlugin::ParseSaveFileRequest(const flutter::EncodableMap *args,
                                            SaveFileRequest *request,
                                            std::string *error) const {
  return args != nullptr && request != nullptr && error != nullptr &&
         ReadOptionalString(*args, "title", &request->title, error) &&
         ReadOptionalString(*args, "initialDirectory",
                            &request->initial_directory, error) &&
         ReadOptionalString(*args, "suggestedName", &request->suggested_name,
                            error) &&
         ReadRequiredString(*args, "filterLabel", &request->filter_label,
                            error) &&
         ReadRequiredExtensions(*args, "allowedExtensions",
                                &request->allowed_extensions, error) &&
         ReadRequiredString(*args, "defaultExtension",
                            &request->default_extension, error);
}

bool FileDialogPlugin::ParseDirectoryRequest(const flutter::EncodableMap *args,
                                             DirectoryRequest *request,
                                             std::string *error) const {
  return args != nullptr && request != nullptr && error != nullptr &&
         ReadOptionalString(*args, "title", &request->title, error) &&
         ReadOptionalString(*args, "initialDirectory",
                            &request->initial_directory, error);
}

bool FileDialogPlugin::PickOpenFile(const OpenFileRequest &request,
                                    std::string *selected_path) {
  selected_path->clear();
  const HWND owner = ResolveOwnerWindow();
  if (owner == nullptr) {
    last_error_ = "File dialog could not find the Flutter host window.";
    return false;
  }

  IFileOpenDialog *dialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
  if (FAILED(hr) || dialog == nullptr) {
    SafeRelease(&dialog);
    last_error_ = "Failed to create the Windows open-file dialog.";
    return false;
  }

  DWORD options = 0;
  hr = dialog->GetOptions(&options);
  if (SUCCEEDED(hr)) {
    hr = dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                            FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR);
  }
  if (SUCCEEDED(hr)) {
    hr =
        ConfigureDialogCommon(dialog, request.title, request.initial_directory,
                              request.filter_label, request.allowed_extensions);
  }
  if (SUCCEEDED(hr)) {
    hr = dialog->Show(owner);
  }
  if (IsCancelResult(hr)) {
    SafeRelease(&dialog);
    last_error_.clear();
    return false;
  }
  if (FAILED(hr)) {
    SafeRelease(&dialog);
    last_error_ = "Windows open-file dialog failed to open.";
    return false;
  }

  hr = ExtractDialogResultPath(dialog, selected_path);
  SafeRelease(&dialog);
  if (FAILED(hr)) {
    last_error_ = "Windows open-file dialog failed to read the selected path.";
    selected_path->clear();
    return false;
  }
  last_error_.clear();
  return true;
}

bool FileDialogPlugin::PickOpenFiles(const OpenFileRequest &request,
                                    std::vector<std::string> *selected_paths) {
  selected_paths->clear();
  const HWND owner = ResolveOwnerWindow();
  if (owner == nullptr) {
    last_error_ = "File dialog could not find the Flutter host window.";
    return false;
  }

  IFileOpenDialog *dialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
  if (FAILED(hr) || dialog == nullptr) {
    SafeRelease(&dialog);
    last_error_ = "Failed to create the Windows open-file dialog.";
    return false;
  }

  DWORD options = 0;
  hr = dialog->GetOptions(&options);
  if (SUCCEEDED(hr)) {
    hr = dialog->SetOptions(options | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM |
                            FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST |
                            FOS_NOCHANGEDIR);
  }
  if (SUCCEEDED(hr)) {
    hr =
        ConfigureDialogCommon(dialog, request.title, request.initial_directory,
                              request.filter_label, request.allowed_extensions);
  }
  if (SUCCEEDED(hr)) {
    hr = dialog->Show(owner);
  }
  if (IsCancelResult(hr)) {
    SafeRelease(&dialog);
    last_error_.clear();
    return false;
  }
  if (FAILED(hr)) {
    SafeRelease(&dialog);
    last_error_ = "Windows open-file dialog failed to open.";
    return false;
  }

  hr = ExtractDialogResultPaths(dialog, selected_paths);
  SafeRelease(&dialog);
  if (FAILED(hr)) {
    last_error_ = "Windows open-file dialog failed to read the selected paths.";
    selected_paths->clear();
    return false;
  }
  last_error_.clear();
  return true;
}

bool FileDialogPlugin::PickSaveFile(const SaveFileRequest &request,
                                    std::string *selected_path) {
  selected_path->clear();
  const HWND owner = ResolveOwnerWindow();
  if (owner == nullptr) {
    last_error_ = "File dialog could not find the Flutter host window.";
    return false;
  }

  IFileSaveDialog *dialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
  if (FAILED(hr) || dialog == nullptr) {
    SafeRelease(&dialog);
    last_error_ = "Failed to create the Windows save-file dialog.";
    return false;
  }

  DWORD options = 0;
  hr = dialog->GetOptions(&options);
  if (SUCCEEDED(hr)) {
    hr = dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                            FOS_OVERWRITEPROMPT | FOS_NOCHANGEDIR);
  }
  if (SUCCEEDED(hr)) {
    hr =
        ConfigureDialogCommon(dialog, request.title, request.initial_directory,
                              request.filter_label, request.allowed_extensions);
  }
  if (SUCCEEDED(hr) && !request.suggested_name.empty()) {
    const std::wstring wide_name = Utf16FromUtf8(request.suggested_name);
    if (wide_name.empty()) {
      hr = E_INVALIDARG;
    } else {
      hr = dialog->SetFileName(wide_name.c_str());
    }
  }
  if (SUCCEEDED(hr) && !request.default_extension.empty()) {
    const std::wstring wide_extension =
        Utf16FromUtf8(request.default_extension);
    if (wide_extension.empty()) {
      hr = E_INVALIDARG;
    } else {
      hr = dialog->SetDefaultExtension(wide_extension.c_str());
    }
  }
  if (SUCCEEDED(hr)) {
    hr = dialog->Show(owner);
  }
  if (IsCancelResult(hr)) {
    SafeRelease(&dialog);
    last_error_.clear();
    return false;
  }
  if (FAILED(hr)) {
    SafeRelease(&dialog);
    last_error_ = "Windows save-file dialog failed to open.";
    return false;
  }

  hr = ExtractDialogResultPath(dialog, selected_path);
  SafeRelease(&dialog);
  if (FAILED(hr)) {
    last_error_ = "Windows save-file dialog failed to read the selected path.";
    selected_path->clear();
    return false;
  }
  last_error_.clear();
  return true;
}

bool FileDialogPlugin::PickDirectory(const DirectoryRequest &request,
                                     std::string *selected_path) {
  selected_path->clear();
  const HWND owner = ResolveOwnerWindow();
  if (owner == nullptr) {
    last_error_ = "File dialog could not find the Flutter host window.";
    return false;
  }

  IFileOpenDialog *dialog = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
  if (FAILED(hr) || dialog == nullptr) {
    SafeRelease(&dialog);
    last_error_ = "Failed to create the Windows folder dialog.";
    return false;
  }

  DWORD options = 0;
  hr = dialog->GetOptions(&options);
  if (SUCCEEDED(hr)) {
    hr = dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                            FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
  }
  if (SUCCEEDED(hr) && !request.title.empty()) {
    const std::wstring wide_title = Utf16FromUtf8(request.title);
    if (!wide_title.empty()) {
      hr = dialog->SetTitle(wide_title.c_str());
    }
  }
  if (SUCCEEDED(hr)) {
    MaybeSetInitialFolder(dialog, request.initial_directory);
    hr = dialog->Show(owner);
  }
  if (IsCancelResult(hr)) {
    SafeRelease(&dialog);
    last_error_.clear();
    return false;
  }
  if (FAILED(hr)) {
    SafeRelease(&dialog);
    last_error_ = "Windows folder dialog failed to open.";
    return false;
  }

  hr = ExtractDialogResultPath(dialog, selected_path);
  SafeRelease(&dialog);
  if (FAILED(hr)) {
    last_error_ = "Windows folder dialog failed to read the selected path.";
    selected_path->clear();
    return false;
  }
  last_error_.clear();
  return true;
}
