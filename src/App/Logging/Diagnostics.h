#pragma once

#include <QDir>
#include <QJsonObject>

namespace PastViewer::Logging {

inline constexpr auto MaxBytes = 5 * 1024 * 1024;

void PruneLogs(const QDir & logs);
void PruneReports(const QDir & reports);
QString CreateReport(const QDir & logs, const QDir & reports, const QJsonObject & device);

} // namespace PastViewer::Logging
