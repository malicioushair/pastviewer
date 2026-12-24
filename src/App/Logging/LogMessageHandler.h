#pragma once

#include <QtLogging>

namespace PastViewer::Logging {

void LogMessageHandler(QtMsgType type, const QMessageLogContext & context, const QString & message);

} // namespace PastViewer::Logging
