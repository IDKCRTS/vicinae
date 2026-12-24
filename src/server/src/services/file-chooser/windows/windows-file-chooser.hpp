#pragma once
#include "services/file-chooser/abstract-file-chooser.hpp"
#include <shobjidl_core.h>
#include <wrl/client.h>

// Native file dialogs through the shell's IFileDialog (IFileOpenDialog / IFileSaveDialog).
// Show() runs a native modal loop on the calling thread; the result is emitted
// asynchronously once the loop unwinds.
class WindowsFileChooser : public AbstractFileChooser {
  Q_OBJECT

public:
  WindowsFileChooser(QObject *parent = nullptr);
  ~WindowsFileChooser();

  bool isAvailable() const override;
  bool open(const FileChooserOptions &options) override;
  void close() override;

private:
  void queueRejection();

  bool m_open = false;
  bool m_closeRequested = false;
  Microsoft::WRL::ComPtr<IFileDialog> m_dialog;
};
