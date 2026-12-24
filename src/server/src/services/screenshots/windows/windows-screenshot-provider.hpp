#pragma once
#include "services/screenshots/abstract-screenshot-provider.hpp"

// Reads screenshots and recordings saved by Windows: the user's Screenshots
// folder (Win+PrintScreen / Snipping Tool, OneDrive-redirect aware through
// FOLDERID_ScreenshotsFolder) and the Game Bar Captures folder.
class WindowsScreenshotProvider : public AbstractScreenshotProvider {
  Q_OBJECT

public:
  using AbstractScreenshotProvider::AbstractScreenshotProvider;
  void refresh() override;
};
