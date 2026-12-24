#pragma once

#include <QCoreApplication>
#include <QTranslator>
#include "common/context.hpp"
#include <expected>
#include <QUrl>

class IpcCommandHandler {
  Q_DECLARE_TR_FUNCTIONS(IpcCommandHandler)
public:
  // untrusted: the URL came through the OS URL scheme handler (e.g. a web page)
  std::expected<void, std::string> handleUrl(const QUrl &url, bool untrusted);
  IpcCommandHandler(ApplicationContext &ctx);

private:
  ApplicationContext &m_ctx;
};
