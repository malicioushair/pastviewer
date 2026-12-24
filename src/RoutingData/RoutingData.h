#pragma once

#include "WalkingError.h"

#include <QFuture>
#include <QGeoCoordinate>

namespace RoutingData {
using Walking::Error;
using Walking::Result;

// Call only when no graph is being built or read.
void TrimCache(qint64 limitBytes);
Result<QString> PrepareRoutingGraph(const QGeoCoordinate & start, const QFuture<void> & future);
Result<void> Download(const QString & output, const QGeoCoordinate & start, const QFuture<void> & future);
}
