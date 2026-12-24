#include "windows-file-chooser.hpp"
#include "utils/scoped-com.hpp"
#include <QGuiApplication>
#include <QPointer>
#include <QWindow>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

HWND parentHwnd() {
  if (QWindow *window = QGuiApplication::focusWindow()) { return reinterpret_cast<HWND>(window->winId()); }
  return nullptr;
}

std::optional<ComPtr<IShellItem>> shellItemForPath(const std::filesystem::path &path) {
  ComPtr<IShellItem> item;
  if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
    return std::nullopt;
  }
  return item;
}

std::vector<std::filesystem::path> pathsFromItems(IShellItemArray *items) {
  std::vector<std::filesystem::path> paths;
  DWORD count = 0;
  if (FAILED(items->GetCount(&count))) return paths;

  paths.reserve(count);
  for (DWORD i = 0; i < count; ++i) {
    ComPtr<IShellItem> item;
    if (FAILED(items->GetItemAt(i, &item))) continue;

    PWSTR path = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
      paths.emplace_back(path);
      CoTaskMemFree(path);
    }
  }
  return paths;
}

} // namespace

WindowsFileChooser::WindowsFileChooser(QObject *parent) : AbstractFileChooser(parent) {}

WindowsFileChooser::~WindowsFileChooser() { close(); }

bool WindowsFileChooser::isAvailable() const { return true; }

void WindowsFileChooser::close() {
  if (!m_open || !m_dialog) return;

  m_closeRequested = true;
  m_dialog->Close(E_FAIL);
}

void WindowsFileChooser::queueRejection() {
  QPointer<WindowsFileChooser> self(this);
  QMetaObject::invokeMethod(
      this,
      [self] {
        if (self) emit self->rejected();
      },
      Qt::QueuedConnection);
}

bool WindowsFileChooser::open(const FileChooserOptions &options) {
  if (m_open) return false;

  ScopedCom com;
  m_closeRequested = false;

  const bool saveMode = options.mode == FileChooserMode::Save;
  ComPtr<IFileOpenDialog> openDialog;
  ComPtr<IFileSaveDialog> saveDialog;
  ComPtr<IFileDialog> dialog;
  HRESULT hr = E_FAIL;

  if (saveMode) {
    hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&saveDialog));
    if (SUCCEEDED(hr)) {
      saveDialog->SetOptions(FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
      if (options.suggestedName) {
        const std::wstring name = QString::fromStdString(*options.suggestedName).toStdWString();
        saveDialog->SetFileName(name.c_str());
      }
      dialog = saveDialog;
    }
  } else {
    hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&openDialog));
    if (SUCCEEDED(hr)) {
      DWORD flags = FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
      if (options.canChooseDirectories) {
        flags |= FOS_PICKFOLDERS;
      } else if (options.canChooseFiles) {
        flags |= FOS_FILEMUSTEXIST;
      }
      if (options.allowMultipleSelection) flags |= FOS_ALLOWMULTISELECT;
      if (options.showHiddenFiles) flags |= FOS_FORCESHOWHIDDEN;
      openDialog->SetOptions(flags);
      dialog = openDialog;
    }
  }

  if (FAILED(hr) || !dialog) {
    queueRejection();
    return true;
  }

  if (options.currentFolder) {
    if (auto folder = shellItemForPath(*options.currentFolder)) { dialog->SetDefaultFolder(folder->Get()); }
  }

  m_dialog = dialog;
  m_open = true;
  hr = dialog->Show(parentHwnd());
  m_open = false;
  m_dialog.Reset();

  // dismissed through close(): the service already completed its flow
  if (m_closeRequested) return true;

  std::vector<std::filesystem::path> paths;

  if (hr == S_OK) {
    if (saveMode) {
      ComPtr<IShellItem> result;
      PWSTR path = nullptr;
      if (SUCCEEDED(saveDialog->GetResult(&result)) &&
          SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        paths.emplace_back(path);
        CoTaskMemFree(path);
      }
    } else {
      ComPtr<IShellItemArray> results;
      if (SUCCEEDED(openDialog->GetResults(&results))) paths = pathsFromItems(results.Get());
    }
  }

  QPointer<WindowsFileChooser> self(this);

  if (paths.empty()) {
    QMetaObject::invokeMethod(
        this,
        [self] {
          if (self) emit self->rejected();
        },
        Qt::QueuedConnection);
  } else {
    QMetaObject::invokeMethod(
        this,
        [self, paths = std::move(paths)] {
          if (self) emit self->filesChosen(paths);
        },
        Qt::QueuedConnection);
  }

  return true;
}
