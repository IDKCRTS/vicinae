#include "windows-screenshot-provider.hpp"
#include "utils/scoped-com.hpp"
#include <QDir>
#include <QImageReader>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <shlobj.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace fs = std::filesystem;

namespace {

// PKEY_Media_Duration (100ns units), defined locally to avoid a propsys link dependency
constexpr PROPERTYKEY MEDIA_DURATION_KEY = {
    {0x64440490, 0x4C8B, 0x11D1, {0x8B, 0x70, 0x88, 0x03, 0x4B, 0x5F, 0x9E, 0x34}}, 3};

std::optional<fs::path> knownFolder(REFKNOWNFOLDERID id) {
  PWSTR raw = nullptr;
  const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw);
  std::optional<fs::path> result;
  if (SUCCEEDED(hr) && raw) result = fs::path(raw);
  if (raw) CoTaskMemFree(raw);
  return result;
}

// duration stored in the shell property system, no media parsing needed
std::optional<double> recordingDuration(const QString &path) {
  ComPtr<IShellItem2> item;
  if (FAILED(SHCreateItemFromParsingName(path.toStdWString().c_str(), nullptr, IID_PPV_ARGS(&item)))) {
    return std::nullopt;
  }

  std::uint64_t ticks = 0;
  if (FAILED(item->GetUInt64(MEDIA_DURATION_KEY, &ticks))) return std::nullopt;
  return static_cast<double>(ticks) / 1e7;
}

void scanFolder(const fs::path &folder, const QStringList &suffixes, Screenshot::Kind kind,
                ScreenshotResult &result) {
  const QDir dir(QString::fromStdWString(folder.wstring()));
  if (!dir.exists()) return;

  const auto entries = dir.entryInfoList(suffixes, QDir::Files | QDir::Readable | QDir::NoSymLinks);
  result.items.reserve(result.items.size() + entries.size());

  for (const auto &file : entries) {
    Screenshot item;
    item.path = fs::path(file.absoluteFilePath().toStdWString());
    item.kind = kind;
    item.createdAt = file.birthTime().isValid() ? file.birthTime() : file.lastModified();

    if (kind == Screenshot::Kind::Recording) {
      item.durationSeconds = recordingDuration(file.absoluteFilePath());
    } else {
      QImageReader reader(file.absoluteFilePath());
      item.size = reader.size();
      if (!item.size.isValid()) continue;
    }

    result.items.emplace_back(std::move(item));
  }
}

ScreenshotResult collect() {
  ScopedCom com;

  ScreenshotResult result;

  const auto screenshots = knownFolder(FOLDERID_Screenshots);
  if (!screenshots) {
    result.error = WindowsScreenshotProvider::tr("The Screenshots folder could not be located.");
    return result;
  }

  scanFolder(*screenshots, {"*.png", "*.jpg", "*.jpeg", "*.gif", "*.bmp", "*.webp"}, Screenshot::Kind::Image,
             result);

  if (const auto videos = knownFolder(FOLDERID_Videos)) {
    scanFolder(*videos / "Captures", {"*.mp4", "*.mov", "*.mkv", "*.webm"}, Screenshot::Kind::Recording,
               result);
  }

  std::ranges::sort(result.items, [](const Screenshot &a, const Screenshot &b) {
    if (a.createdAt != b.createdAt) return a.createdAt > b.createdAt;
    return a.path < b.path;
  });

  return result;
}

} // namespace

void WindowsScreenshotProvider::refresh() {
  QtConcurrent::run([] { return collect(); }).then(this, [this](ScreenshotResult result) {
    emit refreshed(std::move(result));
  });
}
